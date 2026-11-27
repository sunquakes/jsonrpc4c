#ifndef JSONRPC4C_TCP_SERVER_H
#define JSONRPC4C_TCP_SERVER_H

#include <atomic>
#include <iostream>
#include <mutex>
#include <thread>
#include <unordered_set>

#include "server.h"
#include "properties.h"
#include "service.h"

namespace jsonrpc4c{
    class TcpServer : public Server {
    private:
        TcpOption option_;

        std::atomic<bool> isClosed_;

        std::mutex mtx_ = std::mutex();

        std::unordered_set<int> connectedClientSet_;

        std::vector<std::thread> clientThreads_;

        Dispatcher dispatcher_;

        void Handler(int clientSocket);

    public:
        TcpServer(int port);

        ~TcpServer();

        void Start();

        void SetOption(TcpOption option) {
            this->option_ = option;
        };

        /**
         * Register a service; every method listed in JSONRPC4C_REGISTER becomes
         * callable as "Name/Method" over the connection.
         */
        template<class C>
        void Register(std::shared_ptr<C> object, std::string name) {
            dispatcher_.Register(std::move(object), std::move(name));
        }
    };
}

#endif // JSONRPC4C_TCP_SERVER_H
