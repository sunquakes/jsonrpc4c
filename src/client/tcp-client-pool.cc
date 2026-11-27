#include <cerrno>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "jsonrpc4c/tcp-client-pool.h"

using namespace jsonrpc4c;

const int DEFAULT_PORT = 80;
const int CONNECT_TIMEOUT_MS = 3000;
const int BORROW_TIMEOUT_MS = 5000;

/**
 * Parse an address string into the server list.
 * @param address: the format is 'ip:port', if there are multiple servers, use ',' to separate them.
 */
static std::vector<TcpAddress> ParseAddresses(const std::string& address) {
    std::vector<TcpAddress> result;
    for (const auto& addr: split(address, ',')) {
        if (addr.empty()) {
            continue;
        }
        std::vector<std::string> parts = split(addr, ':');
        std::string ip = parts[0];
        int port = parts.size() > 1 ? std::stoi(parts[1]) : DEFAULT_PORT;
        result.push_back(TcpAddress{ip, port});
    }
    return result;
}

TcpClientPool::TcpClientPool(std::string address) {
    addressVector_ = ParseAddresses(address);
    Init();
}

TcpClientPool::TcpClientPool(std::string address, PoolOption option) : TcpClientPool(address) {
    option_ = option;
}

TcpClientPool::TcpClientPool(std::string ip, int port) {
    addressVector_.push_back(TcpAddress{ip, port});
    Init();
}

TcpClientPool::TcpClientPool(std::string ip, int port, PoolOption option) : TcpClientPool(ip, port) {
    option_ = option;
}

TcpClientPool::~TcpClientPool() {
    std::lock_guard<std::mutex> lock(mtx_);
    for (int conn: conns_) {
        close(conn);
    }
    conns_.clear();
}

/**
 * Init the tcp connection pool: warm up minIdle connections.
 */
void TcpClientPool::Init() {
    if (option_.maxActive <= 0) {
        option_.maxActive = 5;
    }
    if (option_.minIdle < 0) {
        option_.minIdle = 0;
    }
    if (option_.minIdle > option_.maxActive) {
        option_.minIdle = option_.maxActive;
    }
    for (int i = 0; i < option_.minIdle; i++) {
        std::string err;
        int conn = Create(err);
        if (conn >= 0) {
            activeTotal_++;
            conns_.push_back(conn);
        }
    }
}

/**
 * Determine which server to connect to and dial it, trying each address
 * in turn to survive individual node failures.
 * @return the socket fd, or -1 and sets err
 */
int TcpClientPool::Create(std::string& err) {
    if (addressVector_.empty()) {
        err = "no available service address";
        return -1;
    }
    size_t size = addressVector_.size();
    size_t start = static_cast<size_t>(next_ % size);
    next_++;

    for (size_t i = 0; i < size; i++) {
        const TcpAddress& address = addressVector_[(start + i) % size];
        int conn = Connect(address);
        if (conn >= 0) {
            return conn;
        }
    }
    err = "failed to connect to any service address";
    return -1;
}

/**
 * Connect to the server with a bounded timeout.
 * @param tcpAddress
 * @return the socket fd, or -1 on failure
 */
int TcpClientPool::Connect(const TcpAddress& tcpAddress) {
    int clientSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (clientSocket == -1) {
        return -1;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(tcpAddress.port);
    if (inet_pton(AF_INET, tcpAddress.ip.c_str(), &server.sin_addr) <= 0) {
        close(clientSocket);
        return -1;
    }

    // Non-blocking connect + poll to enforce CONNECT_TIMEOUT_MS.
    int flags = fcntl(clientSocket, F_GETFL, 0);
    fcntl(clientSocket, F_SETFL, flags | O_NONBLOCK);

    int ret = connect(clientSocket, reinterpret_cast<sockaddr*>(&server), sizeof(server));
    if (ret < 0 && errno != EINPROGRESS) {
        close(clientSocket);
        return -1;
    }
    if (ret < 0) {
        pollfd pfd{clientSocket, POLLOUT, 0};
        if (poll(&pfd, 1, CONNECT_TIMEOUT_MS) <= 0) {
            close(clientSocket);
            return -1;
        }
        int soErr = 0;
        socklen_t len = sizeof(soErr);
        getsockopt(clientSocket, SOL_SOCKET, SO_ERROR, &soErr, &len);
        if (soErr != 0) {
            close(clientSocket);
            return -1;
        }
    }
    fcntl(clientSocket, F_SETFL, flags);
    return clientSocket;
}

/**
 * Borrow a connection from the pool, creating one when no idle connection
 * is available, waiting up to BORROW_TIMEOUT_MS for a free slot.
 * @return the socket fd, or -1 and sets err
 */
int TcpClientPool::Borrow(std::string& err) {
    std::unique_lock<std::mutex> lock(mtx_);
    if (!cv_.wait_for(lock, std::chrono::milliseconds(BORROW_TIMEOUT_MS), [this] {
        return !conns_.empty() || activeTotal_ < option_.maxActive;
    })) {
        err = "connection pool exhausted: timed out waiting for a free slot";
        return -1;
    }

    if (!conns_.empty()) {
        int conn = conns_.front();
        conns_.pop_front();
        borrowed_++;
        return conn;
    }

    activeTotal_++;
    borrowed_++;
    int conn = Create(err);
    if (conn < 0) {
        activeTotal_--;
        borrowed_--;
        cv_.notify_one();
    }
    return conn;
}

/**
 * Release the connection back to the connection queue.
 * @param clientSocket
 */
void TcpClientPool::Release(int clientSocket) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (clientSocket < 0) {
        return;
    }
    borrowed_--;
    if (static_cast<int>(conns_.size()) < option_.maxActive) {
        conns_.push_back(clientSocket);
    } else {
        // The pool is full; discard the connection instead of blocking.
        close(clientSocket);
        if (activeTotal_ > 0) {
            activeTotal_--;
        }
    }
    cv_.notify_one();
}

/**
 * Remove a broken connection: close it and free its slot.
 * @param clientSocket
 */
void TcpClientPool::Remove(int clientSocket) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (clientSocket >= 0) {
        close(clientSocket);
    }
    if (activeTotal_ > 0) {
        activeTotal_--;
    }
    if (borrowed_ > 0) {
        borrowed_--;
    }
    cv_.notify_one();
}

/**
 * Get a new connection after removing the old one.
 * @param clientSocket the stale connection
 * @return the fresh socket fd, or -1 and sets err
 */
int TcpClientPool::BorrowAfterRemove(int clientSocket, std::string& err) {
    Remove(clientSocket);
    return Borrow(err);
}
