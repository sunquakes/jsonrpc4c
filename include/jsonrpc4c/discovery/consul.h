#ifndef JSONRPC4C_DISCOVERY_CONSUL_H
#define JSONRPC4C_DISCOVERY_CONSUL_H

#include <string>

#include "jsonrpc4c/discovery.h"
#include "jsonrpc4c/http.h"

namespace jsonrpc4c {
    /**
     * Consul driver.
     *
     * URL options (query string):
     *   token      ACL token
     *   check      "true" to register a health check
     *   instanceId unique id of this node, used to build the service ID
     *   interval   health check interval, default "30s"
     *   timeout    health check timeout, default "10s"
     */
    class ConsulDiscovery : public Discovery {
    public:
        explicit ConsulDiscovery(const std::string &url);

        void Register(const std::string &name,
                      const std::string &protocol,
                      const std::string &hostname,
                      int port) override;

        std::string Get(const std::string &name) override;

    private:
        HttpResponse Request(const std::string &method,
                             const std::string &path,
                             const std::string &body) const;

        HttpUrl url_;
        std::string token_;
    };
}

#endif //JSONRPC4C_DISCOVERY_CONSUL_H
