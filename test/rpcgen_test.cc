#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>

#include "jsonrpc4c/jsonrpc4c.h"
#include "jsonrpc4c/mcp-client.h"

// Produced by rpcgen from test/rpcgen/GeneratedRpc.json at build time.
#include "GeneratedRpc_client.h"

namespace {
    namespace mcp = jsonrpc4c::mcp;
    namespace json = boost::json;

    // Server side object with the same shape as the generated interface.
    struct GeneratedRpcImpl {
        int Add(int a, int b) {
            return a + b;
        }

        std::string Greet(const std::string &who) {
            return "Hello, " + who + "!";
        }

        void Reset() {
        }
    };

    JSONRPC4C_REGISTER(GeneratedRpcImpl, (Add, Greet, Reset))

    class ServerThread {
    private:
        std::unique_ptr<jsonrpc4c::StreamableHttpServer> server_;

        std::thread thread_;

    public:
        explicit ServerThread(int port) : server_(jsonrpc4c::NewServer("streamable-http", port)) {
        }

        ~ServerThread() {
            server_->Stop();
            if (thread_.joinable()) {
                thread_.join();
            }
        }

        ServerThread(const ServerThread &) = delete;

        ServerThread &operator=(const ServerThread &) = delete;

        jsonrpc4c::StreamableHttpServer &Server() {
            return *server_;
        }

        void Start() {
            thread_ = std::thread([this] {
                server_->Start();
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
    };
}

TEST(RpcgenTest, GeneratedClientCallsWireMethods) {
    ServerThread server(19019);
    server.Server().Register(std::make_shared<GeneratedRpcImpl>(), "GeneratedRpc");
    server.Start();

    auto client = jsonrpc4c::NewClient<GeneratedRpc>("streamable-http", "127.0.0.1:19019");
    EXPECT_EQ(client->Add(2, 5), 7);
    EXPECT_EQ(client->Greet("rpcgen"), "Hello, rpcgen!");
    EXPECT_NO_THROW(client->Reset());
}

TEST(RpcgenTest, GeneratedSchemaUsesDeclaredParameterNames) {
    ServerThread server(19020);
    server.Server().AddService(std::make_shared<jsonrpc4c::ToolService<GeneratedRpcImpl>>(
            std::make_shared<GeneratedRpcImpl>(), "GeneratedRpc"));
    server.Start();

    jsonrpc4c::StreamableHttpTransport transport("127.0.0.1", 19020);
    mcp::Client client(transport, {"test-client", "0.1.0"});
    client.Initialize();

    const std::vector<mcp::Tool> tools = client.ListTools();
    const mcp::Tool *add = nullptr;
    for (const mcp::Tool &tool: tools) {
        if (tool.name == "GeneratedRpc_Add") {
            add = &tool;
        }
    }
    ASSERT_NE(add, nullptr);

    const json::object &properties = add->inputSchema.at("properties").as_object();
    EXPECT_TRUE(properties.contains("a"));
    EXPECT_TRUE(properties.contains("b"));
    EXPECT_FALSE(properties.contains("arg0"));
}
