#include "jsonrpc4c/mcp-server.h"

#include <exception>
#include <utility>

namespace jsonrpc4c::mcp {
    namespace {
        const char *kSupportedProtocolVersions[] = {"2025-06-18", "2025-03-26", "2024-11-05"};

        std::string NegotiateProtocolVersion(const json::object *params) {
            if (params != nullptr) {
                const json::value *requested = params->if_contains("protocolVersion");
                if (requested != nullptr && requested->is_string()) {
                    std::string version = StringValue(*requested);
                    for (const char *supported: kSupportedProtocolVersions) {
                        if (version == supported) {
                            return version;
                        }
                    }
                }
            }
            return kProtocolVersion;
        }
    }

    Server::Server(Implementation info, std::string protocolVersion)
        : info_(std::move(info)), protocolVersion_(std::move(protocolVersion)) {
    }

    void Server::AddTool(Tool tool, ToolHandler handler) {
        std::string name = tool.name;
        tools_[name] = Entry{std::move(tool), std::move(handler)};
    }

    void Server::AddService(const std::shared_ptr<ServiceBase> &service) {
        for (const ServiceMethod &method: service->Methods()) {
            Tool tool;
            tool.name = service->Name() + "_" + method.name;
            tool.description = "Call " + service->Name() + "/" + method.name;
            tool.inputSchema = method.inputSchema;

            const std::size_t argCount = tool.inputSchema.at("properties").as_object().size();
            ServiceMethod invoker = method;
            AddTool(std::move(tool), [invoker, argCount](const json::object &arguments) {
                json::array positional;
                for (std::size_t index = 0; index < argCount; ++index) {
                    std::string key = std::string("arg") + std::to_string(index);
                    const json::value *value = arguments.if_contains(key);
                    if (value == nullptr) {
                        throw std::invalid_argument("missing argument: " + key);
                    }
                    positional.push_back(*value);
                }
                return ToolResult::Text(json::serialize(invoker.invoke(positional)));
            });
        }
    }

    json::value Server::Result(const json::value &id, json::value result) const {
        json::object response;
        response["jsonrpc"] = "2.0";
        response["id"] = id;
        response["result"] = std::move(result);
        return response;
    }

    json::value Server::InitializeResult(const json::value &id, const json::object *params) const {
        json::object toolsCapability;
        toolsCapability["listChanged"] = false;

        json::object capabilities;
        capabilities["tools"] = std::move(toolsCapability);

        json::object serverInfo;
        serverInfo["name"] = info_.name;
        serverInfo["version"] = info_.version;

        json::object result;
        result["protocolVersion"] = params == nullptr ? protocolVersion_ : NegotiateProtocolVersion(params);
        result["capabilities"] = std::move(capabilities);
        result["serverInfo"] = std::move(serverInfo);
        return Result(id, std::move(result));
    }

    json::value Server::ToolsListResult(const json::value &id) const {
        json::array list;
        for (const auto &entry: tools_) {
            json::object tool;
            tool["name"] = entry.second.tool.name;
            tool["description"] = entry.second.tool.description;
            tool["inputSchema"] = entry.second.tool.inputSchema;
            list.push_back(std::move(tool));
        }

        json::object result;
        result["tools"] = std::move(list);
        return Result(id, std::move(result));
    }

    json::value Server::ToolsCallResult(const json::value &id, const json::object *params) const {
        if (params == nullptr) {
            return json::value(ErrorResponse(&id, ErrorCode::InvalidParams, "Missing params"));
        }

        const json::value *nameValue = params->if_contains("name");
        if (nameValue == nullptr || !nameValue->is_string()) {
            return json::value(ErrorResponse(&id, ErrorCode::InvalidParams, "Invalid tool name"));
        }

        std::string name = StringValue(*nameValue);
        auto iterator = tools_.find(name);
        if (iterator == tools_.end()) {
            return json::value(ErrorResponse(&id, ErrorCode::InvalidParams, "Unknown tool: " + name));
        }

        json::object arguments;
        if (const json::value *argumentsValue = params->if_contains("arguments")) {
            if (argumentsValue->is_object()) {
                arguments = argumentsValue->as_object();
            } else if (!argumentsValue->is_null()) {
                return json::value(ErrorResponse(&id, ErrorCode::InvalidParams, "arguments must be an object"));
            }
        }

        ToolResult toolResult;
        try {
            toolResult = iterator->second.handler(arguments);
        } catch (const std::exception &exception) {
            toolResult = ToolResult::Error(exception.what());
        }

        json::array content;
        for (const json::value &block: toolResult.content) {
            content.push_back(block);
        }

        json::object result;
        result["content"] = std::move(content);
        result["isError"] = toolResult.isError;
        return Result(id, std::move(result));
    }

    std::optional<json::value> Server::HandleMessage(const json::value &message) {
        if (!message.is_object()) {
            return json::value(ErrorResponse(nullptr, ErrorCode::InvalidRequest, "Invalid Request"));
        }

        const json::object &request = message.as_object();
        const json::value *methodValue = request.if_contains("method");
        const json::value *id = request.if_contains("id");

        if (methodValue == nullptr || !methodValue->is_string()) {
            // A response from the peer needs no answer; anything else is invalid.
            if (!request.contains("result") && !request.contains("error")) {
                return json::value(ErrorResponse(id, ErrorCode::InvalidRequest, "Invalid Request"));
            }
            return std::nullopt;
        }

        const std::string method = StringValue(*methodValue);
        const bool notification = id == nullptr;

        const json::object *params = nullptr;
        if (const json::value *paramsValue = request.if_contains("params"); paramsValue != nullptr && paramsValue->is_object()) {
            params = &paramsValue->as_object();
        }

        if (method == "initialize") {
            return notification ? std::nullopt : std::optional<json::value>(InitializeResult(*id, params));
        }
        if (method == "notifications/initialized") {
            initialized_ = true;
            return std::nullopt;
        }
        if (method == "ping") {
            json::object empty;
            return notification ? std::nullopt : std::optional<json::value>(Result(*id, std::move(empty)));
        }
        if (method == "tools/list") {
            return notification ? std::nullopt : std::optional<json::value>(ToolsListResult(*id));
        }
        if (method == "tools/call") {
            return notification ? std::nullopt : std::optional<json::value>(ToolsCallResult(*id, params));
        }
        if (notification) {
            // Unknown notifications must not be answered.
            return std::nullopt;
        }
        return json::value(ErrorResponse(id, ErrorCode::MethodNotFound, "Method not found: " + method));
    }

    void Server::Run(Transport &transport) {
        std::string line;
        while (transport.ReadLine(line)) {
            if (line.empty()) {
                continue;
            }

            json::value message;
            try {
                message = json::parse(line);
            } catch (const std::exception &) {
                json::value error = json::value(ErrorResponse(nullptr, ErrorCode::ParseError, "Parse error"));
                transport.WriteLine(json::serialize(error));
                continue;
            }

            std::optional<json::value> response = HandleMessage(message);
            if (response.has_value()) {
                transport.WriteLine(json::serialize(*response));
            }
        }
    }
}
