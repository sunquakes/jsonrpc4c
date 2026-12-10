#include "jsonrpc4c/sse-server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <condition_variable>
#include <sstream>
#include <stdexcept>

#include "jsonrpc4c/http.h"

namespace jsonrpc4c {
    namespace {
        constexpr std::size_t kMaxRequestHead = 64 * 1024;
        constexpr std::size_t kMaxRequestBody = 8 * 1024 * 1024;

        std::string ToLower(std::string value) {
            for (char &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c = static_cast<char>(c - 'A' + 'a');
                }
            }
            return value;
        }

        std::string Trim(const std::string &value) {
            std::size_t begin = value.find_first_not_of(" \t\r\n");
            if (begin == std::string::npos) {
                return "";
            }
            std::size_t end = value.find_last_not_of(" \t\r\n");
            return value.substr(begin, end - begin + 1);
        }

        struct RequestHead {
            std::string method;
            std::string path;
            std::string query;
            std::map<std::string, std::string> headers;
        };

        bool ParseHead(const std::string &block, RequestHead &head) {
            std::size_t lineEnd = block.find("\r\n");
            std::string requestLine = block.substr(0, lineEnd);

            std::size_t firstSpace = requestLine.find(' ');
            std::size_t secondSpace = firstSpace == std::string::npos
                                      ? std::string::npos
                                      : requestLine.find(' ', firstSpace + 1);
            if (firstSpace == std::string::npos || secondSpace == std::string::npos) {
                return false;
            }

            head.method = requestLine.substr(0, firstSpace);
            std::string target = requestLine.substr(firstSpace + 1, secondSpace - firstSpace - 1);

            std::size_t question = target.find('?');
            if (question == std::string::npos) {
                head.path = target;
            } else {
                head.path = target.substr(0, question);
                head.query = target.substr(question + 1);
            }

            std::size_t cursor = lineEnd == std::string::npos ? block.size() : lineEnd + 2;
            while (cursor < block.size()) {
                std::size_t next = block.find("\r\n", cursor);
                std::string line = block.substr(
                        cursor, next == std::string::npos ? std::string::npos : next - cursor);
                std::size_t colon = line.find(':');
                if (colon != std::string::npos) {
                    head.headers[ToLower(Trim(line.substr(0, colon)))] = Trim(line.substr(colon + 1));
                }
                if (next == std::string::npos) {
                    break;
                }
                cursor = next + 2;
            }

            return true;
        }

        std::map<std::string, std::string> ParseQuery(const std::string &query) {
            std::map<std::string, std::string> result;
            std::size_t begin = 0;
            while (begin <= query.size()) {
                std::size_t amp = query.find('&', begin);
                std::string pair = query.substr(
                        begin, amp == std::string::npos ? std::string::npos : amp - begin);
                if (!pair.empty()) {
                    std::size_t eq = pair.find('=');
                    std::string key = UrlDecode(pair.substr(0, eq));
                    result[key] = eq == std::string::npos ? "" : UrlDecode(pair.substr(eq + 1));
                }
                if (amp == std::string::npos) {
                    break;
                }
                begin = amp + 1;
            }
            return result;
        }
    }

    struct SseServer::Session {
        int fd = -1;
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<std::string> queue;
        bool closed = false;
    };

    SseServer::SseServer(int port) : port_(port) {
    }

    SseServer::~SseServer() {
        Stop();
    }

    void SseServer::SetPath(std::string ssePath, std::string messagePath) {
        ssePath_ = std::move(ssePath);
        messagePath_ = std::move(messagePath);
    }

    void SseServer::SetKeepAlive(std::chrono::seconds interval) {
        keepAlive_ = interval;
    }

    void SseServer::SetHandler(MessageHandler handler) {
        handler_ = std::move(handler);
    }

    int SseServer::Port() const {
        return port_.load();
    }

    void SseServer::Start() {
#ifdef SIGPIPE
        std::signal(SIGPIPE, SIG_IGN);
#endif

        int listenFd = socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd < 0) {
            throw std::runtime_error("sse: failed to create socket");
        }

        int reuse = 1;
        setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(static_cast<uint16_t>(port_.load()));

        if (bind(listenFd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0) {
            std::string error = std::strerror(errno);
            close(listenFd);
            throw std::runtime_error("sse: bind failed: " + error);
        }
        if (listen(listenFd, SOMAXCONN) < 0) {
            std::string error = std::strerror(errno);
            close(listenFd);
            throw std::runtime_error("sse: listen failed: " + error);
        }

        sockaddr_in bound{};
        socklen_t boundLength = sizeof(bound);
        if (getsockname(listenFd, reinterpret_cast<sockaddr *>(&bound), &boundLength) == 0) {
            port_ = ntohs(bound.sin_port);
        }

        listenFd_ = listenFd;
        running_ = true;

        int flags = fcntl(listenFd, F_GETFL, 0);
        fcntl(listenFd, F_SETFL, flags | O_NONBLOCK);

        while (running_) {
            pollfd descriptor{listenFd, POLLIN, 0};
            int ready = poll(&descriptor, 1, 200);
            if (ready <= 0) {
                continue;
            }
            if ((descriptor.revents & (POLLERR | POLLNVAL)) != 0) {
                break;
            }
            if ((descriptor.revents & POLLIN) == 0) {
                continue;
            }

            int client = accept(listenFd, nullptr, nullptr);
            if (client < 0) {
                if (errno == EINTR) {
                    continue;
                }
                continue;
            }

            int clientFlags = fcntl(client, F_GETFL, 0);
            fcntl(client, F_SETFL, clientFlags & ~O_NONBLOCK);

            timeval timeout{5, 0};
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

            {
                std::lock_guard<std::mutex> lock(clientsMutex_);
                clientFds_.push_back(client);
            }

            bool spawned = false;
            {
                std::lock_guard<std::mutex> lock(threadsMutex_);
                if (running_) {
                    threads_.emplace_back(&SseServer::HandleConnection, this, client);
                    spawned = true;
                }
            }
            if (!spawned) {
                {
                    std::lock_guard<std::mutex> lock(clientsMutex_);
                    clientFds_.erase(std::remove(clientFds_.begin(), clientFds_.end(), client), clientFds_.end());
                }
                close(client);
                break;
            }
        }

        int closedFd = listenFd_.exchange(-1);
        if (closedFd >= 0) {
            close(closedFd);
        }
    }

    void SseServer::Stop() {
        running_ = false;

        int listenFd = listenFd_.exchange(-1);
        if (listenFd >= 0) {
            shutdown(listenFd, SHUT_RDWR);
            close(listenFd);
        }

        std::vector<std::shared_ptr<Session>> sessions;
        {
            std::lock_guard<std::mutex> lock(sessionsMutex_);
            for (const auto &entry : sessions_) {
                sessions.push_back(entry.second);
            }
        }
        for (const auto &session : sessions) {
            {
                std::lock_guard<std::mutex> lock(session->mutex);
                session->closed = true;
            }
            session->cv.notify_all();
            shutdown(session->fd, SHUT_RDWR);
        }

        std::vector<int> clients;
        {
            std::lock_guard<std::mutex> lock(clientsMutex_);
            clients.swap(clientFds_);
        }
        for (int fd : clients) {
            shutdown(fd, SHUT_RDWR);
        }

        std::vector<std::thread> threads;
        {
            std::lock_guard<std::mutex> lock(threadsMutex_);
            threads.swap(threads_);
        }
        for (auto &thread : threads) {
            if (thread.joinable()) {
                thread.join();
            }
        }
    }

    void SseServer::Send(const std::string &event, const std::string &data, const std::string &id) {
        std::string formatted = FormatEvent(event, data, id);

        std::lock_guard<std::mutex> lock(sessionsMutex_);
        for (const auto &entry : sessions_) {
            const auto &session = entry.second;
            {
                std::lock_guard<std::mutex> sessionLock(session->mutex);
                if (session->closed) {
                    continue;
                }
                session->queue.push_back(formatted);
            }
            session->cv.notify_one();
        }
    }

    void SseServer::SendTo(const std::string &sessionId,
                           const std::string &event,
                           const std::string &data,
                           const std::string &id) {
        std::shared_ptr<Session> session;
        {
            std::lock_guard<std::mutex> lock(sessionsMutex_);
            auto it = sessions_.find(sessionId);
            if (it == sessions_.end()) {
                return;
            }
            session = it->second;
        }

        {
            std::lock_guard<std::mutex> lock(session->mutex);
            if (session->closed) {
                return;
            }
            session->queue.push_back(FormatEvent(event, data, id));
        }
        session->cv.notify_one();
    }

    void SseServer::Publish(const std::string &json) {
        Send("message", json);
    }

    std::vector<std::string> SseServer::Sessions() const {
        std::lock_guard<std::mutex> lock(sessionsMutex_);
        std::vector<std::string> result;
        result.reserve(sessions_.size());
        for (const auto &entry : sessions_) {
            result.push_back(entry.first);
        }
        return result;
    }

    void SseServer::HandleConnection(int fd) {
        std::string buffer;
        RequestHead head;

        bool keepOpen = false;
        std::shared_ptr<Session> session;

        std::size_t headEnd;
        while ((headEnd = buffer.find("\r\n\r\n")) == std::string::npos) {
            char chunk[4096];
            ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
            if (n <= 0) {
                break;
            }
            buffer.append(chunk, static_cast<std::size_t>(n));
            if (buffer.size() > kMaxRequestHead) {
                break;
            }
        }

        if (buffer.find("\r\n\r\n") != std::string::npos && running_) {
            headEnd = buffer.find("\r\n\r\n");
            std::string block = buffer.substr(0, headEnd);
            buffer.erase(0, headEnd + 4);

            if (ParseHead(block, head) && head.method == "GET" && head.path == ssePath_) {
                std::string sessionId = CreateSessionId();
                session = std::make_shared<Session>();
                session->fd = fd;
                {
                    std::lock_guard<std::mutex> lock(sessionsMutex_);
                    sessions_[sessionId] = session;
                }

                std::string response =
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Type: text/event-stream\r\n"
                        "Cache-Control: no-cache\r\n"
                        "Connection: keep-alive\r\n"
                        "Access-Control-Allow-Origin: *\r\n"
                        "\r\n";
                response += FormatEvent("endpoint", messagePath_ + "?sessionId=" + sessionId, "");

                if (WriteAll(fd, response)) {
                    keepOpen = true;
                }
            } else if (ParseHead(block, head) && head.method == "POST" && head.path == messagePath_) {
                std::size_t length = 0;
                auto lengthIt = head.headers.find("content-length");
                if (lengthIt != head.headers.end()) {
                    length = static_cast<std::size_t>(std::strtoul(lengthIt->second.c_str(), nullptr, 10));
                }
                if (length > kMaxRequestBody) {
                    length = kMaxRequestBody;
                }

                while (buffer.size() < length) {
                    char chunk[4096];
                    ssize_t n = recv(fd, chunk, sizeof(chunk), 0);
                    if (n <= 0) {
                        break;
                    }
                    buffer.append(chunk, static_cast<std::size_t>(n));
                }
                std::string body = buffer.substr(0, std::min(buffer.size(), length));

                auto query = ParseQuery(head.query);
                std::string sessionId;
                auto sessionIt = query.find("sessionId");
                if (sessionIt != query.end()) {
                    sessionId = sessionIt->second;
                } else if (auto headerIt = head.headers.find("mcp-session-id");
                           headerIt != head.headers.end()) {
                    sessionId = headerIt->second;
                }

                HandleMessage(fd, sessionId, body);
            } else {
                WriteAll(fd, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            }
        }

        if (session != nullptr) {
            if (keepOpen) {
                HandleSse(session);
            }
            std::lock_guard<std::mutex> lock(sessionsMutex_);
            for (auto it = sessions_.begin(); it != sessions_.end();) {
                if (it->second == session) {
                    it = sessions_.erase(it);
                } else {
                    ++it;
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(clientsMutex_);
            clientFds_.erase(std::remove(clientFds_.begin(), clientFds_.end(), fd), clientFds_.end());
        }
        close(fd);
    }

    void SseServer::HandleSse(const std::shared_ptr<Session> &session) {
        while (running_) {
            std::string payload;
            {
                std::unique_lock<std::mutex> lock(session->mutex);
                session->cv.wait_for(lock, keepAlive_, [this, &session] {
                    return !running_.load() || session->closed || !session->queue.empty();
                });
                if (!running_ || session->closed) {
                    break;
                }
                while (!session->queue.empty()) {
                    payload += session->queue.front();
                    session->queue.pop_front();
                }
            }

            if (payload.empty()) {
                payload = ": ping\n\n";
            }
            if (!WriteAll(session->fd, payload)) {
                break;
            }

            char discarded;
            ssize_t n = recv(session->fd, &discarded, 1, MSG_DONTWAIT);
            if (n == 0) {
                break;
            }
        }

        {
            std::lock_guard<std::mutex> lock(session->mutex);
            session->closed = true;
        }
    }

    void SseServer::HandleMessage(int fd, const std::string &sessionId, const std::string &body) {
        std::string response;
        if (handler_) {
            try {
                response = handler_(sessionId, body);
            } catch (const std::exception &e) {
                std::string message = e.what();
                std::string payload =
                        "HTTP/1.1 500 Internal Server Error\r\nContent-Type: text/plain\r\nConnection: close\r\n"
                        "Content-Length: " + std::to_string(message.size()) + "\r\n\r\n" + message;
                WriteAll(fd, payload);
                return;
            } catch (...) {
                WriteAll(fd, "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                return;
            }
        }

        if (response.empty()) {
            WriteAll(fd, "HTTP/1.1 202 Accepted\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        } else {
            std::string payload =
                    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\n"
                    "Access-Control-Allow-Origin: *\r\n"
                    "Content-Length: " + std::to_string(response.size()) + "\r\n\r\n" + response;
            WriteAll(fd, payload);
        }
    }

    std::string SseServer::CreateSessionId() {
        std::ostringstream stream;
        stream << std::hex
               << std::chrono::steady_clock::now().time_since_epoch().count()
               << "-" << ++sessionSequence_;
        return stream.str();
    }

    bool SseServer::WriteAll(int fd, const std::string &data) {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif

        std::size_t sent = 0;
        while (sent < data.size()) {
            ssize_t n = send(fd, data.data() + sent, data.size() - sent, flags);
            if (n > 0) {
                sent += static_cast<std::size_t>(n);
                continue;
            }
            if (n < 0 && errno == EINTR) {
                continue;
            }
            return false;
        }
        return true;
    }

    std::string SseServer::FormatEvent(const std::string &event,
                                       const std::string &data,
                                       const std::string &id) {
        std::string out;
        if (!id.empty()) {
            out += "id: " + id + "\n";
        }
        if (!event.empty()) {
            out += "event: " + event + "\n";
        }

        std::size_t begin = 0;
        while (true) {
            std::size_t newline = data.find('\n', begin);
            out += "data: ";
            out += data.substr(begin, newline == std::string::npos ? std::string::npos : newline - begin);
            out += "\n";
            if (newline == std::string::npos) {
                break;
            }
            begin = newline + 1;
        }
        out += "\n";
        return out;
    }
}
