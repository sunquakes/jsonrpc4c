#include <gtest/gtest.h>

#include <stdexcept>

#include "jsonrpc4c/mcp-client.h"
#include "jsonrpc4c/mcp-server.h"
#include "jsonrpc4c/service.h"

namespace {
    using jsonrpc4c::Transport;
    namespace mcp = jsonrpc4c::mcp;
    namespace json = boost::json;

    struct MathRpc {
        int calls = 0;

        int Add(int a, int b) {
            return a + b;
        }

        std::string Greet(const std::string &who) {
            return "Hello, " + who + "!";
        }

        void Touch() {
            calls++;
        }
    };

    JSONRPC4C_REGISTER(MathRpc, (Add, Greet, Touch))

    jsonrpc4c::json::value Parse(const char *text) {
        return json::parse(text);
    }
}

TEST(ServiceTest, DispatcherCallsReflectedMethods) {
    jsonrpc4c::Dispatcher dispatcher;
    dispatcher.Register(std::make_shared<MathRpc>(), "MathRpc");

    auto response = dispatcher.Handle(Parse(
            R"({"jsonrpc":"2.0","id":"1","method":"MathRpc/Add","params":[1,6]})"));
    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(response->as_object().at("result").as_int64(), 7);

    response = dispatcher.Handle(Parse(
            R"({"jsonrpc":"2.0","id":"2","method":"MathRpc/Greet","params":["world"]})"));
    ASSERT_TRUE(response.has_value());
    EXPECT_EQ(response->as_object().at("result").as_string(), "Hello, world!");
}

TEST(ServiceTest, DispatcherReportsErrors) {
    jsonrpc4c::Dispatcher dispatcher;
    dispatcher.Register(std::make_shared<MathRpc>(), "MathRpc");

    auto missing = dispatcher.Handle(Parse(
            R"({"jsonrpc":"2.0","id":"1","method":"MathRpc/Nope","params":[]})"));
    ASSERT_TRUE(missing.has_value());
    EXPECT_EQ(missing->as_object().at("error").as_object().at("code").as_int64(), -32601);

    auto wrongCount = dispatcher.Handle(Parse(
            R"({"jsonrpc":"2.0","id":"2","method":"MathRpc/Add","params":[1]})"));
    ASSERT_TRUE(wrongCount.has_value());
    EXPECT_EQ(wrongCount->as_object().at("error").as_object().at("code").as_int64(), -32602);
}

TEST(ServiceTest, NotificationRunsSideEffectsWithoutReply) {
    auto object = std::make_shared<MathRpc>();
    jsonrpc4c::Dispatcher dispatcher;
    dispatcher.Register(object, "MathRpc");

    EXPECT_FALSE(dispatcher.Handle(Parse(
            R"({"jsonrpc":"2.0","method":"MathRpc/Touch"})")).has_value());
    EXPECT_EQ(object->calls, 1);
}

TEST(ServiceTest, BatchRequests) {
    jsonrpc4c::Dispatcher dispatcher;
    dispatcher.Register(std::make_shared<MathRpc>(), "MathRpc");

    auto response = dispatcher.Handle(Parse(R"([
        {"jsonrpc":"2.0","id":"1","method":"MathRpc/Add","params":[2,3]},
        {"jsonrpc":"2.0","id":"2","method":"MathRpc/Greet","params":["go"]}
    ])"));
    ASSERT_TRUE(response.has_value());
    ASSERT_TRUE(response->is_array());
    ASSERT_EQ(response->as_array().size(), 2u);
    EXPECT_EQ(response->as_array()[0].as_object().at("result").as_int64(), 5);
    EXPECT_EQ(response->as_array()[1].as_object().at("result").as_string(), "Hello, go!");
}

TEST(ServiceTest, McpToolsGeneratedFromService) {
    mcp::Server server({"s", "1"});
    server.AddService(std::make_shared<jsonrpc4c::ToolService<MathRpc>>(
            std::make_shared<MathRpc>(), "MathRpc"));

    auto list = server.HandleMessage(Parse(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})"));
    ASSERT_TRUE(list.has_value());
    const json::array &tools = list->as_object().at("result").as_object().at("tools").as_array();
    ASSERT_EQ(tools.size(), 3u);

    const json::object &add = tools[0].as_object();
    EXPECT_EQ(add.at("name").as_string(), "MathRpc_Add");
    const json::object &schema = add.at("inputSchema").as_object();
    EXPECT_TRUE(schema.at("properties").as_object().contains("arg0"));
    EXPECT_TRUE(schema.at("properties").as_object().contains("arg1"));
    EXPECT_EQ(schema.at("properties").as_object().at("arg0").as_object().at("type").as_string(), "integer");

    auto call = server.HandleMessage(Parse(R"(
        {"jsonrpc":"2.0","id":2,"method":"tools/call",
         "params":{"name":"MathRpc_Add","arguments":{"arg0":1,"arg1":6}}})"));
    ASSERT_TRUE(call.has_value());
    const json::object &result = call->as_object().at("result").as_object();
    EXPECT_FALSE(result.at("isError").as_bool());
    EXPECT_EQ(result.at("content").as_array()[0].as_object().at("text").as_string(), "7");
}

TEST(ServiceTest, McpToolMissingArgumentIsError) {
    mcp::Server server({"s", "1"});
    server.AddService(std::make_shared<jsonrpc4c::ToolService<MathRpc>>(
            std::make_shared<MathRpc>(), "MathRpc"));

    auto call = server.HandleMessage(Parse(R"(
        {"jsonrpc":"2.0","id":3,"method":"tools/call",
         "params":{"name":"MathRpc_Add","arguments":{"arg0":1}}})"));
    ASSERT_TRUE(call.has_value());
    const json::object &result = call->as_object().at("result").as_object();
    EXPECT_TRUE(result.at("isError").as_bool());
}
