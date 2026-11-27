#ifndef JSONRPC4C_STREAMABLE_HTTP_CLIENT_H
#define JSONRPC4C_STREAMABLE_HTTP_CLIENT_H

#include <deque>
#include <stdexcept>
#include <string>

#include <boost/json.hpp>

#include "jsonrpc4c/http.h"
#include "jsonrpc4c/transport.h"

namespace jsonrpc4c {
    /**
     * Line-oriented Transport over Streamable HTTP: every WriteLine is a POST
     * to /mcp; the JSON (or SSE) response body is queued for ReadLine.
     * Mcp-Session-Id from the initialize response is sent on later requests.
     * Use with mcp::Client for the full MCP handshake.
     */
    class StreamableHttpTransport : public Transport {
    private:
        std::string host_;

        int port_;

        std::string path_;

        std::string sessionId_;

        std::deque<std::string> inbox_;

    public:
        StreamableHttpTransport(std::string host, int port, std::string path = "/mcp");

        bool ReadLine(std::string &line) override;

        bool WriteLine(const std::string &line) override;

        const std::string &SessionId() const {
            return sessionId_;
        }
    };

    /**
     * Plain JSON-RPC client in the jsonrpc4js style:
     *
     *   auto client = NewClient("TcpRpc", "streamable-http", "localhost:3200");
     *   int sum = client->Call<int>("add", 1, 2);
     *
     * The service name is prepended, so the wire method is "TcpRpc/add".
     */
    class StreamableHttpClient {
    private:
        std::string service_;

        std::string host_;

        int port_;

        std::string path_;

        int nextId_ = 1;

    public:
        StreamableHttpClient(std::string service, std::string host, int port, std::string path = "/mcp");

        template<class R, class... A>
        R Call(const std::string &method, const A &... args) {
            boost::json::array params{boost::json::value_from(args)...};

            boost::json::object request;
            request["jsonrpc"] = "2.0";
            request["id"] = std::to_string(nextId_++);
            request["method"] = service_ + "/" + method;
            request["params"] = std::move(params);

            http::Response response;
            std::string error;
            if (!http::Post(host_, port_, path_, http::HeaderMap{}, boost::json::serialize(request), response, error)) {
                throw std::runtime_error("JSON-RPC over HTTP failed: " + error);
            }
            if (response.body.empty()) {
                throw std::runtime_error("JSON-RPC over HTTP: empty response body");
            }

            boost::json::value message = boost::json::parse(response.body);
            boost::json::object &object = message.as_object();
            if (const boost::json::value *errorValue = object.if_contains("error")) {
                std::string text = "unknown error";
                if (errorValue->is_object()) {
                    if (const boost::json::value *msg = errorValue->as_object().if_contains("message");
                        msg != nullptr && msg->is_string()) {
                        text = std::string(msg->as_string().c_str());
                    }
                }
                throw std::runtime_error("JSON-RPC error: " + text);
            }

            if constexpr (std::is_void_v<R>) {
                return;
            } else {
                return boost::json::value_to<R>(object.at("result"));
            }
        }
    };
}

#endif //JSONRPC4C_STREAMABLE_HTTP_CLIENT_H
