#ifndef JSONRPC4C_JSON_UTIL_H
#define JSONRPC4C_JSON_UTIL_H

#include <boost/json.hpp>

#include <string>

namespace jsonrpc4c {
    /**
     * Read a JSON scalar as a string. etcd's JSON gateway encodes int64
     * (lease IDs, TTLs) as strings, while other registries use numbers.
     */
    inline std::string JsonAsString(const boost::json::value &value) {
        if (value.is_string()) {
            return std::string(value.as_string());
        }
        if (value.is_int64()) {
            return std::to_string(value.as_int64());
        }
        if (value.is_uint64()) {
            return std::to_string(value.as_uint64());
        }
        if (value.is_double()) {
            return std::to_string(value.as_double());
        }
        return "";
    }

    inline int JsonAsInt(const boost::json::value &value) {
        if (value.is_int64()) {
            return static_cast<int>(value.as_int64());
        }
        if (value.is_uint64()) {
            return static_cast<int>(value.as_uint64());
        }
        if (value.is_double()) {
            return static_cast<int>(value.as_double());
        }
        if (value.is_string()) {
            try {
                return std::stoi(std::string(value.as_string()));
            } catch (...) {
                return 0;
            }
        }
        return 0;
    }

    inline bool JsonAsBool(const boost::json::value &value, bool fallback = false) {
        if (value.is_bool()) {
            return value.as_bool();
        }
        if (value.is_string()) {
            return std::string(value.as_string()) == "true";
        }
        return fallback;
    }
}

#endif //JSONRPC4C_JSON_UTIL_H
