#include "jsonrpc4c/mcp-client.h"

#include <exception>
#include <stdexcept>
#include <utility>

namespace jsonrpc4c::mcp {
    Client::Client(Transport &transport, Implementation info)
        : transport_(transport), info_(std::move(info)) {
    }

    json::value Client::Request(const std::string &method, json::value params) {
        const int id = nextId_++;

        json::object request;
        request["jsonrpc"] = "2.0";
        request["id"] = id;
        request["method"] = method;
        if (!params.is_null()) {
            request["params"] = std::move(params);
        }

        if (!transport_.WriteLine(json::serialize(request))) {
            throw std::runtime_error("MCP client: failed to send " + method);
        }

        const json::value requestId = id;
        std::string line;
        while (transport_.ReadLine(line)) {
            if (line.empty()) {
                continue;
            }

            json::value message;
            try {
                message = json::parse(line);
            } catch (const std::exception &) {
                continue;
            }
            if (!message.is_object()) {
                continue;
            }

            json::object &object = message.as_object();
            const json::value *methodValue = object.if_contains("method");
            const json::value *idValue = object.if_contains("id");

            if (methodValue != nullptr && idValue != nullptr) {
                // Server-initiated request; answer with an empty result.
                json::object response;
                response["jsonrpc"] = "2.0";
                response["id"] = *idValue;
                response["result"] = json::object{};
                transport_.WriteLine(json::serialize(response));
                continue;
            }

            if (idValue == nullptr || *idValue != requestId) {
                continue;
            }

            if (const json::value *error = object.if_contains("error")) {
                std::string text = "unknown error";
                if (error->is_object()) {
                    if (const json::value *messageValue = error->as_object().if_contains("message")) {
                        text = StringValue(*messageValue);
                    }
                }
                throw std::runtime_error("MCP client: " + method + " failed: " + text);
            }

            if (const json::value *result = object.if_contains("result")) {
                return *result;
            }
            return json::value(nullptr);
        }

        throw std::runtime_error("MCP client: connection closed while waiting for " + method);
    }

    void Client::Notify(const std::string &method, json::value params) {
        json::object notification;
        notification["jsonrpc"] = "2.0";
        notification["method"] = method;
        if (!params.is_null()) {
            notification["params"] = std::move(params);
        }
        if (!transport_.WriteLine(json::serialize(notification))) {
            throw std::runtime_error("MCP client: failed to send " + method);
        }
    }

    void Client::Initialize() {
        json::object params;
        params["protocolVersion"] = kProtocolVersion;
        params["capabilities"] = json::object{};
        json::object clientInfo;
        clientInfo["name"] = info_.name;
        clientInfo["version"] = info_.version;
        params["clientInfo"] = std::move(clientInfo);

        json::value result = Request("initialize", std::move(params));
        if (!result.is_object()) {
            throw std::runtime_error("MCP client: malformed initialize result");
        }

        const json::object &object = result.as_object();
        if (const json::value *version = object.if_contains("protocolVersion")) {
            protocolVersion_ = StringValue(*version);
        }
        if (const json::value *serverInfo = object.if_contains("serverInfo"); serverInfo != nullptr && serverInfo->is_object()) {
            const json::object &serverObject = serverInfo->as_object();
            if (const json::value *name = serverObject.if_contains("name")) {
                serverInfo_.name = StringValue(*name);
            }
            if (const json::value *version = serverObject.if_contains("version")) {
                serverInfo_.version = StringValue(*version);
            }
        }

        Notify("notifications/initialized", json::value(nullptr));
        initialized_ = true;
    }

    std::vector<Tool> Client::ListTools() {
        json::value result = Request("tools/list", json::value(json::object{}));
        std::vector<Tool> tools;
        if (!result.is_object()) {
            return tools;
        }

        const json::value *list = result.as_object().if_contains("tools");
        if (list == nullptr || !list->is_array()) {
            return tools;
        }

        for (const json::value &item: list->as_array()) {
            if (!item.is_object()) {
                continue;
            }
            const json::object &object = item.as_object();

            Tool tool;
            if (const json::value *name = object.if_contains("name")) {
                tool.name = StringValue(*name);
            }
            if (const json::value *description = object.if_contains("description")) {
                tool.description = StringValue(*description);
            }
            if (const json::value *schema = object.if_contains("inputSchema"); schema != nullptr && schema->is_object()) {
                tool.inputSchema = schema->as_object();
            }
            tools.push_back(std::move(tool));
        }
        return tools;
    }

    ToolResult Client::CallTool(const std::string &name, const json::object &arguments) {
        json::object params;
        params["name"] = name;
        params["arguments"] = arguments;

        json::value result = Request("tools/call", std::move(params));
        if (!result.is_object()) {
            throw std::runtime_error("MCP client: malformed tools/call result");
        }
        return ParseToolResult(result.as_object());
    }
}
