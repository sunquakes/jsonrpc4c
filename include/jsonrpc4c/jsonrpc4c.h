#ifndef JSONRPC4C_JSONRPC4C_H
#define JSONRPC4C_JSONRPC4C_H

#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "jsonrpc4c/mcp-client.h"
#include "jsonrpc4c/service.h"
#include "jsonrpc4c/streamable-http-client.h"
#include "jsonrpc4c/streamable-http-server.h"

namespace jsonrpc4c {
    namespace detail {
        inline void SplitHostPort(const std::string &address, std::string &host, int &port) {
            std::size_t separator = address.rfind(':');
            if (separator == std::string::npos || separator == 0 || separator + 1 >= address.size()) {
                throw std::runtime_error("Address must be host:port, got: " + address);
            }
            host = address.substr(0, separator);
            port = std::stoi(address.substr(separator + 1));
        }
    }

    /**
     * Factory in the jsonrpc4js / jsonrpc4go style:
     *
     *   auto server = jsonrpc4c::NewServer("streamable-http", 3200);
     *   server->Register(std::make_shared<TcpRpc>(), "TcpRpc");
     *   server->Start();
     */
    inline std::unique_ptr<StreamableHttpServer> NewServer(const std::string &protocol, int port) {
        if (protocol != "streamable-http") {
            throw std::runtime_error("Unsupported protocol: " + protocol);
        }
        return std::make_unique<StreamableHttpServer>(port);
    }

    /**
     *   auto client = jsonrpc4c::NewClient("TcpRpc", "streamable-http", "localhost:3200");
     *   int sum = client->Call<int>("add", 1, 2);
     */
    inline std::unique_ptr<StreamableHttpClient> NewClient(const std::string &service,
                                                           const std::string &protocol,
                                                           const std::string &address) {
        if (protocol != "streamable-http") {
            throw std::runtime_error("Unsupported protocol: " + protocol);
        }

        std::string host;
        int port = 0;
        detail::SplitHostPort(address, host, port);
        return std::make_unique<StreamableHttpClient>(service, std::move(host), port);
    }

    /**
     * Typed client bound to a registered class — no method-name strings:
     *
     *   auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
     *   int sum = client->Call(&IntRpc::Add, 1, 6);
     *
     * The service name defaults to the class name recorded by
     * JSONRPC4C_REGISTER; pass one explicitly to override.
     */
    template<class C>
    std::enable_if_t<!detail::HasStub<C>::value, std::unique_ptr<TypedClient<C>>>
    NewClient(const std::string &protocol,
              const std::string &address,
              const std::string &service = std::string()) {
        if (protocol != "streamable-http") {
            throw std::runtime_error("Unsupported protocol: " + protocol);
        }

        std::string host;
        int port = 0;
        detail::SplitHostPort(address, host, port);
        return std::make_unique<TypedClient<C>>(std::move(host), port, std::move(service));
    }

    /**
     * Client for an interface declared with JSONRPC4C_INTERFACE — plain
     * method calls, no strings and no member pointers:
     *
     *   auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
     *   int sum = client->Add(1, 6);
     *
     * The service name is the interface class name, and the generated stub is
     * found through detail::StubFor, so the two overloads never collide.
     */
    template<class C>
    std::enable_if_t<detail::HasStub<C>::value, std::shared_ptr<C>>
    NewClient(const std::string &protocol, const std::string &address) {
        if (protocol != "streamable-http") {
            throw std::runtime_error("Unsupported protocol: " + protocol);
        }

        std::string host;
        int port = 0;
        detail::SplitHostPort(address, host, port);
        return std::make_shared<detail::StubOf<C>>(std::move(host), port);
    }
}

#endif //JSONRPC4C_JSONRPC4C_H
