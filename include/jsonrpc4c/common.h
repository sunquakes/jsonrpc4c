#ifndef JSONRPC4C_COMMON_H
#define JSONRPC4C_COMMON_H

#include <atomic>
#include <chrono>
#include <initializer_list>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/describe.hpp>
#include <boost/json.hpp>
#include <boost/mp11.hpp>

#include "properties.h"
#include "string.h"

namespace jsonrpc4c {
    /**
     * Generate the next request id (a decimal string), like nextRequestID
     * in jsonrpc4go.
     */
    inline std::string NextRequestId() {
        static std::atomic<uint64_t> seq{0};
        return std::to_string(++seq);
    }

    /**
     * Parse a JSON-RPC method name of the form "Service/Method" or
     * "Service.Method", mirroring common.ParseRequestMethod.
     * @param method full method name
     * @param sName output service name
     * @param mName output method name
     * @return true when the name is well-formed
     */
    inline bool ParseRequestMethod(const std::string& method, std::string& sName, std::string& mName) {
        std::string m = method;
        // Tolerate an optional leading separator, as sent by some clients.
        size_t start = m.find_first_not_of("./");
        if (start == std::string::npos) {
            return false;
        }
        m = m.substr(start);
        char sep = m.find('/') != std::string::npos ? '/' : '.';
        size_t sp = m.rfind(sep);
        if (sp == std::string::npos || sp == 0 || sp == m.size() - 1) {
            return false;
        }
        sName = m.substr(0, sp);
        mName = m.substr(sp + 1);
        return true;
    }

    /**
     * Capitalize the first letter of a string (common.Capitalize).
     */
    inline std::string Capitalize(const std::string& str) {
        if (str.empty()) {
            return str;
        }
        std::string out = str;
        if (out[0] >= 'a' && out[0] <= 'z') {
            out[0] -= 32;
        } else {
            return str;
        }
        return out;
    }

    /**
     * Convert a snake_case string to CamelCase (common.LineToHump), so
     * "hello_world" resolves the service registered as "HelloWorld".
     */
    inline std::string LineToHump(const std::string& in) {
        std::vector<std::string> parts = split(in, '_');
        std::string out;
        for (const std::string& p: parts) {
            out += Capitalize(p);
        }
        return out;
    }

    /**
     * Token-bucket rate limiter mirroring golang.org/x/time/rate.Limiter
     * used by jsonrpc4go (rate requests/second with a burst allowance).
     */
    class RateLimiter {
    private:
        double rate_;
        double burst_;
        double tokens_;
        std::chrono::steady_clock::time_point last_;
        std::mutex mtx_;

    public:
        RateLimiter(double rate, int burst)
                : rate_(rate), burst_(static_cast<double>(burst)), tokens_(static_cast<double>(burst)),
                  last_(std::chrono::steady_clock::now()) {}

        /**
         * Allow consumes one token when available.
         * @return true if the request may proceed
         */
        bool Allow() {
            std::lock_guard<std::mutex> lock(mtx_);
            auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - last_).count();
            last_ = now;
            tokens_ += elapsed * rate_;
            if (tokens_ > burst_) {
                tokens_ = burst_;
            }
            if (tokens_ >= 1.0) {
                tokens_ -= 1.0;
                return true;
            }
            return false;
        }
    };

    namespace detail {
        template<class T>
        struct IsVector : std::false_type {
        };
        template<class T, class A>
        struct IsVector<std::vector<T, A>> : std::true_type {
            using value_type = T;
        };

        // std::remove_cvref_t arrived in C++20; the project targets C++17.
        template<class T>
        using BareType = typename std::remove_cv<typename std::remove_reference<T>::type>::type;

        /**
         * Map a C++ parameter type to a minimal JSON schema object for
         * tools/list. Containers become arrays, everything else that is not a
         * primitive is reported as an object.
         */
        template<class T>
        boost::json::object JsonSchemaType() {
            if constexpr (std::is_same_v<T, bool>) {
                return boost::json::object{{"type", "boolean"}};
            } else if constexpr (std::is_integral_v<T>) {
                return boost::json::object{{"type", "integer"}};
            } else if constexpr (std::is_floating_point_v<T>) {
                return boost::json::object{{"type", "number"}};
            } else if constexpr (std::is_same_v<T, std::string>) {
                return boost::json::object{{"type", "string"}};
            } else if constexpr (IsVector<T>::value) {
                boost::json::object schema{{"type", "array"}};
                schema["items"] = JsonSchemaType<typename IsVector<T>::value_type>();
                return schema;
            } else {
                return boost::json::object{{"type", "object"}};
            }
        }

        /**
         * Build the object schema from named entries, marking every entry as
         * required (the same rule the reflection-based schema uses).
         */
        inline boost::json::object NamedSchema(
                std::initializer_list<std::pair<std::string, boost::json::object>> items) {
            boost::json::object properties;
            boost::json::array required;
            for (const auto &item: items) {
                properties[item.first] = item.second;
                required.push_back(boost::json::value(item.first));
            }
            boost::json::object schema;
            schema["type"] = "object";
            schema["properties"] = std::move(properties);
            if (!required.empty()) {
                schema["required"] = std::move(required);
            }
            return schema;
        }

        /**
         * Input schemas that carry the real parameter names, keyed by
         * "Service/Method". Filled by JSONRPC4C_INTERFACE and by headers
         * emitted by rpcgen; ToolService prefers them over the arg0..argN
         * reflection schema.
         */
        inline std::map<std::string, boost::json::object> &SchemaOverrides() {
            static std::map<std::string, boost::json::object> overrides;
            return overrides;
        }

        inline const boost::json::object *FindSchemaOverride(const std::string &name) {
            std::map<std::string, boost::json::object> &overrides = SchemaOverrides();
            auto iterator = overrides.find(name);
            return iterator == overrides.end() ? nullptr : &iterator->second;
        }

        /**
         * Serialize the public data members of a boost::describe-annotated
         * struct to a JSON object.
         */
        template<class T>
        inline boost::json::value DescribeToJson(const T& v) {
            boost::json::object o;
            boost::mp11::mp_for_each<boost::describe::describe_members<T,
                    boost::describe::mod_public>>(
                    [&](auto d) {
                        if constexpr (std::is_member_object_pointer_v<decltype(d.pointer)>) {
                            o[d.name] = boost::json::value_from(v.*(d.pointer));
                        }
                    });
            return o;
        }

        /**
         * Populate the public data members of a boost::describe-annotated
         * struct from a JSON object; missing members keep their default value.
         */
        template<class T>
        inline T DescribeFromJson(const boost::json::value& jv) {
            T v{};
            const auto& o = jv.as_object();
            boost::mp11::mp_for_each<boost::describe::describe_members<T,
                    boost::describe::mod_public>>(
                    [&](auto d) {
                        if constexpr (!std::is_member_function_pointer_v<decltype(d.pointer)>) {
                            if (o.contains(d.name)) {
                                using FieldType = std::remove_reference_t<decltype(v.*(d.pointer))>;
                                v.*(d.pointer) = boost::json::value_to<FieldType>(o.at(d.name));
                            }
                        }
                    });
            return v;
        }
    }

#ifndef JSONRPC4C_REGISTER
    /**
     * Register a struct with the server: generates its boost::describe
     * annotation plus boost::json tag_invoke conversions for its public
     * data members, so it can cross the wire like a Go struct with json
     * tags, and Server::Register(name, &obj) auto-binds its public methods.
     */
#define JSONRPC4C_REGISTER(C, Members) \
    BOOST_DESCRIBE_STRUCT(C, (), Members) \
    inline const char *Jsonrpc4cServiceName(const C *) { return #C; } \
    inline boost::json::value tag_invoke(boost::json::value_from_tag, C const& v) { \
        return ::jsonrpc4c::detail::DescribeToJson(v); \
    } \
    inline C tag_invoke(boost::json::value_to_tag<C>, boost::json::value const& jv) { \
        return ::jsonrpc4c::detail::DescribeFromJson<C>(jv); \
    }
#endif

    /**
     * Build a JSON-RPC request value; a null id produces a notification.
     * @param id request id, or json::null for a notification
     * @param method full method name ("Service/Method")
     * @param params positional params array
     */
    inline boost::json::object BuildRequest(const boost::json::value& id, const std::string& method,
                                            const boost::json::array& params) {
        boost::json::object req;
        if (!id.is_null()) {
            req["id"] = id;
        }
        req["jsonrpc"] = JSONRPC_VERSION;
        req["method"] = method;
        req["params"] = params;
        return req;
    }

    /**
     * Build an error response with a standard code, mirroring common.E.
     * @param id request id, or json::null for a notification
     * @param code standard error code
     */
    inline boost::json::object BuildError(const boost::json::value& id, int code) {
        boost::json::object err{
                {"code", code},
                {"message", CodeMessage(code)},
                {"data", nullptr}
        };
        boost::json::object resp;
        if (!id.is_null()) {
            resp["id"] = id;
        }
        resp["jsonrpc"] = JSONRPC_VERSION;
        resp["error"] = err;
        return resp;
    }

    /**
     * Build a custom error response (-32000), mirroring common.CE.
     * @param id request id, or json::null for a notification
     * @param message error message
     */
    inline boost::json::object BuildCustomError(const boost::json::value& id, const std::string& message) {
        boost::json::object err{
                {"code", CustomError},
                {"message", message},
                {"data", nullptr}
        };
        boost::json::object resp;
        if (!id.is_null()) {
            resp["id"] = id;
        }
        resp["jsonrpc"] = JSONRPC_VERSION;
        resp["error"] = err;
        return resp;
    }

    /**
     * Build a success response, mirroring common.S.
     * @param id request id, or json::null for a notification
     * @param result method result
     */
    inline boost::json::object BuildSuccess(const boost::json::value& id, const boost::json::value& result) {
        boost::json::object resp;
        if (!id.is_null()) {
            resp["id"] = id;
        }
        resp["jsonrpc"] = JSONRPC_VERSION;
        resp["result"] = result;
        return resp;
    }
};

#endif //JSONRPC4C_COMMON_H
