#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <thread>

#include "jsonrpc4c/jsonrpc4c.h"
#include "jsonrpc4c/mcp-client.h"

namespace {
    namespace mcp = jsonrpc4c::mcp;
    namespace json = boost::json;

    struct HttpRpc {
        int Add(int a, int b) {
            return a + b;
        }

        std::string Greet(const std::string &who) {
            return "Hello, " + who + "!";
        }
    };

    JSONRPC4C_REGISTER(HttpRpc, (Add, Greet))

    struct ToolRpc {
        int Multiply(int a, int b) {
            return a * b;
        }
    };

    JSONRPC4C_REGISTER(ToolRpc, (Multiply))

    // Starts a server on its own thread and guarantees clean shutdown even
    // when an assertion throws.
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

TEST(StreamableHttpTest, RawJsonRpcCall) {
    ServerThread server(19010);
    server.Server().Register(std::make_shared<HttpRpc>(), "HttpRpc");
    server.Start();

    auto client = jsonrpc4c::NewClient("HttpRpc", "streamable-http", "127.0.0.1:19010");
    EXPECT_EQ(client->Call<int>("Add", 1, 6), 7);
    EXPECT_EQ(client->Call<std::string>("Greet", "http"), "Hello, http!");
    EXPECT_THROW(client->Call<int>("Missing", 1), std::runtime_error);
}

TEST(StreamableHttpTest, TypedClientBindsClassAtConstruction) {
    ServerThread server(19015);
    server.Server().Register(std::make_shared<HttpRpc>(), "HttpRpc");
    server.Start();

    auto client = jsonrpc4c::NewClient<HttpRpc>("streamable-http", "127.0.0.1:19015");
    EXPECT_EQ(client->Call(&HttpRpc::Add, 1, 6), 7);
    EXPECT_EQ(client->Call(&HttpRpc::Greet, "typed"), "Hello, typed!");
}

TEST(StreamableHttpTest, TypedClientServiceNameOverride) {
    ServerThread server(19016);
    server.Server().Register(std::make_shared<HttpRpc>(), "AliasRpc");
    server.Start();

    auto client = jsonrpc4c::NewClient<HttpRpc>("streamable-http", "127.0.0.1:19016", "AliasRpc");
    EXPECT_EQ(client->Call(&HttpRpc::Add, 2, 3), 5);
}

TEST(StreamableHttpTest, McpHandshakeAndTools) {
    ServerThread server(19011);
    server.Server().AddService(std::make_shared<jsonrpc4c::ToolService<ToolRpc>>(
            std::make_shared<ToolRpc>(), "ToolRpc"));
    server.Start();

    jsonrpc4c::StreamableHttpTransport transport("127.0.0.1", 19011);
    mcp::Client client(transport, {"test-client", "0.1.0"});
    client.Initialize();

    EXPECT_FALSE(transport.SessionId().empty());
    EXPECT_EQ(client.ServerInfo().name, "jsonrpc4c");

    const std::vector<mcp::Tool> tools = client.ListTools();
    ASSERT_EQ(tools.size(), 1u);
    EXPECT_EQ(tools[0].name, "ToolRpc_Multiply");
    EXPECT_TRUE(tools[0].inputSchema.at("properties").as_object().contains("arg0"));

    const mcp::ToolResult result = client.CallTool("ToolRpc_Multiply", json::object{{"arg0", 3}, {"arg1", 4}});
    EXPECT_FALSE(result.isError);
    EXPECT_EQ(mcp::TextContent(result), "12");
}

TEST(StreamableHttpTest, McpRequestWithoutSessionIsRejected) {
    ServerThread server(19012);
    server.Start();

    json::object request;
    request["jsonrpc"] = "2.0";
    request["id"] = 1;
    request["method"] = "tools/list";

    jsonrpc4c::http::Response response;
    std::string error;
    ASSERT_TRUE(jsonrpc4c::http::Post("127.0.0.1", 19012, "/mcp", jsonrpc4c::http::HeaderMap{},
                                      json::serialize(request), response, error)) << error;
    EXPECT_EQ(response.status, 404);
}

TEST(StreamableHttpTest, NotificationGets202) {
    ServerThread server(19013);
    server.Start();

    // Initialize first to obtain a session.
    jsonrpc4c::StreamableHttpTransport transport("127.0.0.1", 19013);
    mcp::Client client(transport, {"c", "1"});
    client.Initialize();

    json::object notification;
    notification["jsonrpc"] = "2.0";
    notification["method"] = "notifications/cancelled";

    jsonrpc4c::http::HeaderMap headers;
    headers["Mcp-Session-Id"] = transport.SessionId();
    jsonrpc4c::http::Response response;
    std::string error;
    ASSERT_TRUE(jsonrpc4c::http::Post("127.0.0.1", 19013, "/mcp", headers,
                                      json::serialize(notification), response, error)) << error;
    EXPECT_EQ(response.status, 202);
}

TEST(StreamableHttpTest, DeleteEndsSession) {
    ServerThread server(19014);
    server.Start();

    jsonrpc4c::StreamableHttpTransport transport("127.0.0.1", 19014);
    mcp::Client client(transport, {"c", "1"});
    client.Initialize();
    const std::string session = transport.SessionId();

    jsonrpc4c::http::HeaderMap headers;
    headers["Mcp-Session-Id"] = session;

    // DELETE ends the session.
    jsonrpc4c::http::Response response;
    std::string error;
    // Use a raw socket DELETE since http::Post only speaks POST.
    {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(19014);
        inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
        ASSERT_EQ(connect(fd, (struct sockaddr *) &address, sizeof(address)), 0);
        std::string payload = "DELETE /mcp HTTP/1.1\r\nHost: 127.0.0.1:19014\r\nMcp-Session-Id: " +
                              session + "\r\nConnection: close\r\n\r\n";
        ASSERT_GT(send(fd, payload.c_str(), payload.size(), 0), 0);
        std::string data;
        char buffer[1024];
        while (true) {
            int received = recv(fd, buffer, sizeof(buffer), 0);
            if (received <= 0) {
                break;
            }
            data.append(buffer, received);
        }
        close(fd);
        EXPECT_NE(data.find("200"), std::string::npos);
    }

    // The old session id is no longer valid.
    ASSERT_TRUE(jsonrpc4c::http::Post("127.0.0.1", 19014, "/mcp", headers,
                                      R"({"jsonrpc":"2.0","id":9,"method":"tools/list"})",
                                      response, error)) << error;
    EXPECT_EQ(response.status, 404);
}
