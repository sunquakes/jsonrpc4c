#ifndef JSONRPC4C_TCP_CLIENT_POOL_H
#define JSONRPC4C_TCP_CLIENT_POOL_H

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "properties.h"
#include "string.h"

namespace jsonrpc4c {
    /**
     * TCP connection pool with client-side load-balancing, mirroring
     * jsonrpc4go client.Pool: idle connections are reused, new ones are
     * created on demand up to maxActive, and addresses are tried in a
     * round-robin order so individual node failures are survived.
     */
    class TcpClientPool {
    private:
        std::deque<int> conns_;

        std::vector<TcpAddress> addressVector_;

        int activeTotal_ = 0;

        int borrowed_ = 0;

        uint64_t next_ = 0;

        PoolOption option_;

        std::mutex mtx_;

        std::condition_variable cv_;

        /**
         * Fill the pool with minIdle warm connections.
         */
        void Init();

        /**
         * Create one new connection, trying each address in turn.
         * @return the socket fd, or -1 and sets err
         */
        int Create(std::string& err);

        /**
         * Connect to a single address with a timeout.
         * @return the socket fd, or -1 on failure
         */
        int Connect(const TcpAddress& tcpAddress);

    public:
        /**
         * Create a pool from an address string; the format is 'ip:port',
         * multiple servers are separated by ',' for load-balancing.
         */
        explicit TcpClientPool(std::string address);

        TcpClientPool(std::string address, PoolOption option);

        TcpClientPool(std::string ip, int port);

        TcpClientPool(std::string ip, int port, PoolOption option);

        ~TcpClientPool();

        /**
         * Set the pool option before the pool is used.
         */
        void SetOption(PoolOption option) { option_ = option; }

        /**
         * Borrow a connection, waiting up to 5s for a free pool slot.
         * @return the socket fd, or -1 and sets err
         */
        int Borrow(std::string& err);

        /**
         * Return a healthy connection to the pool.
         */
        void Release(int clientSocket);

        /**
         * Remove a broken connection: close it and free its slot.
         */
        void Remove(int clientSocket);

        /**
         * Remove a connection and borrow a fresh one, mirroring
         * pool.BorrowAfterRemove.
         */
        int BorrowAfterRemove(int clientSocket, std::string& err);
    };
};

#endif //JSONRPC4C_TCP_CLIENT_POOL_H
