#ifndef JSONRPC4C_SSE_SERVER_H
#define JSONRPC4C_SSE_SERVER_H

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace jsonrpc4c {
    /**
     * A minimal Server-Sent Events server, modelled after the MCP HTTP+SSE
     * transport:
     *
     *   GET  /sse       opens a "text/event-stream" connection and emits an
     *                   "endpoint" event pointing at /message?sessionId=...
     *   POST /message   receives client JSON-RPC messages for a session and
     *                   replies 202 Accepted
     *
     * Server-initiated JSON-RPC responses and notifications are pushed to the
     * SSE stream with Send()/Publish(). The implementation only depends on
     * POSIX sockets and the standard library.
     */
    class SseServer {
    public:
        /**
         * Handles an inbound POST /message body.
         * Return an empty string to answer 202 Accepted, or a JSON-RPC
         * response body to answer 200 OK.
         */
        using MessageHandler = std::function<std::string(const std::string &sessionId,
                                                         const std::string &body)>;

        /**
         * @param port TCP port to listen on; 0 picks an ephemeral port.
         */
        explicit SseServer(int port);

        ~SseServer();

        void SetPath(std::string ssePath, std::string messagePath);

        void SetKeepAlive(std::chrono::seconds interval);

        void SetHandler(MessageHandler handler);

        /**
         * Actual port in use. Useful when constructed with port 0.
         */
        int Port() const;

        /**
         * Bind and accept connections; blocks until Stop() is called.
         */
        void Start();

        /**
         * Stop accepting, disconnect all sessions and join worker threads.
         */
        void Stop();

        void Send(const std::string &event, const std::string &data, const std::string &id = "");

        void SendTo(const std::string &sessionId,
                    const std::string &event,
                    const std::string &data,
                    const std::string &id = "");

        /**
         * Push a JSON-RPC payload (response or notification) as an SSE
         * "message" event.
         */
        void Publish(const std::string &json);

        std::vector<std::string> Sessions() const;

    private:
        struct Session;

        void HandleConnection(int fd);

        void HandleSse(const std::shared_ptr<Session> &session);

        void HandleMessage(int fd, const std::string &sessionId, const std::string &body);

        std::string CreateSessionId();

        static bool WriteAll(int fd, const std::string &data);

        static std::string FormatEvent(const std::string &event,
                                       const std::string &data,
                                       const std::string &id);

        std::atomic<int> port_;
        std::atomic<int> listenFd_{-1};
        std::atomic<bool> running_{false};

        std::string ssePath_ = "/sse";
        std::string messagePath_ = "/message";
        std::chrono::seconds keepAlive_{15};
        MessageHandler handler_;

        mutable std::mutex sessionsMutex_;
        std::map<std::string, std::shared_ptr<Session>> sessions_;

        std::mutex clientsMutex_;
        std::vector<int> clientFds_;

        std::mutex threadsMutex_;
        std::vector<std::thread> threads_;

        std::atomic<unsigned long long> sessionSequence_{0};
    };
}

#endif //JSONRPC4C_SSE_SERVER_H
