#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>

#include "jsonrpc4c/jsonrpc4c.h"
#include "jsonrpc4c/mcp-client.h"

namespace {
    namespace mcp = jsonrpc4c::mcp;
    namespace json = boost::json;

    // One macro declares the abstract interface, the concrete stub used by
    // NewClient<InterfaceRpc>(), and the parameter-name schema.
    JSONRPC4C_INTERFACE(InterfaceRpc,
                        (int, Add, ((int, a), (int, b))),
                        (std::string, Greet, ((const std::string &, who))),
                        (void, Reset, ()))

    // Server side: a plain registered object whose service name matches the
    // interface name, so the stub's "InterfaceRpc/Method" calls resolve.
    struct InterfaceRpcImpl {
        int Add(int a, int b) {
            return a + b;
        }

        std::string Greet(const std::string &who) {
            return "Hello, " + who + "!";
        }

        void Reset() {
        }
    };

    JSONRPC4C_REGISTER(InterfaceRpcImpl, (Add, Greet, Reset))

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

TEST(InterfaceTest, StubCallsWireMethods) {
    ServerThread server(19017);
    server.Server().Register(std::make_shared<InterfaceRpcImpl>(), "InterfaceRpc");
    server.Start();

    auto client = jsonrpc4c::NewClient<InterfaceRpc>("streamable-http", "127.0.0.1:19017");
    EXPECT_EQ(client->Add(1, 6), 7);
    EXPECT_EQ(client->Greet("iface"), "Hello, iface!");
    EXPECT_NO_THROW(client->Reset());
}

TEST(InterfaceTest, SchemaUsesDeclaredParameterNames) {
    ServerThread server(19018);
    server.Server().AddService(std::make_shared<jsonrpc4c::ToolService<InterfaceRpcImpl>>(
            std::make_shared<InterfaceRpcImpl>(), "InterfaceRpc"));
    server.Start();

    jsonrpc4c::StreamableHttpTransport transport("127.0.0.1", 19018);
    mcp::Client client(transport, {"test-client", "0.1.0"});
    client.Initialize();

    const std::vector<mcp::Tool> tools = client.ListTools();
    const mcp::Tool *add = nullptr;
    for (const mcp::Tool &tool: tools) {
        if (tool.name == "InterfaceRpc_Add") {
            add = &tool;
        }
    }
    ASSERT_NE(add, nullptr);

    const json::object &properties = add->inputSchema.at("properties").as_object();
    EXPECT_TRUE(properties.contains("a"));
    EXPECT_TRUE(properties.contains("b"));
    EXPECT_FALSE(properties.contains("arg0"));
}
