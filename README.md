# jsonrpc4c

A C++17 client and server implementation of JSON-RPC 2.0 over TCP, plus a
tools-only [Model Context Protocol (MCP)](https://modelcontextprotocol.io)
server and client over a newline-delimited stdio transport.

[English](README.md) · [简体中文](README_zh.md)

## Features

- **JSON-RPC 2.0 over TCP** — socket server/client with a connection pool.
- **MCP server** — register tools with `AddTool`, serve over any `Transport`
  (stdio out of the box, so MCP hosts like IDEs can launch it as a child
  process).
- **MCP client** — `Initialize` handshake, `ListTools`, `CallTool`.
- **Protocol support** — `initialize` (version negotiation for `2025-06-18`,
  `2025-03-26`, `2024-11-05`), `notifications/initialized`, `ping`,
  `tools/list`, `tools/call`. Notifications never get a reply; a tool that
  throws is reported as an `isError` content block instead of a protocol
  error.

## Build

```bash
cmake -S . -B build
cmake --build build -j
```

Run the tests:

```bash
./build/test/jsonrpc4c_test --gtest_filter='Mcp*'
```

## MCP server

```cpp
#include "jsonrpc4c/mcp-server.h"
#include "jsonrpc4c/transport.h"

using namespace jsonrpc4c;

int main() {
    mcp::Server server({"my-server", "1.0.0"});

    mcp::Tool add;
    add.name = "add";
    add.description = "Add two integers";
    add.inputSchema = boost::json::object{
            {"type", "object"},
            {"properties", boost::json::object{
                    {"a", boost::json::object{{"type", "integer"}}},
                    {"b", boost::json::object{{"type", "integer"}}},
            }},
            {"required", boost::json::array{"a", "b"}},
    };
    server.AddTool(add, [](const boost::json::object &args) {
        long long sum = args.at("a").as_int64() + args.at("b").as_int64();
        return mcp::ToolResult::Text(std::to_string(sum));
    });

    StdioTransport transport; // stdin/stdout, one JSON message per line
    server.Run(transport);    // serves until the host closes the pipe
}
```

## MCP client

```cpp
#include "jsonrpc4c/mcp-client.h"
#include "jsonrpc4c/transport.h"

using namespace jsonrpc4c;

StdioTransport transport; // or any Transport implementation
mcp::Client client(transport, {"my-client", "1.0.0"});

client.Initialize();

for (const mcp::Tool &tool: client.ListTools()) {
    std::cout << tool.name << ": " << tool.description << '\n';
}

mcp::ToolResult result = client.CallTool("add", {{"a", 2}, {"b", 3}});
if (!result.isError) {
    std::cout << mcp::TextContent(result) << '\n'; // "5"
}
```

## Custom transports

`Transport` is a two-method interface — `ReadLine` / `WriteLine` — so the MCP
layer can run over sockets, pipes, or an in-memory loopback (used by the test
suite) without changes.

## Requirements

- CMake >= 3.25, a C++17 compiler
- Boost.JSON and Boost.Describe (vendored under `include/`)
- GoogleTest (vendored under `test/googletest`)

## License

Apache-2.0
