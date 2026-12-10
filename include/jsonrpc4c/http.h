#ifndef JSONRPC4C_HTTP_H
#define JSONRPC4C_HTTP_H

#include <map>
#include <string>

namespace jsonrpc4c {
    std::string UrlEncode(const std::string &input);

    std::string UrlDecode(const std::string &input);

    /**
     * A parsed HTTP URL, e.g. "http://localhost:8500?token=abc".
     * Query parameters are kept decoded so drivers can merge/override them.
     */
    struct HttpUrl {
        std::string scheme = "http";
        std::string host;
        int port = 80;
        std::string path = "/";
        std::map<std::string, std::string> query;

        static HttpUrl Parse(const std::string &raw);

        std::string QueryString() const;

        /**
         * Path plus encoded query string, ready to be written in the request line.
         */
        std::string RequestTarget() const;
    };

    struct HttpResponse {
        int status = 0;
        std::map<std::string, std::string> headers; // lower case header names
        std::string body;
    };

    /**
     * A tiny HTTP/1.1 client built directly on POSIX sockets.
     * Only "http://" is supported; no third-party dependency is required.
     */
    class HttpClient {
    public:
        static HttpResponse Send(const HttpUrl &url,
                                 const std::string &method,
                                 const std::string &body = "",
                                 const std::map<std::string, std::string> &headers = {},
                                 int timeoutMs = 5000);

        static HttpResponse Get(const std::string &url, int timeoutMs = 5000);

        static HttpResponse Post(const std::string &url,
                                 const std::string &body,
                                 const std::map<std::string, std::string> &headers = {},
                                 int timeoutMs = 5000);

        static HttpResponse Put(const std::string &url,
                                const std::string &body,
                                const std::map<std::string, std::string> &headers = {},
                                int timeoutMs = 5000);
    };
}

#endif //JSONRPC4C_HTTP_H
