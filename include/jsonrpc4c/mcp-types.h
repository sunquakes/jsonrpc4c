#ifndef JSONRPC4C_MCP_TYPES_H
#define JSONRPC4C_MCP_TYPES_H

#include <boost/json.hpp>

#include <functional>
#include <string>
#include <vector>

namespace jsonrpc4c::mcp {
    namespace json = boost::json;

    // Default MCP revision spoken by this implementation. Older revisions are
    // still accepted during initialize negotiation.
    inline constexpr const char *kProtocolVersion = "2025-06-18";

    struct Implementation {
        std::string name;
        std::string version;
    };

    struct Tool {
        std::string name;
        std::string description;
        json::object inputSchema = json::object{{"type",   "object"},
                                                {"properties", json::object{}}};
    };

    // One content block returned by a tool. MCP wraps tool output in a list so
    // text, images and embedded resources can share the same shape.
    struct ToolResult {
        std::vector<json::value> content;
        bool isError = false;

        static ToolResult Text(std::string text) {
            ToolResult result;
            json::object block;
            block["type"] = "text";
            block["text"] = std::move(text);
            result.content.emplace_back(std::move(block));
            return result;
        }

        static ToolResult Error(std::string text) {
            ToolResult result = Text(std::move(text));
            result.isError = true;
            return result;
        }
    };

    using ToolHandler = std::function<ToolResult(const json::object &arguments)>;

    // JSON-RPC 2.0 error codes used by the MCP layer.
    enum class ErrorCode : int {
        ParseError = -32700,
        InvalidRequest = -32600,
        MethodNotFound = -32601,
        InvalidParams = -32602,
        InternalError = -32603,
    };

    inline std::string StringValue(const json::value &value) {
        if (!value.is_string()) {
            return {};
        }
        return std::string(value.as_string().c_str());
    }

    inline json::object ErrorResponse(const json::value *id, ErrorCode code, const std::string &message) {
        json::object error;
        error["code"] = static_cast<int>(code);
        error["message"] = message;

        json::object response;
        response["jsonrpc"] = "2.0";
        response["id"] = id == nullptr ? json::value(nullptr) : *id;
        response["error"] = std::move(error);
        return response;
    }

    inline ToolResult ParseToolResult(const json::object &result) {
        ToolResult toolResult;
        if (const json::value *content = result.if_contains("content"); content != nullptr && content->is_array()) {
            for (const json::value &block : content->as_array()) {
                toolResult.content.emplace_back(block);
            }
        }
        if (const json::value *isError = result.if_contains("isError"); isError != nullptr && isError->is_bool()) {
            toolResult.isError = isError->as_bool();
        }
        return toolResult;
    }

    // Concatenates the text blocks of a tool result, which is what most callers want.
    inline std::string TextContent(const ToolResult &result) {
        std::string text;
        for (const json::value &block : result.content) {
            if (!block.is_object()) {
                continue;
            }
            const json::object &object = block.as_object();
            const json::value *type = object.if_contains("type");
            if (type == nullptr || StringValue(*type) != "text") {
                continue;
            }
            if (const json::value *value = object.if_contains("text")) {
                text += StringValue(*value);
            }
        }
        return text;
    }
}

#endif //JSONRPC4C_MCP_TYPES_H
