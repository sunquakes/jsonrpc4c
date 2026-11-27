#ifndef JSONRPC4C_MCP_SERVER_H
#define JSONRPC4C_MCP_SERVER_H

#include "jsonrpc4c/mcp-types.h"
#include "jsonrpc4c/transport.h"

#include <map>
#include <optional>
#include <string>

namespace jsonrpc4c::mcp {
    /**
     * Tools-only MCP server.
     *
     * Mirrors the way jsonrpc4go exposes services: register a handler, then
     * serve. Handles initialize, notifications/initialized, ping, tools/list
     * and tools/call.
     */
    class Server {
    private:
        struct Entry {
            Tool tool;
            ToolHandler handler;
        };

        Implementation info_;

        std::string protocolVersion_;

        std::map<std::string, Entry> tools_;

        bool initialized_ = false;

        json::value Result(const json::value &id, json::value result) const;

        json::value InitializeResult(const json::value &id, const json::object *params) const;

        json::value ToolsListResult(const json::value &id) const;

        json::value ToolsCallResult(const json::value &id, const json::object *params) const;

    public:
        explicit Server(Implementation info, std::string protocolVersion = kProtocolVersion);

        /**
         * Register a tool. Registering the same name twice replaces the handler
         * and the advertised tool definition.
         */
        void AddTool(Tool tool, ToolHandler handler);

        /**
         * Decode one message and produce the response. Returns std::nullopt for
         * notifications, which must not be answered.
         */
        std::optional<json::value> HandleMessage(const json::value &message);

        /**
         * Serve messages until the transport is closed.
         */
        void Run(Transport &transport);

        bool Initialized() const {
            return initialized_;
        }
    };
}

#endif //JSONRPC4C_MCP_SERVER_H
