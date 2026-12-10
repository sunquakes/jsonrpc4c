#ifndef JSONRPC4C_DISCOVERY_ETCD_H
#define JSONRPC4C_DISCOVERY_ETCD_H

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "jsonrpc4c/discovery.h"
#include "jsonrpc4c/http.h"

namespace jsonrpc4c {
    /**
     * etcd driver built on etcd's v3 HTTP/JSON gateway (/v3/*), so no gRPC
     * dependency is needed.
     *
     * Keys are stored as "<service>/<host>:<port>" under a short TTL lease and
     * refreshed by a background heartbeat. A lookup ranges over the
     * "<service>/" prefix and decodes every instance.
     */
    class EtcdDiscovery : public Discovery {
    public:
        explicit EtcdDiscovery(const std::string &url, int ttlSeconds = 10);

        ~EtcdDiscovery() override;

        void Register(const std::string &name,
                      const std::string &protocol,
                      const std::string &hostname,
                      int port) override;

        std::string Get(const std::string &name) override;

        void Close() override;

        EtcdDiscovery(const EtcdDiscovery &) = delete;

        EtcdDiscovery &operator=(const EtcdDiscovery &) = delete;

    private:
        struct Registration {
            std::string key;
            std::string value;
        };

        std::string Post(const std::string &path, const std::string &body) const;

        void Put(const Registration &registration);

        void HeartbeatLoop();

        void DoHeartbeat();

        HttpUrl url_;
        int ttl_;
        std::atomic<bool> running_{false};

        std::mutex mutex_;
        std::condition_variable wakeup_;
        std::vector<Registration> registrations_;
        std::thread heartbeatThread_;
    };
}

#endif //JSONRPC4C_DISCOVERY_ETCD_H
