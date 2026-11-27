#include "jsonrpc4c/streamable-http-server.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <cstdio>
#include <iostream>
#include <random>
#include <sstream>
#include <utility>

namespace jsonrpc4c {
    namespace {
        const char *kMcpMethods[] = {
                "initialize", "notifications/initialized", "notifications/cancelled",
                "notifications/progress", "ping", "logging/setLevel",
                "tools/list", "tools/call",
                "resources/list", "resources/read",
                "prompts/list", "prompts/get",
        };

        std::string RandomHex() {
            static std::mutex mutex;
            std::lock_guard<std::mutex> lock(mutex);
            static std::mt19937_64 engine{std::random_device{}()};

            char buffer[33];
            unsigned long long value = engine();
            std::snprintf(buffer, sizeof(buffer), "%016llx%016llx", value, engine());
            return buffer;
        }
    }

    StreamableHttpServer::StreamableHttpServer(int port, mcp::Implementation info)
        : port_(port), mcpServer_(std::make_unique<mcp::Server>(std::move(info))) {
    }

    StreamableHttpServer::~StreamableHttpServer() {
        Stop();
    }

    void StreamableHttpServer::AddService(const std::shared_ptr<ServiceBase> &service) {
        mcpServer_->AddService(service);
    }

    void StreamableHttpServer::AddTool(mcp::Tool tool, mcp::ToolHandler handler) {
        mcpServer_->AddTool(std::move(tool), std::move(handler));
    }

    bool StreamableHttpServer::IsMcpMethod(const std::string &method) {
        for (const char *candidate: kMcpMethods) {
            if (method == candidate) {
                return true;
            }
        }
        return false;
    }

    void StreamableHttpServer::HandleRequest(const http::Request &request, http::Response &response) {
        if (request.path != "/mcp") {
            response.status = 404;
            response.body = R"({"jsonrpc":"2.0","error":{"code":-32601,"message":"Not found"}})";
            return;
        }

        if (request.method == "GET") {
            // No server-initiated SSE channel is offered.
            response.status = 405;
            return;
        }
        if (request.method == "DELETE") {
            const std::string *session = http::FindHeader(request.headers, "Mcp-Session-Id");
            std::lock_guard<std::mutex> lock(sessionMutex_);
            if (session != nullptr && sessions_.erase(*session) > 0) {
                response.status = 200;
                response.body = "{}";
            } else {
                response.status = 404;
            }
            return;
        }
        if (request.method != "POST") {
            response.status = 405;
            return;
        }

        json::value message;
        try {
            message = json::parse(request.body);
        } catch (const std::exception &) {
            response.status = 400;
            response.body = R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}})";
            return;
        }
        if (!message.is_object() || !message.as_object().contains("method") ||
            !message.as_object().at("method").is_string()) {
            response.status = 400;
            response.body = R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"Invalid Request"}})";
            return;
        }

        const json::object &object = message.as_object();
        const std::string method = mcp::StringValue(object.at("method"));
        const bool notification = !object.contains("id");

        if (IsMcpMethod(method)) {
            if (method == "initialize") {
                std::optional<json::value> result = mcpServer_->HandleMessage(message);
                if (!result.has_value()) {
                    response.status = 400;
                    return;
                }
                std::string session = RandomHex();
                {
                    std::lock_guard<std::mutex> lock(sessionMutex_);
                    sessions_.insert(session);
                }
                response.headers["Mcp-Session-Id"] = session;
                response.status = 200;
                response.body = json::serialize(*result);
                return;
            }

            const std::string *session = http::FindHeader(request.headers, "Mcp-Session-Id");
            bool valid = false;
            if (session != nullptr) {
                std::lock_guard<std::mutex> lock(sessionMutex_);
                valid = sessions_.count(*session) > 0;
            }
            if (!valid) {
                response.status = 404;
                response.body = R"({"jsonrpc":"2.0","error":{"code":-32600,"message":"Unknown session"}})";
                return;
            }

            std::optional<json::value> result = mcpServer_->HandleMessage(message);
            if (notification || !result.has_value()) {
                response.status = 202;
                return;
            }
            response.status = 200;
            response.body = json::serialize(*result);
            return;
        }

        std::optional<json::value> result = dispatcher_.Handle(message);
        if (!result.has_value()) {
            response.status = 202;
            return;
        }
        response.status = 200;
        response.body = json::serialize(*result);
    }

    void StreamableHttpServer::HandleConnection(int clientSocket) {
        timeval timeout{};
        timeout.tv_sec = 10;
        setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        http::Request request;
        if (!http::ReadRequest(clientSocket, request)) {
            return;
        }

        http::Response response;
        HandleRequest(request, response);
        http::WriteResponse(clientSocket, response);
    }

    void StreamableHttpServer::Start() {
        int listenSocket = socket(AF_INET, SOCK_STREAM, 0);
        int optval = 1;
        setsockopt(listenSocket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

        struct sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(port_);

        if (bind(listenSocket, (struct sockaddr *) &address, sizeof(address)) != 0) {
            std::cerr << "StreamableHttpServer: bind failed on port " << port_ << std::endl;
        }
        listen(listenSocket, 64);

        isClosed_ = false;
        serverSocket_ = listenSocket;

        while (!isClosed_) {
            int clientSocket = accept(listenSocket, nullptr, nullptr);
            if (isClosed_) {
                if (clientSocket >= 0) {
                    close(clientSocket);
                }
                break;
            }
            if (clientSocket < 0) {
                continue;
            }
            HandleConnection(clientSocket);
            close(clientSocket);
        }
    }

    void StreamableHttpServer::Stop() {
        isClosed_ = true;

        // Unblock the pending accept() with a dummy connection.
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd >= 0) {
            struct sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(port_);
            inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
            connect(fd, (struct sockaddr *) &address, sizeof(address));
            close(fd);
        }

        int listenSocket = serverSocket_.exchange(-1);
        if (listenSocket >= 0) {
            shutdown(listenSocket, SHUT_RDWR);
            close(listenSocket);
        }
    }
}
