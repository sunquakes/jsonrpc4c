#include "jsonrpc4c/streamable-http-client.h"

#include <sstream>
#include <utility>

namespace jsonrpc4c {
    StreamableHttpTransport::StreamableHttpTransport(std::string host, int port, std::string path)
        : host_(std::move(host)), port_(port), path_(std::move(path)) {
    }

    bool StreamableHttpTransport::ReadLine(std::string &line) {
        if (inbox_.empty()) {
            return false;
        }
        line = inbox_.front();
        inbox_.pop_front();
        return true;
    }

    bool StreamableHttpTransport::WriteLine(const std::string &line) {
        http::HeaderMap headers;
        if (!sessionId_.empty()) {
            headers["Mcp-Session-Id"] = sessionId_;
        }

        http::Response response;
        std::string error;
        if (!http::Post(host_, port_, path_, headers, line, response, error)) {
            return false;
        }

        if (const std::string *session = http::FindHeader(response.headers, "Mcp-Session-Id")) {
            sessionId_ = *session;
        }

        if (response.status == 202 || response.body.empty()) {
            return true;
        }

        const std::string *contentType = http::FindHeader(response.headers, "Content-Type");
        if (contentType != nullptr && contentType->find("text/event-stream") != std::string::npos) {
            std::istringstream stream(response.body);
            std::string eventLine;
            while (std::getline(stream, eventLine)) {
                if (!eventLine.empty() && eventLine.back() == '\r') {
                    eventLine.pop_back();
                }
                if (eventLine.rfind("data:", 0) == 0) {
                    std::string data = eventLine.substr(5);
                    if (!data.empty() && data.front() == ' ') {
                        data.erase(0, 1);
                    }
                    if (!data.empty()) {
                        inbox_.push_back(std::move(data));
                    }
                }
            }
        } else {
            inbox_.push_back(response.body);
        }
        return true;
    }

    StreamableHttpClient::StreamableHttpClient(std::string service, std::string host, int port, std::string path)
        : service_(std::move(service)), host_(std::move(host)), port_(port), path_(std::move(path)) {
    }
}
