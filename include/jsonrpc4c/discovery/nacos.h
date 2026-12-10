#ifndef JSONRPC4C_DISCOVERY_NACOS_H
#define JSONRPC4C_DISCOVERY_NACOS_H

#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "jsonrpc4c/discovery.h"
#include "jsonrpc4c/http.h"

namespace jsonrpc4c {
    /**
     * Nacos driver.
     *
     * URL options (query string):
     *   token      access token
     *   ephemeral  "true" (default) enables the heartbeat task
     *   namespaceId, groupName, clusterName ... are forwarded to Nacos as-is
     */
    class NacosDiscovery : public Discovery {
    public:
        explicit NacosDiscovery(const std::string &url);

        ~NacosDiscovery() override;

        void Register(const std::string &name,
                      const std::string &protocol,
                      const std::string &hostname,
                      int port) override;

        std::string Get(const std::string &name) override;

        void Close() override;

        NacosDiscovery(const NacosDiscovery &) = delete;

        NacosDiscovery &operator=(const NacosDiscovery &) = delete;

    private:
        struct Instance {
            std::string name;
            std::string ip;
            int port;
        };

        void HeartbeatLoop();

        void DoHeartbeat();

        void Beat(const Instance &instance);

        HttpUrl url_;
        std::string ephemeral_;
        std::atomic<bool> running_{false};

        std::mutex mutex_;
        std::condition_variable wakeup_;
        std::vector<Instance> instances_;
        std::map<std::string, int> retries_;
        std::thread heartbeatThread_;
    };
}

#endif //JSONRPC4C_DISCOVERY_NACOS_H
