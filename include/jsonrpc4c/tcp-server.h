#ifndef JSONRPC4C_TCP_SERVER_H
#define JSONRPC4C_TCP_SERVER_H

#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <vector>

#include "properties.h"
#include "server.h"

namespace jsonrpc4c {
    /**
     * JSON-RPC 2.0 server over TCP, mirroring jsonrpc4go server.TcpServer.
     * Requests are framed by an end-of-package delimiter (default "\r\n")
     * and bounded by a maximum package length.
     *
     * Usage:
     *   jsonrpc4c::TcpServer server(3232);
     *   server.Register("IntRpc").Method("Add", std::function<int(int,int)>(...));
     *   server.Start();
     */
    class TcpServer : public Server {
    private:
        TcpOption option_;

        std::atomic<bool> isClosed_{true};

        std::mutex clientMtx_;

        std::mutex threadMtx_;

        std::unordered_set<int> connectedClientSet_;

        std::vector<std::thread> clientThreads_;

        /**
         * Serve one connection: read delimited packages, dispatch them
         * through Server::Handler and write the responses back.
         */
        void HandleConn(int clientSocket);

    public:
        explicit TcpServer(int port);

        ~TcpServer() override;

        /**
         * Start listening and block serving connections.
         */
        void Start() override;

        /**
         * Stop the server: close the listening socket, disconnect clients
         * and join the handler threads.
         */
        void Stop();

        /**
         * Set the TCP framing options (custom package EOF / max length),
         * mirroring s.SetOptions(server.TcpOptions{...}).
         */
        void SetOptions(const TcpOption& option) { option_ = option; }
    };
}

#endif // JSONRPC4C_TCP_SERVER_H
