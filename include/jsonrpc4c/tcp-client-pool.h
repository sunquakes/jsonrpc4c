#ifndef JSONRPC4C_TCP_CLIENT_POOL_H
#define JSONRPC4C_TCP_CLIENT_POOL_H

#include <iostream>
#include <queue>
#include <string>
#include <vector>
#include <mutex>

#include "properties.h"
#include "discovery.h"

namespace jsonrpc4c {
    class TcpClientPool {
    private:
        std::queue<int> conns_;

        std::vector<TcpAddress> addressVector_;

        std::vector<TcpAddress> activeAddressVector_;

        PoolOption option_ = PoolOption{5, 10};

        int activeTotal_ = 0;

        std::mutex mtx_;

        Discovery *discovery_ = nullptr;

        std::string serviceName_;

        void SetOption(PoolOption option);

        int Create();

        int ActiveAddress();

        int Connect(TcpAddress tcpAddress);

        void Init();

    public:
        TcpClientPool(std::string address);

        TcpClientPool(std::string address, PoolOption option);

        TcpClientPool(std::string ip, int port);

        TcpClientPool(std::string ip, int port, PoolOption option);

        /**
         * Resolve the server list from a discovery driver, e.g. Consul/Nacos/etcd.
         */
        TcpClientPool(Discovery *discovery, std::string serviceName);

        TcpClientPool(Discovery *discovery, std::string serviceName, PoolOption option);

        // ~TcpClientPool();

        /**
         * Re-resolve the server list from the discovery driver.
         */
        void Refresh();

        int Borrow();

        void Release(int clientSocket);

        void Remove(int clientSocket);

        // int BorrowAfterRemove(int conn);

        // int Remove(int conn);

    };
};

#endif //JSONRPC4C_TCP_CLIENT_POOL_H
