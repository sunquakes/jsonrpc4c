#include "jsonrpc4c/http.h"

#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace jsonrpc4c::http {
    namespace {
        std::string ToLower(std::string value) {
            for (char &c: value) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return value;
        }

        std::string Trim(const std::string &value) {
            std::size_t begin = value.find_first_not_of(" \t");
            if (begin == std::string::npos) {
                return {};
            }
            std::size_t end = value.find_last_not_of(" \t");
            return value.substr(begin, end - begin + 1);
        }
    }

    bool CaseInsensitiveLess::operator()(const std::string &a, const std::string &b) const {
        return ToLower(a) < ToLower(b);
    }

    const char *StatusText(int status) {
        switch (status) {
            case 200: return "OK";
            case 202: return "Accepted";
            case 400: return "Bad Request";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 406: return "Not Acceptable";
            default: return "Internal Server Error";
        }
    }

    const std::string *FindHeader(const HeaderMap &headers, const std::string &name) {
        auto iterator = headers.find(name);
        return iterator == headers.end() ? nullptr : &iterator->second;
    }

    bool ReadRequest(int socket, Request &request) {
        std::string data;
        char buffer[4096];

        while (data.find("\r\n\r\n") == std::string::npos) {
            int received = recv(socket, buffer, sizeof(buffer), 0);
            if (received <= 0) {
                return false;
            }
            data.append(buffer, received);
        }

        std::size_t headerEnd = data.find("\r\n\r\n");
        std::istringstream head(data.substr(0, headerEnd));
        request.body = data.substr(headerEnd + 4);

        std::string line;
        if (!std::getline(head, line)) {
            return false;
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::istringstream requestLine(line);
        std::string version;
        if (!(requestLine >> request.method >> request.path >> version)) {
            return false;
        }

        while (std::getline(head, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            std::size_t colon = line.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            request.headers[Trim(line.substr(0, colon))] = Trim(line.substr(colon + 1));
        }

        std::size_t contentLength = 0;
        if (const std::string *value = FindHeader(request.headers, "Content-Length")) {
            contentLength = std::strtoul(value->c_str(), nullptr, 10);
        }
        while (request.body.size() < contentLength) {
            int received = recv(socket, buffer, sizeof(buffer), 0);
            if (received <= 0) {
                return false;
            }
            request.body.append(buffer, received);
        }
        if (request.body.size() > contentLength) {
            request.body.resize(contentLength);
        }
        return true;
    }

    bool WriteResponse(int socket, const Response &response) {
        std::ostringstream out;
        out << "HTTP/1.1 " << response.status << " " << StatusText(response.status) << "\r\n";
        for (const auto &header: response.headers) {
            out << header.first << ": " << header.second << "\r\n";
        }
        if (FindHeader(response.headers, "Content-Type") == nullptr) {
            out << "Content-Type: application/json\r\n";
        }
        out << "Content-Length: " << response.body.size() << "\r\n";
        out << "Connection: close\r\n\r\n";
        out << response.body;

        std::string payload = out.str();
        std::size_t sent = 0;
        while (sent < payload.size()) {
            int written = send(socket, payload.c_str() + sent, payload.size() - sent, 0);
            if (written <= 0) {
                return false;
            }
            sent += static_cast<std::size_t>(written);
        }
        return true;
    }

    bool Post(const std::string &host, int port, const std::string &path,
              const HeaderMap &headers, const std::string &body,
              Response &response, std::string &error) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo *result = nullptr;
        if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &result) != 0 || result == nullptr) {
            error = "Failed to resolve " + host;
            return false;
        }

        int clientSocket = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
        if (clientSocket < 0) {
            freeaddrinfo(result);
            error = "Failed to create socket";
            return false;
        }
        if (connect(clientSocket, result->ai_addr, result->ai_addrlen) != 0) {
            freeaddrinfo(result);
            close(clientSocket);
            error = "Failed to connect to " + host + ":" + std::to_string(port);
            return false;
        }
        freeaddrinfo(result);

        std::ostringstream request;
        request << "POST " << path << " HTTP/1.1\r\n"
                << "Host: " << host << ":" << port << "\r\n"
                << "Accept: application/json, text/event-stream\r\n"
                << "Content-Type: application/json\r\n"
                << "Content-Length: " << body.size() << "\r\n"
                << "Connection: close\r\n";
        for (const auto &header: headers) {
            std::string name = ToLower(header.first);
            if (name == "content-type" || name == "accept" || name == "content-length" || name == "connection") {
                continue;
            }
            request << header.first << ": " << header.second << "\r\n";
        }
        request << "\r\n" << body;

        std::string payload = request.str();
        std::size_t sent = 0;
        while (sent < payload.size()) {
            int written = send(clientSocket, payload.c_str() + sent, payload.size() - sent, 0);
            if (written <= 0) {
                close(clientSocket);
                error = "Failed to send request";
                return false;
            }
            sent += static_cast<std::size_t>(written);
        }

        std::string data;
        char buffer[4096];
        while (true) {
            int received = recv(clientSocket, buffer, sizeof(buffer), 0);
            if (received < 0) {
                close(clientSocket);
                error = "Failed to read response";
                return false;
            }
            if (received == 0) {
                break;
            }
            data.append(buffer, received);
        }
        close(clientSocket);

        std::size_t headerEnd = data.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            error = "Malformed HTTP response";
            return false;
        }
        std::istringstream head(data.substr(0, headerEnd));
        std::string version, statusText;
        if (!(head >> version >> statusText)) {
            error = "Malformed HTTP status line";
            return false;
        }
        response.status = std::atoi(statusText.c_str());

        std::string line;
        std::getline(head, line);
        while (std::getline(head, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            std::size_t colon = line.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            response.headers[Trim(line.substr(0, colon))] = Trim(line.substr(colon + 1));
        }
        response.body = data.substr(headerEnd + 4);
        return true;
    }
}
