#ifndef JSONRPC4C_TCP_CLIENT_H
#define JSONRPC4C_TCP_CLIENT_H

#include <atomic>
#include <functional>
#include <string>
#include <utility>

#include <boost/json.hpp>

#include "client.h"
#include "common.h"
#include "properties.h"
#include "tcp-client-pool.h"

namespace jsonrpc4c {
    /**
     * JSON-RPC 2.0 client over TCP with connection pooling and
     * client-side load-balancing, mirroring jsonrpc4go client.TcpClient.
     *
     * Usage:
     *   jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232");
     *   auto [result, err] = client.Call<int>("Add", 1, 6);
     */
    class TcpClient : public Client {
    private:
        TcpOption option_;

        TcpClientPool* pool_;

        /**
         * Send one serialized request and read one delimited response,
         * mirroring TcpClient.handleFunc: broken pooled connections are
         * removed and a stale write is retried once.
         * @param request serialized JSON without the EOF delimiter
         * @return the response body, or sets err
         */
        std::string HandleFunc(const std::string& request, std::string& err);

        /**
         * Read a single EOF-delimited package from a connection.
         */
        std::string ReadPackage(int conn, std::string& err);

    public:
        /**
         * Create a client for a service.
         * @param service service name prefixing every method call
         * @param address "ip:port"; multiple addresses separated by ',' are
         *                load-balanced round-robin, like jsonrpc4go
         */
        TcpClient(std::string service, std::string address);

        /**
         * Create a client for a service on a single host.
         */
        TcpClient(std::string service, std::string ip, int port);

        ~TcpClient() override;

        /**
         * Set the TCP framing options (custom package EOF / max length),
         * mirroring c.SetOptions(client.TcpOptions{...}).
         */
        void SetOptions(const TcpOption& option) { option_ = option; }

        /**
         * Call a remote method and decode the result into T.
         * @param method method name (the service prefix is added)
         * @param args positional arguments serialized as a JSON array
         * @return (value, error message); the message is empty on success
         */
        template<typename T, typename... Args>
        std::pair<T, std::string> Call(const std::string& method, const Args&... args);

        /**
         * Call a remote method returning the raw result value.
         */
        boost::json::value CallRaw(const std::string& method, std::string& err, const boost::json::array& params);

        /**
         * Send a notification: no result is returned, only an error.
         * @return the error message, empty on success
         */
        template<typename... Args>
        std::string Notify(const std::string& method, const Args&... args) {
            boost::json::array params{boost::json::value_from(args)...};
            std::string err;
            NotifyRaw(method, err, params);
            return err;
        }

        void NotifyRaw(const std::string& method, std::string& err, const boost::json::array& params);

        /**
         * Append a call to the pending batch, mirroring c.BatchAppend.
         */
        template<typename... Args>
        void BatchAppend(const std::string& method, const Args&... args) {
            boost::json::array params{boost::json::value_from(args)...};
            requestList_.push_back(BuildRequest(boost::json::value(NextRequestId()), method, params));
        }

        /**
         * Execute all appended batch requests in one package, mirroring
         * c.BatchCall. Results keep the request order.
         * @return (per-item results, transport error message)
         */
        std::pair<std::vector<BatchResult>, std::string> BatchCall();

        /**
         * Bind a method to a typed function, mirroring jsonrpc4go.Bind[T]:
         *   auto add = client.Bind<int, int, int>("Add");
         *   auto [sum, err] = add(1, 6);
         */
        template<typename T, typename... Args>
        std::function<std::pair<T, std::string>(Args...)> Bind(const std::string& method) {
            TcpClient* self = this;
            return [self, method](const Args&... args) {
                return self->Call<T>(method, args...);
            };
        }
    };

    template<typename T, typename... Args>
    std::pair<T, std::string> TcpClient::Call(const std::string& method, const Args&... args) {
        boost::json::array params{boost::json::value_from(args)...};
        std::string err;
        boost::json::value raw = CallRaw(method, err, params);
        if (!err.empty()) {
            return {T{}, err};
        }
        try {
            return {boost::json::value_to<T>(raw), ""};
        } catch (const std::exception& e) {
            return {T{}, std::string("json: failed to decode the result: ") + e.what()};
        }
    }
};

#endif //JSONRPC4C_TCP_CLIENT_H
