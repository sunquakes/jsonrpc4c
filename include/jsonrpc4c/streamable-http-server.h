#ifndef JSONRPC4C_STREAMABLE_HTTP_SERVER_H
#define JSONRPC4C_STREAMABLE_HTTP_SERVER_H

#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <string>

#include "jsonrpc4c/http.h"
#include "jsonrpc4c/mcp-server.h"
#include "jsonrpc4c/service.h"

namespace jsonrpc4c {
    /**
     * MCP-compatible Streamable HTTP server. Everything is served on a single
     * POST /mcp endpoint: MCP methods (initialize, ping, tools/*) run through
     * an embedded mcp::Server with Mcp-Session-Id handling, and plain
     * JSON-RPC calls ("Service/Method" with positional params) run through
     * the Dispatcher, mirroring the Go implementation's streamable-http
     * transport.
     */
    class StreamableHttpServer {
    private:
        int port_;

        std::atomic<int> serverSocket_{-1};

        std::atomic<bool> isClosed_{false};

        Dispatcher dispatcher_;

        std::unique_ptr<mcp::Server> mcpServer_;

        std::mutex sessionMutex_;

        std::set<std::string> sessions_;

        static bool IsMcpMethod(const std::string &method);

        void HandleRequest(const http::Request &request, http::Response &response);

        void HandleConnection(int clientSocket);

    public:
        explicit StreamableHttpServer(int port,
                                      mcp::Implementation info = {"jsonrpc4c", "1.0.0"});

        ~StreamableHttpServer();

        StreamableHttpServer(const StreamableHttpServer &) = delete;

        StreamableHttpServer &operator=(const StreamableHttpServer &) = delete;

        /**
         * Register a service; its methods are callable as "Name/Method".
         */
        template<class C>
        void Register(std::shared_ptr<C> object, std::string name) {
            dispatcher_.Register(std::move(object), std::move(name));
        }

        /**
         * Publish a service's methods as MCP tools.
         */
        void AddService(const std::shared_ptr<ServiceBase> &service);

        /**
         * Publish a single MCP tool.
         */
        void AddTool(mcp::Tool tool, mcp::ToolHandler handler);

        /**
         * Serve requests until Stop() (blocking; run on its own thread).
         */
        void Start();

        void Stop();
    };
}

#endif //JSONRPC4C_STREAMABLE_HTTP_SERVER_H
