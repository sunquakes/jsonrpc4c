#ifndef JSONRPC4C_HTTP_H
#define JSONRPC4C_HTTP_H

#include <map>
#include <string>

namespace jsonrpc4c::http {
    struct CaseInsensitiveLess {
        bool operator()(const std::string &a, const std::string &b) const;
    };

    using HeaderMap = std::map<std::string, std::string, CaseInsensitiveLess>;

    struct Request {
        std::string method;
        std::string path;
        HeaderMap headers;
        std::string body;
    };

    struct Response {
        int status = 200;
        HeaderMap headers;
        std::string body;
    };

    const char *StatusText(int status);

    const std::string *FindHeader(const HeaderMap &headers, const std::string &name);

    /**
     * Read one HTTP/1.1 request from a socket. Returns false on EOF or a
     * malformed message.
     */
    bool ReadRequest(int socket, Request &request);

    /**
     * Write one HTTP/1.1 response with Connection: close.
     */
    bool WriteResponse(int socket, const Response &response);

    /**
     * POST a body to host:port/path and read the complete response.
     * On failure, error carries the reason.
     */
    bool Post(const std::string &host, int port, const std::string &path,
              const HeaderMap &headers, const std::string &body,
              Response &response, std::string &error);
}

#endif //JSONRPC4C_HTTP_H
