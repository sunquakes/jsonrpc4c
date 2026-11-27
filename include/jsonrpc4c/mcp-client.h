#ifndef JSONRPC4C_MCP_CLIENT_H
#define JSONRPC4C_MCP_CLIENT_H

#include "jsonrpc4c/mcp-types.h"
#include "jsonrpc4c/transport.h"

#include <string>
#include <vector>

namespace jsonrpc4c::mcp {
    /**
     * Tools-only MCP client: performs the initialize handshake, then issues
     * tools/list and tools/call requests over a transport.
     */
    class Client {
    private:
        Transport &transport_;

        Implementation info_;

        int nextId_ = 1;

        std::string protocolVersion_;

        Implementation serverInfo_;

        bool initialized_ = false;

        json::value Request(const std::string &method, json::value params);

        void Notify(const std::string &method, json::value params);

    public:
        Client(Transport &transport, Implementation info);

        /**
         * Run the initialize handshake and send notifications/initialized.
         * Throws std::runtime_error when the server rejects the handshake.
         */
        void Initialize();

        std::vector<Tool> ListTools();

        ToolResult CallTool(const std::string &name, const json::object &arguments = json::object{});

        const Implementation &ServerInfo() const {
            return serverInfo_;
        }

        const std::string &ProtocolVersion() const {
            return protocolVersion_;
        }

        bool Initialized() const {
            return initialized_;
        }
    };
}

#endif //JSONRPC4C_MCP_CLIENT_H
