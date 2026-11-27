# jsonrpc4c

A C++17 client and server implementation of JSON-RPC 2.0 over TCP, plus a
tools-only [Model Context Protocol (MCP)](https://modelcontextprotocol.io)
server and client over a newline-delimited stdio transport.

[English](#jsonrpc4c) · [简体中文](#中文)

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

---

## 中文

基于 C++17 的 JSON-RPC 2.0 客户端与服务端实现（TCP 传输），并提供仅支持工具
（tools-only）的 [Model Context Protocol（MCP）](https://modelcontextprotocol.io)
服务端与客户端，使用按行分隔的 stdio 传输。

### 特性

- **TCP 上的 JSON-RPC 2.0** —— 带连接池的 socket 服务端/客户端。
- **MCP 服务端** —— 通过 `AddTool` 注册工具，可在任意 `Transport` 上服务
  （内置 stdio，IDE 等 MCP 宿主可将其作为子进程启动）。
- **MCP 客户端** —— `Initialize` 握手、`ListTools`、`CallTool`。
- **协议支持** —— `initialize`（支持 `2025-06-18`、`2025-03-26`、`2024-11-05`
  版本协商）、`notifications/initialized`、`ping`、`tools/list`、`tools/call`。
  通知（notification）一律不回复；工具抛出异常时会以 `isError` 内容块返回，
  而不是协议错误。

### 构建

```bash
cmake -S . -B build
cmake --build build -j
```

运行测试：

```bash
./build/test/jsonrpc4c_test --gtest_filter='Mcp*'
```

### MCP 服务端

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

### MCP 客户端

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

### 自定义传输

`Transport` 只有两个方法 —— `ReadLine` / `WriteLine` —— 因此 MCP 层无需改动
即可运行在 socket、管道或内存回环（测试套件即采用此方式）之上。

### 环境要求

- CMake >= 3.25，支持 C++17 的编译器
- Boost.JSON 与 Boost.Describe（已随仓库提供于 `include/`）
- GoogleTest（已随仓库提供于 `test/googletest`）

### 许可证

Apache-2.0
