#include <gtest/gtest.h>

#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "jsonrpc4c/mcp-client.h"
#include "jsonrpc4c/mcp-server.h"

namespace {
    using jsonrpc4c::Transport;
    namespace mcp = jsonrpc4c::mcp;
    namespace json = boost::json;

    std::string Str(const json::value &value) {
        return std::string(value.as_string().c_str());
    }

    // Wires a client to a server in-process: every line the client writes is
    // dispatched to the server and the reply, if any, is queued for reading.
    class LoopbackTransport : public Transport {
    private:
        mcp::Server *server_;

        std::deque<std::string> pending_;

    public:
        explicit LoopbackTransport(mcp::Server &server) : server_(&server) {
        }

        bool ReadLine(std::string &line) override {
            if (pending_.empty()) {
                return false;
            }
            line = pending_.front();
            pending_.pop_front();
            return true;
        }

        bool WriteLine(const std::string &line) override {
            std::optional<json::value> response = server_->HandleMessage(json::parse(line));
            if (response.has_value()) {
                pending_.push_back(json::serialize(*response));
            }
            return true;
        }
    };

    class MemoryTransport : public Transport {
    public:
        std::deque<std::string> input;

        std::vector<std::string> output;

        bool ReadLine(std::string &line) override {
            if (input.empty()) {
                return false;
            }
            line = input.front();
            input.pop_front();
            return true;
        }

        bool WriteLine(const std::string &line) override {
            output.push_back(line);
            return true;
        }
    };

    mcp::Server MakeServer() {
        mcp::Server server({"test-server", "0.1.0"});

        mcp::Tool add;
        add.name = "add";
        add.description = "Add two integers";
        add.inputSchema = json::object{
                {"type", "object"},
                {"properties", json::object{
                        {"a", json::object{{"type", "integer"}}},
                        {"b", json::object{{"type", "integer"}}},
                }},
                {"required", json::array{"a", "b"}},
        };
        server.AddTool(add, [](const json::object &arguments) {
            const long long a = arguments.at("a").as_int64();
            const long long b = arguments.at("b").as_int64();
            return mcp::ToolResult::Text(std::to_string(a + b));
        });

        mcp::Tool fail;
        fail.name = "fail";
        fail.description = "Always throws";
        server.AddTool(fail, [](const json::object &) -> mcp::ToolResult {
            throw std::runtime_error("boom");
        });

        return server;
    }
}

TEST(McpServer, NegotiatesRequestedProtocolVersion) {
    mcp::Server server({"s", "1"});

    std::optional<json::value> response = server.HandleMessage(json::parse(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"c","version":"1"}}})"));

    ASSERT_TRUE(response.has_value());
    const json::object &result = response->as_object().at("result").as_object();
    EXPECT_EQ(Str(result.at("protocolVersion")), "2024-11-05");
    EXPECT_TRUE(result.at("capabilities").as_object().contains("tools"));
    EXPECT_EQ(Str(result.at("serverInfo").as_object().at("name")), "s");
}

TEST(McpServer, FallsBackToLatestProtocolVersion) {
    mcp::Server server({"s", "1"});

    std::optional<json::value> response = server.HandleMessage(json::parse(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"1999-01-01","capabilities":{}}})"));

    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(Str(response->as_object().at("result").as_object().at("protocolVersion")), mcp::kProtocolVersion);
}

TEST(McpServer, IgnoresNotifications) {
    mcp::Server server({"s", "1"});

    EXPECT_FALSE(server.HandleMessage(json::parse(
            R"({"jsonrpc":"2.0","method":"notifications/initialized"})")).has_value());
    EXPECT_TRUE(server.Initialized());
}

TEST(McpServer, RejectsUnknownTool) {
    mcp::Server server = MakeServer();

    std::optional<json::value> response = server.HandleMessage(json::parse(
            R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"missing","arguments":{}}})"));

    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->as_object().contains("error"));
    EXPECT_EQ(response->as_object().at("error").as_object().at("code").as_int64(), -32602);
}

TEST(McpServer, ReportsThrownToolErrorsAsContent) {
    mcp::Server server = MakeServer();

    std::optional<json::value> response = server.HandleMessage(json::parse(
            R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"fail","arguments":{}}})"));

    ASSERT_TRUE(response.has_value());
    const json::object &result = response->as_object().at("result").as_object();
    EXPECT_TRUE(result.at("isError").as_bool());
    EXPECT_EQ(Str(result.at("content").as_array().at(0).as_object().at("text")), "boom");
}

TEST(McpServer, ServesUntilEofAndReportsParseErrors) {
    mcp::Server server({"s", "1"});
    MemoryTransport transport;
    transport.input.push_back("not json");
    transport.input.push_back(R"({"jsonrpc":"2.0","id":1,"method":"ping"})");

    server.Run(transport);

    ASSERT_EQ(transport.output.size(), 2u);
    const json::value parseErrorValue = json::parse(transport.output[0]);
    const json::object &parseError = parseErrorValue.as_object();
    EXPECT_EQ(parseError.at("error").as_object().at("code").as_int64(), -32700);
    EXPECT_TRUE(parseError.at("id").is_null());

    const json::value pongValue = json::parse(transport.output[1]);
    const json::object &pong = pongValue.as_object();
    EXPECT_TRUE(pong.at("result").is_object());
}

TEST(McpClient, HandshakeListAndCall) {
    mcp::Server server = MakeServer();
    LoopbackTransport transport(server);
    mcp::Client client(transport, {"test-client", "0.1.0"});

    ASSERT_FALSE(client.Initialized());
    client.Initialize();

    EXPECT_TRUE(client.Initialized());
    EXPECT_EQ(client.ProtocolVersion(), mcp::kProtocolVersion);
    EXPECT_EQ(client.ServerInfo().name, "test-server");

    const std::vector<mcp::Tool> tools = client.ListTools();
    ASSERT_EQ(tools.size(), 2u);
    EXPECT_EQ(tools[0].name, "add");
    EXPECT_TRUE(tools[0].inputSchema.contains("required"));

    const mcp::ToolResult result = client.CallTool("add", json::object{{"a", 2}, {"b", 3}});
    EXPECT_FALSE(result.isError);
    EXPECT_EQ(mcp::TextContent(result), "5");
}

TEST(McpClient, ThrowsOnRpcError) {
    mcp::Server server = MakeServer();
    LoopbackTransport transport(server);
    mcp::Client client(transport, {"c", "1"});
    client.Initialize();

    EXPECT_THROW(client.CallTool("missing"), std::runtime_error);
}
