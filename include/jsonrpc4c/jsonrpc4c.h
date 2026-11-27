#ifndef JSONRPC4C_JSONRPC4C_H
#define JSONRPC4C_JSONRPC4C_H

#include <memory>
#include <stdexcept>
#include <string>

#include "jsonrpc4c/mcp-client.h"
#include "jsonrpc4c/streamable-http-client.h"
#include "jsonrpc4c/streamable-http-server.h"

namespace jsonrpc4c {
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

        std::size_t separator = address.rfind(':');
        if (separator == std::string::npos || separator == 0 || separator + 1 >= address.size()) {
            throw std::runtime_error("Address must be host:port, got: " + address);
        }
        std::string host = address.substr(0, separator);
        int port = std::stoi(address.substr(separator + 1));
        return std::make_unique<StreamableHttpClient>(service, host, port);
    }
}

#endif //JSONRPC4C_JSONRPC4C_H
