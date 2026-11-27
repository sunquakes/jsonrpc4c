#ifndef JSONRPC4C_TCP_CLIENT_H
#define JSONRPC4C_TCP_CLIENT_H

#include <unistd.h>
#include <sys/socket.h>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>

#include <boost/json.hpp>

#include "client.h"
#include "properties.h"
#include "tcp-client-pool.h"

namespace jsonrpc4c {
    class TcpClient : public Client {
    private:
        TcpOption option_;

        TcpClientPool *pool_;

        int nextId_ = 1;

        std::string ReadResponse(int clientSocket) {
            std::string data;
            char buffer[4096];
            const std::string &eof = option_.packageEof;

            while (true) {
                int received = recv(clientSocket, buffer, sizeof(buffer), 0);
                if (received <= 0) {
                    throw std::runtime_error("Failed to receive data.");
                }
                data.append(buffer, received);
                if (data.size() >= eof.size() &&
                    data.compare(data.size() - eof.size(), eof.size(), eof) == 0) {
                    break;
                }
            }
            data.erase(data.size() - eof.size());
            return data;
        }

    public:
        TcpClient(std::string ip, int port);

        ~TcpClient();

        /**
         * Call "Service/Method" with positional arguments and decode the
         * result into R. Throws std::runtime_error on a JSON-RPC error.
         */
        template<class R, class... A>
        R Call(const std::string &method, const A &... args) {
            boost::json::array params{boost::json::value_from(args)...};

            boost::json::object request;
            request["jsonrpc"] = "2.0";
            request["id"] = std::to_string(nextId_++);
            request["method"] = method;
            request["params"] = std::move(params);

            int clientSocket = pool_->Borrow();

            std::string payload = boost::json::serialize(request) + option_.packageEof;
            if (send(clientSocket, payload.c_str(), payload.size(), 0) < 0) {
                pool_->Remove(clientSocket);
                throw std::runtime_error("Failed to send data.");
            }

            std::string body;
            try {
                body = ReadResponse(clientSocket);
            } catch (...) {
                pool_->Remove(clientSocket);
                throw;
            }
            pool_->Release(clientSocket);

            boost::json::value message = boost::json::parse(body);
            boost::json::object &object = message.as_object();
            if (const boost::json::value *error = object.if_contains("error")) {
                std::string text = "unknown error";
                if (error->is_object()) {
                    if (const boost::json::value *msg = error->as_object().if_contains("message");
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

        void setOption(TcpOption option) {
            this->option_ = option;
        };
    };
};

#endif //JSONRPC4C_TCP_CLIENT_H
