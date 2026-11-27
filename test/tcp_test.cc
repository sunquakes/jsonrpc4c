#include <gtest/gtest.h>
#include <jsonrpc4c/tcp-server.h>
#include <jsonrpc4c/tcp-client.h>
#include <chrono>
#include <thread>

namespace {
    struct IntRpc {
        int Add(int a, int b) {
            return a + b;
        }

        std::string Greet(const std::string &who) {
            return "Hello, " + who + "!";
        }
    };

    JSONRPC4C_REGISTER(IntRpc, (Add, Greet))

    // Joins the accept thread on any exit path, so a failed assertion cannot
    // destroy a joinable std::thread (which would call std::terminate).
    struct ServerGuard {
        jsonrpc4c::TcpServer *server;

        std::thread thread;

        ~ServerGuard() {
            delete server;
            if (thread.joinable()) {
                thread.join();
            }
        }
    };
}

TEST(TcpTestSuite, CommunicationTest) {
    ServerGuard guard{new jsonrpc4c::TcpServer(19003), {}};
    guard.server->Register(std::make_shared<IntRpc>(), "IntRpc");
    guard.thread = std::thread([](jsonrpc4c::TcpServer *s) {
        s->Start();
    }, guard.server);
    std::this_thread::sleep_for(std::chrono::seconds(1));

    jsonrpc4c::TcpClient client("127.0.0.1", 19003);
    ASSERT_EQ(client.Call<int>("IntRpc/Add", 1, 6), 7);
    ASSERT_EQ(client.Call<std::string>("IntRpc/Greet", "server"), "Hello, server!");
    ASSERT_THROW(client.Call<int>("IntRpc/Missing", 1), std::runtime_error);
}
