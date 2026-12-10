#ifndef JSONRPC4C_DISCOVERY_H
#define JSONRPC4C_DISCOVERY_H

#include <string>

namespace jsonrpc4c {
    /**
     * Service discovery driver, the counterpart of jsonrpc4go's discovery.Driver.
     *
     * Concrete drivers live in jsonrpc4c/discovery/{consul,nacos,etcd}.h and
     * only rely on the built-in HTTP client, so no third-party registry SDK is
     * required.
     */
    class Discovery {
    public:
        virtual ~Discovery() = default;

        /**
         * Register the current node under a service name.
         *
         * @param name     service name, e.g. "IntRpc"
         * @param protocol transport protocol, e.g. "tcp", "http", "https"
         * @param hostname advertised host, e.g. "127.0.0.1"
         * @param port     advertised port
         */
        virtual void Register(const std::string &name,
                              const std::string &protocol,
                              const std::string &hostname,
                              int port) = 0;

        /**
         * Resolve healthy instances of a service.
         *
         * @return comma separated "host:port" list, e.g. "10.0.0.1:9000,10.0.0.2:9000"
         */
        virtual std::string Get(const std::string &name) = 0;

        /**
         * Stop background work (heartbeats) and release resources.
         */
        virtual void Close() {}
    };
}

#endif //JSONRPC4C_DISCOVERY_H
