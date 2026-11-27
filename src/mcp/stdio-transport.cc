#include "jsonrpc4c/transport.h"

#include <iostream>

namespace jsonrpc4c {
    StdioTransport::StdioTransport() : in_(&std::cin), out_(&std::cout) {
    }

    StdioTransport::StdioTransport(std::istream &in, std::ostream &out) : in_(&in), out_(&out) {
    }

    bool StdioTransport::ReadLine(std::string &line) {
        if (!std::getline(*in_, line)) {
            return false;
        }
        // Tolerate CRLF hosts.
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        return true;
    }

    bool StdioTransport::WriteLine(const std::string &line) {
        std::lock_guard<std::mutex> lock(writeMutex_);
        *out_ << line << '\n';
        out_->flush();
        return static_cast<bool>(*out_);
    }
}
