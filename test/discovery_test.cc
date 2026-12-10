#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <boost/json.hpp>

#include "jsonrpc4c/base64.h"
#include "jsonrpc4c/discovery/consul.h"
#include "jsonrpc4c/discovery/etcd.h"
#include "jsonrpc4c/discovery/nacos.h"
#include "jsonrpc4c/http.h"

namespace {
    /**
     * A throwaway HTTP server used to emulate Consul/Nacos/etcd responses
     * without any external dependency.
     */
    class FakeHttpServer {
    public:
        using Responder = std::function<std::string(const std::string &method,
                                                    const std::string &target,
                                                    const std::string &body)>;

        struct RecordedRequest {
            std::string method;
            std::string target;
            std::string body;
        };

        explicit FakeHttpServer(Responder responder) : responder_(std::move(responder)) {
            fd_ = socket(AF_INET, SOCK_STREAM, 0);
            if (fd_ < 0) {
                throw std::runtime_error("fake server: socket failed");
            }
            int reuse = 1;
            setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = 0;
            if (bind(fd_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0) {
                close(fd_);
                throw std::runtime_error("fake server: bind failed");
            }
            if (listen(fd_, 8) < 0) {
                close(fd_);
                throw std::runtime_error("fake server: listen failed");
            }

            sockaddr_in bound{};
            socklen_t length = sizeof(bound);
            getsockname(fd_, reinterpret_cast<sockaddr *>(&bound), &length);
            port_ = ntohs(bound.sin_port);

            int flags = fcntl(fd_, F_GETFL, 0);
            fcntl(fd_, F_SETFL, flags | O_NONBLOCK);

            thread_ = std::thread([this] { Run(); });
        }

        ~FakeHttpServer() {
            Stop();
        }

        void Stop() {
            if (stopped_.exchange(true)) {
                return;
            }
            if (thread_.joinable()) {
                thread_.join();
            }
            if (fd_ >= 0) {
                close(fd_);
                fd_ = -1;
            }
        }

        std::string Url() const {
            return "http://127.0.0.1:" + std::to_string(port_);
        }

        std::vector<RecordedRequest> Requests() const {
            std::lock_guard<std::mutex> lock(mutex_);
            return requests_;
        }

    private:
        void Run() {
            while (!stopped_) {
                pollfd descriptor{fd_, POLLIN, 0};
                if (poll(&descriptor, 1, 100) <= 0) {
                    continue;
                }
                if ((descriptor.revents & POLLIN) == 0) {
                    continue;
                }

                int client = accept(fd_, nullptr, nullptr);
                if (client < 0) {
                    continue;
                }

                timeval timeout{3, 0};
                setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
                Handle(client);
                close(client);
            }
        }

        void Handle(int client) {
            std::string buffer;
            while (buffer.find("\r\n\r\n") == std::string::npos) {
                char chunk[4096];
                ssize_t n = recv(client, chunk, sizeof(chunk), 0);
                if (n <= 0) {
                    return;
                }
                buffer.append(chunk, static_cast<std::size_t>(n));
            }

            std::size_t headEnd = buffer.find("\r\n\r\n");
            std::string head = buffer.substr(0, headEnd);
            buffer.erase(0, headEnd + 4);

            std::size_t lineEnd = head.find("\r\n");
            std::string requestLine = head.substr(0, lineEnd);
            std::size_t firstSpace = requestLine.find(' ');
            std::size_t secondSpace = requestLine.find(' ', firstSpace + 1);

            RecordedRequest request;
            if (firstSpace != std::string::npos && secondSpace != std::string::npos) {
                request.method = requestLine.substr(0, firstSpace);
                request.target = requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);
            }

            std::size_t length = 0;
            std::size_t cursor = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
            while (cursor < head.size()) {
                std::size_t next = head.find("\r\n", cursor);
                std::string line = head.substr(
                        cursor, next == std::string::npos ? std::string::npos : next - cursor);
                std::string lower = line;
                for (char &c : lower) {
                    if (c >= 'A' && c <= 'Z') {
                        c = static_cast<char>(c - 'A' + 'a');
                    }
                }
                if (lower.rfind("content-length:", 0) == 0) {
                    length = static_cast<std::size_t>(std::strtoul(line.c_str() + 15, nullptr, 10));
                }
                if (next == std::string::npos) {
                    break;
                }
                cursor = next + 2;
            }

            while (buffer.size() < length) {
                char chunk[4096];
                ssize_t n = recv(client, chunk, sizeof(chunk), 0);
                if (n <= 0) {
                    break;
                }
                buffer.append(chunk, static_cast<std::size_t>(n));
            }
            request.body = buffer.substr(0, length);

            {
                std::lock_guard<std::mutex> lock(mutex_);
                requests_.push_back(request);
            }

            std::string response = responder_(request.method, request.target, request.body);
            std::size_t sent = 0;
            while (sent < response.size()) {
                ssize_t n = send(client, response.data() + sent, response.size() - sent, MSG_NOSIGNAL);
                if (n <= 0) {
                    break;
                }
                sent += static_cast<std::size_t>(n);
            }
        }

        Responder responder_;
        int fd_ = -1;
        int port_ = 0;
        std::atomic<bool> stopped_{false};
        std::thread thread_;
        mutable std::mutex mutex_;
        std::vector<RecordedRequest> requests_;
    };

    std::string JsonResponse(const std::string &body) {
        return "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
               std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
    }

    std::map<std::string, std::string> QueryOf(const std::string &target) {
        return jsonrpc4c::HttpUrl::Parse("http://localhost" + target).query;
    }
}

TEST(DiscoveryHttp, UrlParseAndBase64) {
    using jsonrpc4c::HttpUrl;

    HttpUrl url = HttpUrl::Parse("http://example.com:8500/v1/x?a=1&b=hello%20world");
    EXPECT_EQ(url.scheme, "http");
    EXPECT_EQ(url.host, "example.com");
    EXPECT_EQ(url.port, 8500);
    EXPECT_EQ(url.path, "/v1/x");
    EXPECT_EQ(url.query.at("b"), "hello world");
    EXPECT_EQ(url.RequestTarget(), "/v1/x?a=1&b=hello%20world");

    EXPECT_EQ(jsonrpc4c::Base64Encode("hello"), "aGVsbG8=");
    EXPECT_EQ(jsonrpc4c::Base64Decode("aGVsbG8="), "hello");
}

TEST(ConsulDiscovery, GetHealthyInstances) {
    FakeHttpServer server([](const std::string &, const std::string &, const std::string &) {
        return JsonResponse(
                "[{\"Service\":{\"Address\":\"127.0.0.1\",\"Port\":9001}},"
                "{\"Service\":{\"Address\":\"10.0.0.2\",\"Port\":9002}}]");
    });

    jsonrpc4c::ConsulDiscovery discovery(server.Url());
    EXPECT_EQ(discovery.Get("IntRpc"), "127.0.0.1:9001,10.0.0.2:9002");

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 1U);
    EXPECT_EQ(requests[0].method, "GET");
    jsonrpc4c::HttpUrl url = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(url.path, "/v1/agent/health/service/name/IntRpc");
}

TEST(ConsulDiscovery, RegisterServiceAndCheck) {
    FakeHttpServer server([](const std::string &, const std::string &, const std::string &) {
        return JsonResponse("{}");
    });

    jsonrpc4c::ConsulDiscovery discovery(server.Url() + "?token=secret&check=true&instanceId=node1");
    discovery.Register("IntRpc", "tcp", "127.0.0.1", 3614);

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 2U);

    EXPECT_EQ(requests[0].method, "PUT");
    jsonrpc4c::HttpUrl registerUrl = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(registerUrl.path, "/v1/agent/service/register");
    EXPECT_EQ(registerUrl.query.at("token"), "secret");

    boost::json::value service = boost::json::parse(requests[0].body);
    EXPECT_EQ(std::string(service.at("ID").as_string()), "IntRpc-node1:3614");
    EXPECT_EQ(std::string(service.at("Name").as_string()), "IntRpc");
    EXPECT_EQ(service.at("Port").as_int64(), 3614);
    EXPECT_EQ(std::string(service.at("Address").as_string()), "127.0.0.1");

    jsonrpc4c::HttpUrl checkUrl = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[1].target);
    EXPECT_EQ(checkUrl.path, "/v1/agent/check/register");

    boost::json::value check = boost::json::parse(requests[1].body);
    EXPECT_EQ(std::string(check.at("TCP").as_string()), "127.0.0.1:3614");
    EXPECT_EQ(std::string(check.at("Status").as_string()), "passing");
    EXPECT_EQ(std::string(check.at("Interval").as_string()), "30s");
}

TEST(NacosDiscovery, GetHealthyInstances) {
    FakeHttpServer server([](const std::string &, const std::string &, const std::string &) {
        return JsonResponse(
                "{\"hosts\":[{\"ip\":\"127.0.0.1\",\"port\":8848,\"healthy\":true},"
                "{\"ip\":\"10.0.0.2\",\"port\":8848,\"healthy\":false}]}");
    });

    jsonrpc4c::NacosDiscovery discovery(server.Url() + "?token=abc");
    EXPECT_EQ(discovery.Get("IntRpc"), "127.0.0.1:8848");

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 1U);
    jsonrpc4c::HttpUrl url = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(url.path, "/nacos/v1/ns/instance/list");
    EXPECT_EQ(url.query.at("serviceName"), "IntRpc");
    EXPECT_EQ(url.query.at("token"), "abc");
}

TEST(NacosDiscovery, RegisterWithoutHeartbeat) {
    FakeHttpServer server([](const std::string &, const std::string &, const std::string &) {
        return JsonResponse("{}");
    });

    jsonrpc4c::NacosDiscovery discovery(server.Url() + "?ephemeral=false");
    discovery.Register("IntRpc", "tcp", "127.0.0.1", 8848);
    discovery.Close();

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 1U);
    EXPECT_EQ(requests[0].method, "POST");
    jsonrpc4c::HttpUrl url = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(url.path, "/nacos/v1/ns/instance");
    EXPECT_EQ(url.query.at("serviceName"), "IntRpc");
    EXPECT_EQ(url.query.at("ip"), "127.0.0.1");
    EXPECT_EQ(url.query.at("port"), "8848");
    EXPECT_EQ(url.query.at("ephemeral"), "false");
}

TEST(EtcdDiscovery, GetInstancesUnderPrefix) {
    FakeHttpServer server([](const std::string &, const std::string &, const std::string &) {
        std::string value = "{\"UniqueId\":\"1\",\"Name\":\"IntRpc\",\"Addr\":\"127.0.0.1:2379\"}";
        return JsonResponse("{\"kvs\":[{\"value\":\"" + jsonrpc4c::Base64Encode(value) + "\"}]}");
    });

    jsonrpc4c::EtcdDiscovery discovery(server.Url());
    EXPECT_EQ(discovery.Get("IntRpc"), "127.0.0.1:2379");

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 1U);
    EXPECT_EQ(requests[0].method, "POST");
    jsonrpc4c::HttpUrl url = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(url.path, "/v3/kv/range");

    boost::json::value range = boost::json::parse(requests[0].body);
    EXPECT_EQ(jsonrpc4c::Base64Decode(std::string(range.at("key").as_string())), "IntRpc/");
    EXPECT_EQ(jsonrpc4c::Base64Decode(std::string(range.at("range_end").as_string())), "IntRpc0");
}

TEST(EtcdDiscovery, RegisterLeasesAKey) {
    FakeHttpServer server([](const std::string &, const std::string &target, const std::string &) {
        if (target.rfind("/v3/lease/grant", 0) == 0) {
            return JsonResponse("{\"ID\":\"123\",\"TTL\":\"10\"}");
        }
        return JsonResponse("{}");
    });

    jsonrpc4c::EtcdDiscovery discovery(server.Url());
    discovery.Register("IntRpc", "tcp", "127.0.0.1", 2379);
    discovery.Close();

    auto requests = server.Requests();
    ASSERT_EQ(requests.size(), 2U);

    jsonrpc4c::HttpUrl grantUrl = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[0].target);
    EXPECT_EQ(grantUrl.path, "/v3/lease/grant");

    jsonrpc4c::HttpUrl putUrl = jsonrpc4c::HttpUrl::Parse("http://localhost" + requests[1].target);
    EXPECT_EQ(putUrl.path, "/v3/kv/put");

    boost::json::value put = boost::json::parse(requests[1].body);
    EXPECT_EQ(std::string(put.at("lease").as_string()), "123");
    EXPECT_EQ(jsonrpc4c::Base64Decode(std::string(put.at("key").as_string())), "IntRpc/127.0.0.1:2379");

    std::string value = jsonrpc4c::Base64Decode(std::string(put.at("value").as_string()));
    boost::json::value service = boost::json::parse(value);
    EXPECT_EQ(std::string(service.at("Addr").as_string()), "127.0.0.1:2379");
}
