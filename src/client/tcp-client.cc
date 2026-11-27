#include <cstring>
#include <iostream>
#include <sys/socket.h>
#include <unistd.h>

#include "jsonrpc4c/tcp-client.h"

using namespace jsonrpc4c;

TcpClient::TcpClient(std::string service, std::string address) : Client(std::move(service)) {
    option_ = TcpOption{"\r\n", 1024 * 1024 * 2};
    pool_ = new TcpClientPool(address);
}

TcpClient::TcpClient(std::string service, std::string ip, int port) : Client(std::move(service)) {
    option_ = TcpOption{"\r\n", 1024 * 1024 * 2};
    pool_ = new TcpClientPool(ip, port);
}

TcpClient::~TcpClient() {
    delete pool_;
}

/**
 * Read a single EOF-delimited response package from a connection,
 * mirroring readPackage in jsonrpc4go/client/tcp.go.
 */
std::string TcpClient::ReadPackage(int conn, std::string& err) {
    const std::string& eofb = option_.packageEof;
    if (eofb.empty()) {
        err = "package eof is empty";
        return "";
    }
    long maxLength = option_.packageMaxLength > 0 ? option_.packageMaxLength : 1024 * 1024 * 2;
    char buf[32 * 1024];
    std::string data;
    while (true) {
        ssize_t n = recv(conn, buf, sizeof(buf), 0);
        if (n > 0) {
            data.append(buf, static_cast<size_t>(n));
            if (data.size() >= eofb.size() && data.compare(data.size() - eofb.size(), eofb.size(), eofb) == 0) {
                return data.substr(0, data.size() - eofb.size());
            }
            if (static_cast<long>(data.size()) > maxLength) {
                err = "package exceeds max length";
                return "";
            }
        }
        if (n <= 0) {
            err = n == 0 ? "connection closed by the server" : std::strerror(errno);
            return "";
        }
    }
}

/**
 * Send one request package and read one response package, reusing pooled
 * connections; broken connections are removed and a stale write is
 * retried once, mirroring TcpClient.handleFunc.
 */
std::string TcpClient::HandleFunc(const std::string& request, std::string& err) {
    int conn = pool_->Borrow(err);
    if (conn < 0) {
        return "";
    }

    std::string package = request + option_.packageEof;
    ssize_t sent = send(conn, package.data(), package.size(), 0);
    if (sent < 0) {
        // The connection may be stale; replace it and retry once.
        conn = pool_->BorrowAfterRemove(conn, err);
        if (conn < 0) {
            return "";
        }
        if (send(conn, package.data(), package.size(), 0) < 0) {
            err = std::strerror(errno);
            pool_->Remove(conn);
            return "";
        }
    }

    std::string data = ReadPackage(conn, err);
    if (!err.empty()) {
        pool_->Remove(conn);
        return "";
    }
    pool_->Release(conn);
    return data;
}

/**
 * Execute a single request and decode (result, error) from the response.
 */
boost::json::value TcpClient::CallRaw(const std::string& method, std::string& err, const boost::json::array& params) {
    boost::json::object req = BuildRequest(boost::json::value(NextRequestId()), method, params);
    std::string data = HandleFunc(boost::json::serialize(req), err);
    if (!err.empty()) {
        return nullptr;
    }
    boost::json::value parsed;
    try {
        parsed = boost::json::parse(data);
    } catch (const std::exception& e) {
        err = e.what();
        return nullptr;
    }
    if (!parsed.is_object()) {
        err = "json: invalid response";
        return nullptr;
    }
    auto result = GetSingleResponse(parsed.as_object());
    err = result.second;
    return result.first;
}

/**
 * Execute a notification: no result is expected, only an error. The
 * response is drained so the pooled connection stays in sync.
 */
void TcpClient::NotifyRaw(const std::string& method, std::string& err, const boost::json::array& params) {
    boost::json::object req = BuildRequest(boost::json::value(nullptr), method, params);
    std::string data = HandleFunc(boost::json::serialize(req), err);
    if (!err.empty()) {
        return;
    }
    try {
        boost::json::value parsed = boost::json::parse(data);
        if (parsed.is_object()) {
            auto result = GetSingleResponse(parsed.as_object());
            err = result.second;
        }
    } catch (const std::exception& e) {
        err = e.what();
    }
}

/**
 * Execute all appended batch requests in one package, mirroring
 * TcpClient.BatchCall.
 */
std::pair<std::vector<BatchResult>, std::string> TcpClient::BatchCall() {
    if (requestList_.empty()) {
        return {{}, ""};
    }
    boost::json::array batch;
    for (const auto& req: requestList_) {
        batch.push_back(req);
    }
    requestList_.clear();

    std::string err;
    std::string data = HandleFunc(boost::json::serialize(batch), err);
    if (!err.empty()) {
        return {{}, err};
    }

    boost::json::value parsed;
    try {
        parsed = boost::json::parse(data);
    } catch (const std::exception& e) {
        return {{}, e.what()};
    }
    if (!parsed.is_array()) {
        return {{}, "json: batch response must be an array"};
    }

    std::vector<BatchResult> results;
    for (const auto& item: parsed.as_array()) {
        if (!item.is_object()) {
            results.push_back(BatchResult{nullptr, "json: invalid batch response item"});
            continue;
        }
        auto single = GetSingleResponse(item.as_object());
        results.push_back(BatchResult{single.first, single.second});
    }
    return {results, ""};
}
