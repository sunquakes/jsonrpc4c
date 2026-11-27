#ifndef JSONRPC4C_PROPERTIES_H
#define JSONRPC4C_PROPERTIES_H

#include <stdexcept>
#include <string>

namespace jsonrpc4c {
    /**
     * JSON-RPC 2.0 protocol version.
     */
    inline const std::string JSONRPC_VERSION = "2.0";

    /**
     * Standard error codes, mirroring jsonrpc4go/common/error.go.
     */
    enum ErrorCode {
        WithoutError = 0,
        ParseError = -32700,
        InvalidRequest = -32600,
        MethodNotFound = -32601,
        InvalidParams = -32602,
        InternalError = -32603,
        CustomError = -32000
    };

    /**
     * Default message for a standard error code.
     * @param code error code
     * @return message, empty for unknown codes
     */
    inline std::string CodeMessage(int code) {
        switch (code) {
            case ParseError: return "Parse error";
            case InvalidRequest: return "Invalid request";
            case MethodNotFound: return "Method not found";
            case InvalidParams: return "Invalid params";
            case InternalError: return "Internal error";
            default: return "";
        }
    }

    /**
     * Thrown by a registered method to return a custom error (-32000)
     * carrying the given message, like returning an error in jsonrpc4go.
     */
    class RpcError : public std::runtime_error {
    public:
        explicit RpcError(const std::string& message) : std::runtime_error(message) {}
    };

    /**
     * Thrown by the dispatcher when the params array does not match the
     * method signature; mapped to InvalidParams (-32602).
     */
    class InvalidParamsError : public std::runtime_error {
    public:
        explicit InvalidParamsError(const std::string& message) : std::runtime_error(message) {}
    };

    /**
     * TCP transport options, mirroring jsonrpc4go/server.TcpOptions.
     * @field packageEof end-of-package delimiter appended to every frame
     * @field packageMaxLength maximum accepted package length in bytes
     */
    struct TcpOption {
        std::string packageEof = "\r\n";
        long packageMaxLength = 1024 * 1024 * 2;
    };

    /**
     * A parsed "ip:port" service address.
     */
    struct TcpAddress {
        std::string ip;
        int port;
    };

    /**
     * Client connection pool options, mirroring jsonrpc4go/client.PoolOptions.
     * @field minIdle minimum number of idle connections kept warm
     * @field maxActive maximum number of connections (idle + borrowed)
     */
    struct PoolOption {
        int minIdle = 5;
        int maxActive = 5;
    };
};

#endif //JSONRPC4C_PROPERTIES_H
