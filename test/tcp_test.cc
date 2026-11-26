#include <gtest/gtest.h>
#include <jsonrpc4c/tcp-server.h>
#include <jsonrpc4c/tcp-client.h>
#include <thread>
#include <chrono>

using namespace jsonrpc4c;

struct Result {
    int sum = 0;
};
JSONRPC4C_REGISTER(Result, (sum))

class IntRpc {
public:
    int stored = 0;

    int Add(int a, int b) {
        return a + b;
    }

    Result Add2(int a, int b) {
        return Result{a + b};
    }

    void SetStored(int value) {
        stored = value;
    }

    int Fail() {
        throw RpcError("custom failure");
    }
};
JSONRPC4C_REGISTER(IntRpc, (Add, Add2, SetStored, Fail))

static void WaitForServer(int port) {
    for (int i = 0; i < 100; i++) {
        TcpClientPool probe("127.0.0.1", port);
        std::string err;
        int conn = probe.Borrow(err);
        if (conn >= 0) {
            probe.Release(conn);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    FAIL() << "server on port " << port << " never started";
}

TEST(TcpTestSuite, ServerHandlerDispatchTest) {
    IntRpc svc;
    TcpServer server(0);
    server.Register("IntRpc", &svc);

    // Unary call
    std::string resp = server.Handler(
            R"({"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]})");
    auto obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("id"), "1");
    ASSERT_EQ(obj.at("result"), 7);

    // Struct result
    resp = server.Handler(R"({"id":2,"jsonrpc":"2.0","method":"IntRpc/Add2","params":[2,3]})");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("result").as_object().at("sum"), 5);
    ASSERT_EQ(obj.at("id"), 2); // numeric ids round-trip with their type

    // Method not found
    resp = server.Handler(R"({"id":"3","jsonrpc":"2.0","method":"IntRpc/Missing","params":[]})");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("error").as_object().at("code"), -32601);

    // Invalid params (wrong arity)
    resp = server.Handler(R"({"id":"4","jsonrpc":"2.0","method":"IntRpc/Add","params":[1]})");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("error").as_object().at("code"), -32602);

    // Custom error from a thrown RpcError
    resp = server.Handler(R"({"id":"5","jsonrpc":"2.0","method":"IntRpc/Fail","params":[]})");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("error").as_object().at("code"), -32000);
    ASSERT_EQ(obj.at("error").as_object().at("message"), "custom failure");

    // Parse error
    resp = server.Handler("{not json");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("error").as_object().at("code"), -32700);

    // Empty batch is an invalid request
    resp = server.Handler("[]");
    obj = boost::json::parse(resp).as_object();
    ASSERT_EQ(obj.at("error").as_object().at("code"), -32600);

    // Batch call
    resp = server.Handler(
            R"([{"id":"6","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]},)"
            R"({"id":"7","jsonrpc":"2.0","method":"IntRpc/Missing","params":[]}])");
    auto arr = boost::json::parse(resp).as_array();
    ASSERT_EQ(arr.size(), 2);
    ASSERT_EQ(arr[0].as_object().at("result"), 7);
    ASSERT_EQ(arr[1].as_object().at("error").as_object().at("code"), -32601);
}

TEST(TcpTestSuite, CommunicationTest) {
    IntRpc svc;
    TcpServer server(19001);
    server.Register("IntRpc", &svc);
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19001);

    TcpClient client("IntRpc", "127.0.0.1:19001");

    auto [sum, err] = client.Call<int>("Add", 1, 6);
    ASSERT_EQ(err, "");
    ASSERT_EQ(sum, 7);

    auto [res, err2] = client.Call<Result>("Add2", 2, 3);
    ASSERT_EQ(err2, "");
    ASSERT_EQ(res.sum, 5);

    // Notify: no result, only an error.
    ASSERT_EQ(client.Notify("SetStored", 42), "");
    ASSERT_EQ(svc.stored, 42);

    // Errors surface as messages, like Go's (T, error).
    auto [v3, err3] = client.Call<int>("Missing", 1, 2);
    ASSERT_EQ(err3, "Method not found");
    auto [v4, err4] = client.Call<int>("Add", 1);
    ASSERT_EQ(err4, "Invalid params");
    auto [v5, err5] = client.Call<int>("Fail");
    ASSERT_EQ(err5, "custom failure");

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, BatchCallTest) {
    IntRpc svc;
    TcpServer server(19002);
    server.Register("IntRpc", &svc);
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19002);

    TcpClient client("IntRpc", "127.0.0.1:19002");
    client.BatchAppend("Add", 1, 6);
    client.BatchAppend("Missing", 2, 3);
    auto [results, err] = client.BatchCall();
    ASSERT_EQ(err, "");
    ASSERT_EQ(results.size(), 2);
    ASSERT_EQ(results[0].error, "");
    ASSERT_EQ(boost::json::value_to<int>(results[0].result), 7);
    ASSERT_EQ(results[1].error, "Method not found");

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, BindTest) {
    IntRpc svc;
    TcpServer server(19003);
    server.Register("IntRpc", &svc);
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19003);

    TcpClient client("IntRpc", "127.0.0.1:19003");
    auto add = client.Bind<int, int, int>("Add");
    auto [sum, err] = add(1, 6);
    ASSERT_EQ(err, "");
    ASSERT_EQ(sum, 7);

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, HookTest) {
    IntRpc svc;
    TcpServer server(19004);
    server.Register("IntRpc", &svc);
    server.SetBeforeFunc([](const boost::json::value&, const std::string& method, const boost::json::value&) {
        return method == "Add" ? std::string("blocked") : std::string();
    });
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19004);

    TcpClient client("IntRpc", "127.0.0.1:19004");
    auto [v, err] = client.Call<int>("Add", 1, 2);
    ASSERT_EQ(err, "blocked");
    auto [res2, err2] = client.Call<Result>("Add2", 1, 2);
    ASSERT_EQ(err2, "");
    ASSERT_EQ(res2.sum, 3);

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, RateLimitTest) {
    IntRpc svc;
    TcpServer server(19005);
    server.Register("IntRpc", &svc);
    server.SetRateLimit(1, 1); // 1 rps, burst 1
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19005);

    TcpClient client("IntRpc", "127.0.0.1:19005");
    auto [v1, err1] = client.Call<int>("Add", 1, 2);
    ASSERT_EQ(err1, "");
    auto [v2, err2] = client.Call<int>("Add", 1, 2);
    ASSERT_EQ(err2, "Too many requests");

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, CustomPackageEofTest) {
    IntRpc svc;
    TcpServer server(19006);
    server.Register("IntRpc", &svc);
    server.SetOptions(TcpOption{"aaaaaa", 1024 * 1024});
    std::thread start(&TcpServer::Start, &server);
    WaitForServer(19006);

    TcpClient client("IntRpc", "127.0.0.1:19006");
    client.SetOptions(TcpOption{"aaaaaa", 1024 * 1024});
    auto [sum, err] = client.Call<int>("Add", 1, 6);
    ASSERT_EQ(err, "");
    ASSERT_EQ(sum, 7);

    server.Stop();
    start.join();
}

TEST(TcpTestSuite, LoadBalancingTest) {
    IntRpc svc1, svc2;
    TcpServer server1(19007), server2(19008);
    server1.Register("IntRpc", &svc1);
    server2.Register("IntRpc", &svc2);
    std::thread start1(&TcpServer::Start, &server1);
    std::thread start2(&TcpServer::Start, &server2);
    WaitForServer(19007);
    WaitForServer(19008);

    // Multiple addresses are balanced round-robin across the servers.
    TcpClient client("IntRpc", "127.0.0.1:19007,127.0.0.1:19008");
    for (int i = 0; i < 4; i++) {
        auto [sum, err] = client.Call<int>("Add", i, 1);
        ASSERT_EQ(err, "");
        ASSERT_EQ(sum, i + 1);
    }
    ASSERT_EQ(svc1.stored + svc2.stored, 0);
    client.Notify("SetStored", 9);
    ASSERT_TRUE(svc1.stored == 9 || svc2.stored == 9);

    server1.Stop();
    server2.Stop();
    start1.join();
    start2.join();
}
