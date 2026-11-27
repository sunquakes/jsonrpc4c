#include <cstring>
#include <iostream>
#include <sys/types.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string>
#include <thread>
#include <vector>
#include <memory>

#include "jsonrpc4c/tcp-server.h"

using namespace jsonrpc4c;

TcpServer::TcpServer(int port) {
    this->port = port;
    this->option_ = TcpOption{"\r\n", 1024 * 1024 * 2};
}

TcpServer::~TcpServer() {
    Stop();
}

void TcpServer::Stop() {
    isClosed_ = true;

    {
        std::lock_guard<std::mutex> lock(clientMtx_);
        if (serverSocket >= 0) {
            shutdown(serverSocket, SHUT_RDWR);
            close(serverSocket);
            serverSocket = -1;
        }
        // Signal all client handlers to stop gracefully.
        for (int clientSocket: connectedClientSet_) {
            shutdown(clientSocket, SHUT_RDWR);
        }
    }

    // Join handler threads; the accept loop may still add one more thread,
    // so drain the vector until it stays empty.
    while (true) {
        std::vector<std::thread> toJoin;
        {
            std::lock_guard<std::mutex> lock(threadMtx_);
            toJoin.swap(clientThreads_);
        }
        if (toJoin.empty()) {
            break;
        }
        for (std::thread& clientThread: toJoin) {
            if (clientThread.joinable()) {
                clientThread.join();
            }
        }
    }

    std::lock_guard<std::mutex> lock(clientMtx_);
    for (int clientSocket: connectedClientSet_) {
        close(clientSocket);
    }
    connectedClientSet_.clear();
}

void TcpServer::Start() {
    // Create the server socket
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        throw std::runtime_error("failed to create the server socket");
    }

    // Set SO_REUSEADDR option to allow reusing the local address (port)
    int optval = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    this->serverSocket = fd;
    isClosed_ = false;

    // Bind the server socket to a specific address and port
    struct sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_addr.s_addr = INADDR_ANY; // Accept connections on any available network interface
    serverAddress.sin_port = htons(port);

    if (bind(fd, (struct sockaddr*) &serverAddress, sizeof(serverAddress)) < 0) {
        close(fd);
        serverSocket = -1;
        throw std::runtime_error("failed to bind port " + std::to_string(port) + ": " + std::strerror(errno));
    }

    // Resolve the OS-assigned port when the caller asked for port 0.
    if (port == 0) {
        socklen_t len = sizeof(serverAddress);
        if (getsockname(fd, (struct sockaddr*) &serverAddress, &len) == 0) {
            port = ntohs(serverAddress.sin_port);
        }
    }

    // Listen for incoming connections
    if (listen(fd, 100) < 0) {
        close(fd);
        serverSocket = -1;
        throw std::runtime_error("failed to listen: " + std::string(std::strerror(errno)));
    }

    std::cout << "Listening tcp://0.0.0.0:" << port << std::endl;

    while (!isClosed_) {
        // Accept client connections
        struct sockaddr_in clientAddress{};
        socklen_t clientAddressLength = sizeof(clientAddress);
        int clientSocket = accept(fd, (struct sockaddr*) &clientAddress, &clientAddressLength);
        if (isClosed_) {
            if (clientSocket >= 0) {
                close(clientSocket);
            }
            break;
        }
        if (clientSocket < 0) {
            continue;
        }
        // Bound recv so Stop() can release handler threads promptly.
        timeval rcvTimeout{0, 500 * 1000};
        setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO, &rcvTimeout, sizeof(rcvTimeout));

        // Spawn a new thread to handle the client communication.
        std::lock_guard<std::mutex> lock(threadMtx_);
        if (isClosed_) {
            close(clientSocket);
            break;
        }
        clientThreads_.emplace_back(&TcpServer::HandleConn, this, clientSocket);
    }
}

/**
 * Handle one client connection: read EOF-delimited packages, dispatch
 * each through Server::Handler and write the response back with the same
 * delimiter, mirroring TcpServer.handleFunc in jsonrpc4go.
 * @param clientSocket
 */
void TcpServer::HandleConn(int clientSocket) {
    std::cout << "The client connected" << std::endl;

    {
        std::lock_guard<std::mutex> lock(clientMtx_);
        connectedClientSet_.insert(clientSocket);
    }

    const std::string& eofb = option_.packageEof;
    long maxLength = option_.packageMaxLength > 0 ? option_.packageMaxLength : 1024 * 1024 * 2;
    bool eofInvalid = eofb.empty();
    if (eofInvalid) {
        std::cerr << "package eof is empty" << std::endl;
    }

    char buf[32 * 1024];
    while (!isClosed_ && !eofInvalid) {
        std::string data;
        bool connClosed = false;
        while (true) {
            ssize_t bytesRecv = recv(clientSocket, buf, sizeof(buf), 0);
            if (bytesRecv < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    // Receive timeout: loop back to re-check isClosed_.
                    if (isClosed_) {
                        connClosed = true;
                        break;
                    }
                    continue;
                }
                connClosed = true;
                break;
            }
            if (bytesRecv == 0) {
                connClosed = true;
                break;
            }
            data.append(buf, static_cast<size_t>(bytesRecv));
            if (data.size() >= eofb.size() &&
                data.compare(data.size() - eofb.size(), eofb.size(), eofb) == 0) {
                break;
            }
            if (static_cast<long>(data.size()) > maxLength) {
                std::cerr << "package exceeds max length" << std::endl;
                connClosed = true;
                break;
            }
        }
        if (connClosed) {
            break;
        }

        std::string reqData = data.substr(0, data.size() - eofb.size());
        std::string resData = Server::Handler(reqData);
        resData += eofb;
        if (send(clientSocket, resData.data(), resData.size(), 0) < 0) {
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(clientMtx_);
        close(clientSocket);
        connectedClientSet_.erase(clientSocket);
    }
    std::cout << "The client disconnected" << std::endl;
}
