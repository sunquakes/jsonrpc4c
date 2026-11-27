#ifndef JSONRPC4C_CLIENT_H
#define JSONRPC4C_CLIENT_H

#include <string>
#include <vector>

#include <boost/json.hpp>

#include "common.h"
#include "properties.h"

namespace jsonrpc4c {
    /**
     * Result of one item in a batch call, mirroring client.BatchResult.
     * @field result the decoded result value (null on error)
     * @field error the error message, empty on success
     */
    struct BatchResult {
        boost::json::value result;
        std::string error;
    };

    /**
     * Protocol-independent client state, mirroring jsonrpc4go client.Client:
     * the service name prefixing every method and the pending batch list.
     */
    class Client {
    protected:
        std::string name;

        std::vector<boost::json::object> requestList_;

        /**
         * Build one request object: "Service/Method" with positional params.
         * A null id produces a notification.
         */
        boost::json::object BuildRequest(const boost::json::value& id, const std::string& method,
                                         const boost::json::array& params) {
            return jsonrpc4c::BuildRequest(id, name + "/" + method, params);
        }

        /**
         * Extract (result, error) from a single response object, mirroring
         * common.GetSingleResponse.
         */
        static std::pair<boost::json::value, std::string> GetSingleResponse(const boost::json::object& resp) {
            if (resp.contains("error") && !resp.at("error").is_null()) {
                const auto& err = resp.at("error");
                if (err.is_object() && err.as_object().contains("message")) {
                    return {nullptr, err.as_object().at("message").as_string().c_str()};
                }
                return {nullptr, "unknown error"};
            }
            if (resp.contains("result")) {
                return {resp.at("result"), ""};
            }
            return {nullptr, ""};
        }

    public:
        explicit Client(std::string service) : name(std::move(service)) {}

        virtual ~Client() = default;
    };
};

#endif //JSONRPC4C_CLIENT_H
