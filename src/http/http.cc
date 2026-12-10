#include "jsonrpc4c/http.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace jsonrpc4c {
    namespace {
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

        int HexValue(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }

        int ConnectSocket(const std::string &host, int port, int timeoutMs) {
            addrinfo hints{};
            hints.ai_family = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;

            addrinfo *result = nullptr;
            std::string service = std::to_string(port);
            if (getaddrinfo(host.c_str(), service.c_str(), &hints, &result) != 0) {
                return -1;
            }

            int fd = -1;
            for (addrinfo *it = result; it != nullptr; it = it->ai_next) {
                fd = socket(it->ai_family, it->ai_socktype, it->ai_protocol);
                if (fd < 0) {
                    continue;
                }

                int flags = fcntl(fd, F_GETFL, 0);
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);

                int rc = connect(fd, it->ai_addr, it->ai_addrlen);
                if (rc == 0) {
                    fcntl(fd, F_SETFL, flags);
                    break;
                }

                if (errno == EINPROGRESS) {
                    pollfd pfd{fd, POLLOUT, 0};
                    if (poll(&pfd, 1, timeoutMs) > 0) {
                        int error = 0;
                        socklen_t len = sizeof(error);
                        getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len);
                        if (error == 0) {
                            fcntl(fd, F_SETFL, flags);
                            break;
                        }
                    }
                }

                close(fd);
                fd = -1;
            }

            freeaddrinfo(result);

            if (fd >= 0) {
                timeval tv{};
                tv.tv_sec = timeoutMs / 1000;
                tv.tv_usec = (timeoutMs % 1000) * 1000;
                setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
                setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
            }

            return fd;
        }

        bool SendAll(int fd, const std::string &data) {
            std::size_t sent = 0;
            while (sent < data.size()) {
                ssize_t n = send(fd, data.data() + sent, data.size() - sent, 0);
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

        /**
         * Buffered reader that tolerates both Content-Length and chunked bodies.
         */
        class SocketReader {
        public:
            explicit SocketReader(int fd) : fd_(fd) {}

            bool ReadUntil(const std::string &delimiter, std::string &out) {
                std::size_t pos;
                while ((pos = buffer_.find(delimiter)) == std::string::npos) {
                    if (!Fill()) {
                        return false;
                    }
                }
                out = buffer_.substr(0, pos);
                buffer_.erase(0, pos + delimiter.size());
                return true;
            }

            bool ReadExact(std::size_t size, std::string &out) {
                while (buffer_.size() < size) {
                    if (!Fill()) {
                        return false;
                    }
                }
                out = buffer_.substr(0, size);
                buffer_.erase(0, size);
                return true;
            }

            void ReadToEnd(std::string &out) {
                while (Fill()) {}
                out = buffer_;
                buffer_.clear();
            }

        private:
            bool Fill() {
                char chunk[8192];
                while (true) {
                    ssize_t n = recv(fd_, chunk, sizeof(chunk), 0);
                    if (n > 0) {
                        buffer_.append(chunk, static_cast<std::size_t>(n));
                        return true;
                    }
                    if (n < 0 && errno == EINTR) {
                        continue;
                    }
                    return false;
                }
            }

            int fd_;
            std::string buffer_;
        };

        std::string ReadChunkedBody(SocketReader &reader) {
            std::string body;
            while (true) {
                std::string line;
                if (!reader.ReadUntil("\r\n", line)) {
                    break;
                }
                std::size_t semi = line.find(';');
                if (semi != std::string::npos) {
                    line = line.substr(0, semi);
                }
                unsigned long size = std::strtoul(line.c_str(), nullptr, 16);
                if (size == 0) {
                    std::string trailer;
                    while (reader.ReadUntil("\r\n", trailer) && !trailer.empty()) {
                    }
                    break;
                }
                std::string chunk;
                if (!reader.ReadExact(size, chunk)) {
                    break;
                }
                body += chunk;
                std::string crlf;
                reader.ReadExact(2, crlf);
            }
            return body;
        }
    }

    std::string UrlEncode(const std::string &input) {
        static const char hex[] = "0123456789ABCDEF";
        std::string out;
        out.reserve(input.size());
        for (unsigned char c : input) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
                out.push_back(static_cast<char>(c));
            } else {
                out.push_back('%');
                out.push_back(hex[(c >> 4) & 0x0F]);
                out.push_back(hex[c & 0x0F]);
            }
        }
        return out;
    }

    std::string UrlDecode(const std::string &input) {
        std::string out;
        out.reserve(input.size());
        for (std::size_t i = 0; i < input.size(); ++i) {
            char c = input[i];
            if (c == '+') {
                out.push_back(' ');
            } else if (c == '%' && i + 2 < input.size()) {
                int hi = HexValue(input[i + 1]);
                int lo = HexValue(input[i + 2]);
                if (hi >= 0 && lo >= 0) {
                    out.push_back(static_cast<char>((hi << 4) | lo));
                    i += 2;
                } else {
                    out.push_back(c);
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    HttpUrl HttpUrl::Parse(const std::string &raw) {
        HttpUrl url;
        std::size_t schemeEnd = raw.find("://");
        if (schemeEnd == std::string::npos) {
            throw std::invalid_argument("invalid url: " + raw);
        }

        url.scheme = ToLower(raw.substr(0, schemeEnd));
        url.port = url.scheme == "https" ? 443 : 80;

        std::size_t pos = schemeEnd + 3;
        std::size_t authorityEnd = raw.find_first_of("/?#", pos);
        std::string authority = raw.substr(
                pos, authorityEnd == std::string::npos ? std::string::npos : authorityEnd - pos);

        std::size_t at = authority.rfind('@');
        if (at != std::string::npos) {
            authority = authority.substr(at + 1);
        }

        if (!authority.empty() && authority.front() == '[') {
            std::size_t close = authority.find(']');
            if (close == std::string::npos) {
                throw std::invalid_argument("invalid url: " + raw);
            }
            url.host = authority.substr(1, close - 1);
            if (close + 1 < authority.size() && authority[close + 1] == ':') {
                url.port = std::atoi(authority.c_str() + close + 2);
            }
        } else {
            std::size_t colon = authority.rfind(':');
            if (colon != std::string::npos && colon + 1 < authority.size() &&
                authority.find_first_not_of("0123456789", colon + 1) == std::string::npos) {
                url.host = authority.substr(0, colon);
                url.port = std::atoi(authority.c_str() + colon + 1);
            } else {
                url.host = authority;
            }
        }

        if (url.host.empty()) {
            throw std::invalid_argument("invalid url: " + raw);
        }

        if (authorityEnd == std::string::npos) {
            return url;
        }

        std::size_t pathEnd = raw.find_first_of("?#", authorityEnd);
        url.path = raw.substr(authorityEnd,
                              pathEnd == std::string::npos ? std::string::npos : pathEnd - authorityEnd);
        if (url.path.empty()) {
            url.path = "/";
        }

        std::size_t queryStart = raw.find('?', authorityEnd);
        if (queryStart != std::string::npos) {
            std::size_t queryEnd = raw.find('#', queryStart);
            std::string query = raw.substr(
                    queryStart + 1,
                    queryEnd == std::string::npos ? std::string::npos : queryEnd - queryStart - 1);
            std::size_t begin = 0;
            while (begin <= query.size()) {
                std::size_t amp = query.find('&', begin);
                std::string pair = query.substr(
                        begin, amp == std::string::npos ? std::string::npos : amp - begin);
                if (!pair.empty()) {
                    std::size_t eq = pair.find('=');
                    std::string key = UrlDecode(pair.substr(0, eq));
                    std::string value = eq == std::string::npos
                                        ? ""
                                        : UrlDecode(pair.substr(eq + 1));
                    url.query[key] = value;
                }
                if (amp == std::string::npos) {
                    break;
                }
                begin = amp + 1;
            }
        }

        return url;
    }

    std::string HttpUrl::QueryString() const {
        std::string out;
        for (const auto &entry : query) {
            if (!out.empty()) {
                out.push_back('&');
            }
            out += UrlEncode(entry.first);
            out.push_back('=');
            out += UrlEncode(entry.second);
        }
        return out;
    }

    std::string HttpUrl::RequestTarget() const {
        std::string target = path.empty() ? "/" : path;
        std::string queryString = QueryString();
        if (!queryString.empty()) {
            target += "?";
            target += queryString;
        }
        return target;
    }

    HttpResponse HttpClient::Send(const HttpUrl &url,
                                  const std::string &method,
                                  const std::string &body,
                                  const std::map<std::string, std::string> &headers,
                                  int timeoutMs) {
        if (url.scheme != "http") {
            throw std::runtime_error("only http:// is supported, got: " + url.scheme);
        }

        int fd = ConnectSocket(url.host, url.port, timeoutMs);
        if (fd < 0) {
            throw std::runtime_error("failed to connect to " + url.host + ":" + std::to_string(url.port));
        }

        struct SocketGuard {
            int fd;

            ~SocketGuard() { close(fd); }
        } guard{fd};

        std::string request;
        request += method + " " + url.RequestTarget() + " HTTP/1.1\r\n";
        request += "Host: " + url.host;
        if (url.port != 80) {
            request += ":" + std::to_string(url.port);
        }
        request += "\r\n";

        bool hasContentType = false;
        for (const auto &header : headers) {
            if (ToLower(header.first) == "content-type") {
                hasContentType = true;
            }
            request += header.first + ": " + header.second + "\r\n";
        }
        if (!hasContentType && (!body.empty() || method == "POST" || method == "PUT")) {
            request += "Content-Type: application/json\r\n";
        }
        request += "Content-Length: " + std::to_string(body.size()) + "\r\n";
        request += "Connection: close\r\n\r\n";
        request += body;

        if (!SendAll(fd, request)) {
            throw std::runtime_error("failed to send HTTP request");
        }

        SocketReader reader(fd);
        std::string rawHeaders;
        if (!reader.ReadUntil("\r\n\r\n", rawHeaders)) {
            throw std::runtime_error("failed to read HTTP response");
        }

        HttpResponse response;
        std::size_t lineEnd = rawHeaders.find("\r\n");
        std::string statusLine = rawHeaders.substr(0, lineEnd);
        if (statusLine.rfind("HTTP/", 0) != 0) {
            throw std::runtime_error("invalid HTTP status line: " + statusLine);
        }
        std::size_t space = statusLine.find(' ');
        if (space != std::string::npos) {
            response.status = std::atoi(statusLine.c_str() + space + 1);
        }

        std::size_t cursor = lineEnd == std::string::npos ? rawHeaders.size() : lineEnd + 2;
        while (cursor < rawHeaders.size()) {
            std::size_t next = rawHeaders.find("\r\n", cursor);
            std::string line = rawHeaders.substr(
                    cursor, next == std::string::npos ? std::string::npos : next - cursor);
            std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                response.headers[ToLower(Trim(line.substr(0, colon)))] = Trim(line.substr(colon + 1));
            }
            if (next == std::string::npos) {
                break;
            }
            cursor = next + 2;
        }

        auto transferEncoding = response.headers.find("transfer-encoding");
        if (transferEncoding != response.headers.end() &&
            ToLower(transferEncoding->second).find("chunked") != std::string::npos) {
            response.body = ReadChunkedBody(reader);
        } else {
            auto contentLength = response.headers.find("content-length");
            if (contentLength != response.headers.end()) {
                std::size_t length = static_cast<std::size_t>(std::strtoul(
                        contentLength->second.c_str(), nullptr, 10));
                reader.ReadExact(length, response.body);
            } else {
                reader.ReadToEnd(response.body);
            }
        }

        return response;
    }

    HttpResponse HttpClient::Get(const std::string &url, int timeoutMs) {
        return Send(HttpUrl::Parse(url), "GET", "", {}, timeoutMs);
    }

    HttpResponse HttpClient::Post(const std::string &url,
                                  const std::string &body,
                                  const std::map<std::string, std::string> &headers,
                                  int timeoutMs) {
        return Send(HttpUrl::Parse(url), "POST", body, headers, timeoutMs);
    }

    HttpResponse HttpClient::Put(const std::string &url,
                                 const std::string &body,
                                 const std::map<std::string, std::string> &headers,
                                 int timeoutMs) {
        return Send(HttpUrl::Parse(url), "PUT", body, headers, timeoutMs);
    }
}
