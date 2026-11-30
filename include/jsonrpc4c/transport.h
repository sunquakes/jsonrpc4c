#ifndef JSONRPC4C_TRANSPORT_H
#define JSONRPC4C_TRANSPORT_H

#include <istream>
#include <mutex>
#include <ostream>
#include <string>

namespace jsonrpc4c {
    /**
     * A line-delimited message channel: exactly one JSON-RPC message per line.
     */
    class Transport {
    public:
        virtual ~Transport() = default;

        /**
         * Read one message line. Returns false when the peer closed the stream.
         */
        virtual bool ReadLine(std::string &line) = 0;

        /**
         * Write one message line. Returns false when writing failed.
         */
        virtual bool WriteLine(const std::string &line) = 0;
    };

    /**
     * Newline-delimited JSON over a pair of streams. With the default
     * constructor this is stdin/stdout, which is how MCP hosts launch a local
     * server as a child process.
     */
    class StdioTransport : public Transport {
    private:
        std::istream *in_;

        std::ostream *out_;

        std::mutex writeMutex_;

    public:
        StdioTransport();

        StdioTransport(std::istream &in, std::ostream &out);

        bool ReadLine(std::string &line) override;

        bool WriteLine(const std::string &line) override;
    };
}

#endif //JSONRPC4C_TRANSPORT_H
