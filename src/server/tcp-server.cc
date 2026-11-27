#include <iostream>
#include <sys/types.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <string.h>
#include <algorithm>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <memory>

#include "jsonrpc4c/tcp-server.h"

using namespace jsonrpc4c;
namespace json = boost::json;

TcpServer::TcpServer(int port) {
    this->port = port;
    this->option_ = TcpOption{"\r\n", 1024 * 1024 * 2};
}

TcpServer::~TcpServer() {
    // Close the server socket
    isClosed_ = true;

    // Unblock the pending accept() in Start() with a dummy connection.
    {
        int wakeSocket = socket(AF_INET, SOCK_STREAM, 0);
        if (wakeSocket >= 0) {
            struct sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(port);
            inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
            connect(wakeSocket, (struct sockaddr *) &address, sizeof(address));
            close(wakeSocket);
        }
    }

    shutdown(serverSocket, SHUT_RDWR);
    close(serverSocket);

    // Signal all client handlers to stop gracefully
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (int clientSocket: connectedClientSet_) {
            shutdown(clientSocket, SHUT_RDWR); // Send a shutdown signal to the client
        }
    }

    // Wait for all client threads to finish and join them
    for (std::thread &clientThread : clientThreads_) {
        if (clientThread.joinable()) {
            clientThread.join();
        }
    }

    // Close the client sockets
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (int clientSocket: connectedClientSet_) {
            close(clientSocket);
        }
        connectedClientSet_.clear();
    }

    std::cout << "close server0" << std::endl;
    std::cout << "close server1" << std::endl;
}

void TcpServer::Start() {
    // Create the server socket
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);

    // Set SO_REUSEADDR option to allow reusing the local address (port)
    int optval = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    this->serverSocket = serverSocket;

    isClosed_ = false;

    // Bind the server socket to a specific address and port
    struct sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_addr.s_addr = INADDR_ANY; // Accept connections on any available network interface
    serverAddress.sin_port = htons(port);

    bind(serverSocket, (struct sockaddr *) &serverAddress, sizeof(serverAddress));

    // Listen for incoming connections
    listen(serverSocket, 100); // Maximum 5 pending connections

    while (!isClosed_) {
        // Accept client connections
        struct sockaddr_in clientAddress{};
        socklen_t clientAddressLength = sizeof(clientAddress);

        std::cout << "Waiting accept client" << std::endl;
        int clientSocket = accept(serverSocket, (struct sockaddr *) &clientAddress, &clientAddressLength);
        if (isClosed_) {
            if (clientSocket >= 0) {
                close(clientSocket);
            }
            break;
        }
        // Spawn a new thread to handle the client communication
        std::thread clientThread(&TcpServer::Handler, this, clientSocket);
        clientThreads_.emplace_back(std::move(clientThread));
        // clientThreads_.emplace_back(&TcpServer::Handler, this, clientSocket);

        // std::thread clientThread(&TcpServer::Handler, this, clientSocket);
        // clientThread.detach();
    }
}

/**
 * Handler the client socket.
 * @param clientSocket
 */
void TcpServer::Handler(int clientSocket) {
    bool isClientClosed = false;
    std::cout << "The client connected" << std::endl;

    char buf[4096];
    std::vector<char> eofb;
    eofb.assign(option_.packageEof.begin(), option_.packageEof.end());
    const std::size_t eofl = eofb.size();
    const int maxToRead = static_cast<int>(std::min<std::size_t>(option_.packageMaxLength, sizeof(buf)));

    {
        std::lock_guard<std::mutex> lock(mtx_);
        // Insert the client to the set.
        connectedClientSet_.insert(clientSocket);
        std::cout << "======" << std::endl;
    }

    while (!isClosed_ && !isClientClosed) {
        std::vector<char> data;
        bool packetComplete = false;
        while (true) {
            // clear buffer
            memset(buf, 0, sizeof(buf));

            // wait for a message
            int bytesRecv = recv(clientSocket, buf, maxToRead, 0);
            if (bytesRecv == -1) {
                std::cerr << "There was a connection issue." << std::endl;
                break;
            }
            if (bytesRecv == 0) {
                std::cout << "The client disconnected" << std::endl;
                isClientClosed = true;
                break;
            }

            std::copy(buf, buf + bytesRecv, std::back_inserter(data));
            if (data.size() >= eofl && std::equal(eofb.rbegin(), eofb.rend(), data.rbegin())) {
                packetComplete = true;
                break;
            }
        }
        if (!packetComplete) {
            continue;
        }

        data.resize(data.size() - eofl);
        std::string reqData(data.begin(), data.end());
        std::cout << "Received: " << reqData << std::endl;

        // Dispatch the JSON-RPC request and send the response back.
        std::string payload;
        try {
            json::value request = json::parse(reqData);
            std::optional<json::value> response = dispatcher_.Handle(request);
            if (response.has_value()) {
                payload = json::serialize(*response);
            }
        } catch (const std::exception &exception) {
            json::object error;
            error["code"] = -32700;
            error["message"] = exception.what();
            json::object parseError;
            parseError["jsonrpc"] = "2.0";
            parseError["id"] = json::value(nullptr);
            parseError["error"] = std::move(error);
            payload = json::serialize(parseError);
        }

        if (!payload.empty()) {
            payload += option_.packageEof;
            send(clientSocket, payload.c_str(), payload.size(), 0);
        }
    }

    {
        std::lock_guard<std::mutex> lock(mtx_);
        // close socket
        close(clientSocket);
        // Erase the client from the set.
        connectedClientSet_.erase(clientSocket);
    }
    std::cout << "------" << std::endl;
}