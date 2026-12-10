#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "jsonrpc4c/http.h"
#include "jsonrpc4c/sse-server.h"

namespace {
    bool WaitFor(const std::function<bool()> &predicate, int timeoutMs = 3000) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline) {
            if (predicate()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return predicate();
    }

    int ConnectTo(int port, int timeoutMs = 3000) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline) {
            int fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd >= 0) {
                sockaddr_in address{};
                address.sin_family = AF_INET;
                address.sin_port = htons(static_cast<uint16_t>(port));
                inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
                if (connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) {
                    return fd;
                }
                close(fd);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return -1;
    }

    std::string RecvUntil(int fd, const std::string &marker, int timeoutMs = 3000) {
        timeval timeout{0, 100000};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        std::string data;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (data.find(marker) == std::string::npos) {
            if (std::chrono::steady_clock::now() > deadline) {
                break;
            }
            char chunk[4096];
            ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
            if (n > 0) {
                data.append(chunk, static_cast<std::size_t>(n));
            } else if (n == 0) {
                break;
            }
        }
        return data;
    }
}

TEST(SseServer, EndpointEventAndPublish) {
    jsonrpc4c::SseServer server(0);
    server.SetKeepAlive(std::chrono::seconds(30));

    std::mutex mutex;
    std::string receivedBody;
    std::string receivedSession;
    std::atomic<int> handled{0};
    server.SetHandler([&](const std::string &sessionId, const std::string &body) {
        std::lock_guard<std::mutex> lock(mutex);
        receivedSession = sessionId;
        receivedBody = body;
        handled++;
        return std::string();
    });

    std::thread runner([&server] { server.Start(); });

    ASSERT_TRUE(WaitFor([&server] { return server.Port() != 0; }));
    int port = server.Port();

    int fd = ConnectTo(port);
    ASSERT_GE(fd, 0);

    std::string request = "GET /sse HTTP/1.1\r\nHost: 127.0.0.1\r\nAccept: text/event-stream\r\n\r\n";
    ASSERT_GT(send(fd, request.data(), request.size(), MSG_NOSIGNAL), 0);

    std::string handshake = RecvUntil(fd, "\n\n");
    EXPECT_NE(handshake.find("HTTP/1.1 200 OK"), std::string::npos);
    EXPECT_NE(handshake.find("text/event-stream"), std::string::npos);
    EXPECT_NE(handshake.find("event: endpoint"), std::string::npos);

    std::size_t dataPos = handshake.find("data: /message?sessionId=");
    ASSERT_NE(dataPos, std::string::npos);
    std::size_t idBegin = handshake.find("sessionId=", dataPos) + 10;
    std::size_t idEnd = handshake.find_first_of("\r\n", idBegin);
    std::string sessionId = handshake.substr(idBegin, idEnd - idBegin);
    ASSERT_FALSE(sessionId.empty());

    EXPECT_TRUE(WaitFor([&server, &sessionId] {
        auto sessions = server.Sessions();
        return std::find(sessions.begin(), sessions.end(), sessionId) != sessions.end();
    }));

    server.Publish("{\"jsonrpc\":\"2.0\",\"method\":\"ping\"}");
    std::string pushed = RecvUntil(fd, "\n\n");
    EXPECT_NE(pushed.find("event: message"), std::string::npos);
    EXPECT_NE(pushed.find("{\"jsonrpc\":\"2.0\",\"method\":\"ping\"}"), std::string::npos);

    jsonrpc4c::HttpResponse response = jsonrpc4c::HttpClient::Post(
            "http://127.0.0.1:" + std::to_string(port) + "/message?sessionId=" + sessionId,
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"add\"}");
    EXPECT_EQ(response.status, 202);
    EXPECT_TRUE(WaitFor([&handled] { return handled.load() == 1; }));

    {
        std::lock_guard<std::mutex> lock(mutex);
        EXPECT_EQ(receivedSession, sessionId);
        EXPECT_EQ(receivedBody, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"add\"}");
    }

    server.Stop();
    runner.join();
    close(fd);
}

TEST(SseServer, HandlerCanReplySynchronously) {
    jsonrpc4c::SseServer server(0);
    server.SetHandler([](const std::string &, const std::string &) {
        return std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":3}");
    });

    std::thread runner([&server] { server.Start(); });
    ASSERT_TRUE(WaitFor([&server] { return server.Port() != 0; }));

    jsonrpc4c::HttpResponse response = jsonrpc4c::HttpClient::Post(
            "http://127.0.0.1:" + std::to_string(server.Port()) + "/message",
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"add\",\"params\":[1,2]}");

    EXPECT_EQ(response.status, 200);
    EXPECT_EQ(response.body, "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":3}");

    server.Stop();
    runner.join();
}
