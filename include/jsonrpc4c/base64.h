#ifndef JSONRPC4C_BASE64_H
#define JSONRPC4C_BASE64_H

#include <string>

namespace jsonrpc4c {
    /**
     * Encode binary data with the standard base64 alphabet (RFC 4648).
     * etcd's JSON gateway transports every key/value as base64.
     */
    inline std::string Base64Encode(const std::string &input) {
        static const char table[] =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        std::string out;
        out.reserve((input.size() + 2) / 3 * 4);

        std::size_t i = 0;
        while (i + 2 < input.size()) {
            unsigned int n = (static_cast<unsigned char>(input[i]) << 16) |
                             (static_cast<unsigned char>(input[i + 1]) << 8) |
                             static_cast<unsigned char>(input[i + 2]);
            out.push_back(table[(n >> 18) & 0x3F]);
            out.push_back(table[(n >> 12) & 0x3F]);
            out.push_back(table[(n >> 6) & 0x3F]);
            out.push_back(table[n & 0x3F]);
            i += 3;
        }

        if (i < input.size()) {
            unsigned int n = static_cast<unsigned char>(input[i]) << 16;
            if (i + 1 < input.size()) {
                n |= static_cast<unsigned char>(input[i + 1]) << 8;
            }
            out.push_back(table[(n >> 18) & 0x3F]);
            out.push_back(table[(n >> 12) & 0x3F]);
            out.push_back(i + 1 < input.size() ? table[(n >> 6) & 0x3F] : '=');
            out.push_back('=');
        }

        return out;
    }

    inline std::string Base64Decode(const std::string &input) {
        auto value = [](unsigned char c) -> int {
            if (c >= 'A' && c <= 'Z') return c - 'A';
            if (c >= 'a' && c <= 'z') return c - 'a' + 26;
            if (c >= '0' && c <= '9') return c - '0' + 52;
            if (c == '+') return 62;
            if (c == '/') return 63;
            return -1;
        };

        std::string out;
        out.reserve(input.size() / 4 * 3);

        unsigned int buffer = 0;
        int bits = 0;
        for (char ch : input) {
            int v = value(static_cast<unsigned char>(ch));
            if (v < 0) {
                continue;
            }
            buffer = (buffer << 6) | static_cast<unsigned int>(v);
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                out.push_back(static_cast<char>((buffer >> bits) & 0xFF));
            }
        }

        return out;
    }
}

#endif //JSONRPC4C_BASE64_H
