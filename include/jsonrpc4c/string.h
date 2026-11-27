#ifndef JSONRPC4C_STRING_H
#define JSONRPC4C_STRING_H

#include <sstream>
#include <string>
#include <vector>

namespace jsonrpc4c {
    /**
     * Split a string by a delimiter.
     * @param input the string to split
     * @param delimiter the separator character
     * @return the list of tokens
     */
    inline std::vector<std::string> split(const std::string& input, char delimiter) {
        std::vector<std::string> tokens;
        std::stringstream ss(input);
        std::string token;

        while (getline(ss, token, delimiter)) {
            tokens.push_back(token);
        }

        return tokens;
    }
};

#endif //JSONRPC4C_STRING_H
