[English](README.md) | 🇨🇳中文

# jsonrpc4c

> 基于 C++17 的 [JSON-RPC 2.0](https://www.jsonrpc.org/specification) 实现。
> 支持带连接池的 TCP 服务端/客户端与 Streamable HTTP 服务端/客户端（单一
> `/mcp` 端点），并提供基于 stdio 与 Streamable HTTP 传输的仅工具
> （tools-only）[MCP（Model Context Protocol）](https://modelcontextprotocol.io)
> 服务端与客户端。

JSON-RPC 2.0 正是 **[MCP（Model Context Protocol）](https://modelcontextprotocol.io/)**
的底层通信协议 —— MCP 是 LLM 与外部工具 / 数据源之间的标准接口。由于
`jsonrpc4c` 原生支持该协议，它既是一个通用的 RPC 框架，也是在 C++ 中构建
**MCP 服务端与客户端** 的理想基础，让 AI Agent 能把你的服务当作一等公民的
工具来调用。

## 🤖 作为 MCP 框架使用

[Model Context Protocol (MCP)](https://modelcontextprotocol.io/) 规范了 AI
助手发现和调用外部工具的方式。它的消息层就是 JSON-RPC 2.0 —— 与 `jsonrpc4c`
所基于的协议完全相同：

- **将 C++ 函数暴露为 MCP 工具** —— 通过 `AddTool` 注册处理函数，即可成为可被
  AI 调用的工具，并通过 `tools/list` 对外发布。
- **基于反射的服务注册** —— 用 `JSONRPC4C_REGISTER` 声明结构体的方法列表，
  每个方法自动成为 JSON-RPC 方法（`Service/Method`），并通过 `AddService`
  成为名为 `Service_Method` 的 MCP 工具，`inputSchema` 由方法签名自动生成
  （参数名为 `arg0..argN`，C++ 无法反射参数名）。
- **类型安全的客户端绑定** —— `NewClient<IntRpc>(...)` 在构造时绑定类；
  `client->Call(&IntRpc::Add, 1, 6)` 通过反射解析线上方法名，参数与返回类型
  在编译期检查。
- **双向角色** —— 使用 `mcp::Server` / `mcp::Client` API，既可充当 MCP 服务端
  （工具提供方），也可充当 MCP 客户端（调用远程工具的 Agent）。
- **内置 stdio 传输** —— IDE、聊天客户端等 MCP 宿主会将服务端作为子进程启动，
  并通过其 stdin / stdout 交换按行分隔的 JSON 消息。
- **可插拔传输** —— `Transport` 只有两个方法（`ReadLine` / `WriteLine`），同一
  服务端可运行在 socket、管道或内存回环（测试套件即采用此方式）之上。
- **Streamable HTTP** —— 单一 `POST /mcp` 端点，支持 `Mcp-Session-Id` 会话，
  通过 jsonrpc4js 风格的 `NewServer` / `NewClient` API 提供服务。
- **协议支持** —— `initialize`（支持 `2025-06-18`、`2025-03-26`、`2024-11-05`
  版本协商）、`notifications/initialized`、`ping`、`tools/list`、`tools/call`。
  通知（notification）一律不回复；工具抛出异常时会以 `isError` 内容块返回，
  而不是协议错误。

```cpp
// One registration: a JSON-RPC method over TCP and an MCP tool at the same time.
struct IntRpc { int Add(int a, int b) { return a + b; } };
JSONRPC4C_REGISTER(IntRpc, (Add))

jsonrpc4c::TcpServer server(3232);
server.Register(std::make_shared<IntRpc>(), "IntRpc"); // callable as "IntRpc/Add"
server.Start(); // blocks — run it on its own thread

jsonrpc4c::mcp::Server mcpServer({"my-server", "1.0.0"});
mcpServer.AddService(std::make_shared<jsonrpc4c::Service<IntRpc>>(
        std::make_shared<IntRpc>(), "IntRpc"));        // published as tool "IntRpc_Add"
```

## 🌊 Streamable HTTP 传输（兼容 MCP）

`StreamableHttpServer` 在单一的 `POST /mcp` 端点上提供服务，遵循
[MCP Streamable HTTP 传输规范](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports)：

- MCP 方法（`initialize`、`ping`、`tools/list`、`tools/call`）由内嵌的
  `mcp::Server` 处理；普通 JSON-RPC 调用（`Service/Method` + 位置参数）由
  `Dispatcher` 处理 —— 两者共用同一端点。
- 批量请求（由调用组成的 JSON 数组）以 JSON 数组应答。
- `Mcp-Session-Id` 会话：`initialize` 会签发会话 ID，后续 MCP 请求必须携带
  （未知会话返回 `404`），`DELETE /mcp` 结束会话。
- 通知一律返回 `202`；一元请求返回 `application/json`。
- 不提供服务端到客户端的 SSE 通道（GET），返回 `405`。

```cpp
// jsonrpc4js-style API
auto server = jsonrpc4c::NewServer("streamable-http", 3200);
server->Register(std::make_shared<IntRpc>(), "IntRpc"); // callable as "IntRpc/Add"
server->AddService(std::make_shared<jsonrpc4c::Service<IntRpc>>(
        std::make_shared<IntRpc>(), "IntRpc"));          // MCP tool "IntRpc_Add"
server->Start(); // serves http://0.0.0.0:3200/mcp — run it on its own thread

auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int sum = client->Call(&IntRpc::Add, 1, 2); // 3

// Full MCP client over the same transport:
jsonrpc4c::StreamableHttpTransport transport("localhost", 3200);
jsonrpc4c::mcp::Client mcpClient(transport, {"my-client", "1.0.0"});
mcpClient.Initialize();
auto result = mcpClient.CallTool("IntRpc_Add", {{"arg0", 1}, {"arg1", 2}});
```

## 🧰 安装

```bash
git clone https://github.com/sunquakes/jsonrpc4c
cd jsonrpc4c
cmake -S . -B build
cmake --build build -j
```

Boost.JSON / Boost.Describe 与 GoogleTest 已随仓库提供，无需额外安装依赖。

## 📖 快速开始

结构体只需注册一次：其方法立刻可以作为 JSON-RPC 调用
（`Service/Method`，位置参数），也可以作为 MCP 工具调用
（`Service_Method`，schema 由方法签名自动生成）。

- 服务端
```cpp
#include "jsonrpc4c/jsonrpc4c.h"

struct IntRpc {
    int Add(int a, int b) { return a + b; }
    std::string Greet(const std::string &who) { return "Hello, " + who + "!"; }
};
JSONRPC4C_REGISTER(IntRpc, (Add, Greet))

int main() {
    auto server = jsonrpc4c::NewServer("streamable-http", 3200);
    server->Register(std::make_shared<IntRpc>(), "IntRpc"); // JSON-RPC
    server->AddService(std::make_shared<jsonrpc4c::Service<IntRpc>>(
            std::make_shared<IntRpc>(), "IntRpc"));         // MCP tools
    server->Start(); // serves http://0.0.0.0:3200/mcp
}
```

- 客户端
```cpp
#include <iostream>

#include "jsonrpc4c/jsonrpc4c.h"

int main() {
    auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
    int sum = client->Call(&IntRpc::Add, 1, 6);             // 7
    std::string hi = client->Call(&IntRpc::Greet, "world"); // "Hello, world!"
    std::cout << sum << hi << std::endl;
}
```

- MCP 客户端（完整握手、工具发现与调用）
```cpp
#include <iostream>

#include "jsonrpc4c/jsonrpc4c.h"

int main() {
    jsonrpc4c::StreamableHttpTransport transport("localhost", 3200);
    jsonrpc4c::mcp::Client client(transport, {"my-client", "1.0.0"});

    client.Initialize();
    for (const jsonrpc4c::mcp::Tool &tool: client.ListTools()) {
        std::cout << tool.name << '\n'; // IntRpc_Add, IntRpc_Greet
    }

    auto result = client.CallTool("IntRpc_Add", {{"arg0", 2}, {"arg1", 3}});
    std::cout << jsonrpc4c::mcp::TextContent(result) << '\n'; // "5"
}
```

## ⚔️ 测试

```bash
./build/test/jsonrpc4c_test
```

## 🚀 更多特性

- TCP 上的 JSON-RPC
```cpp
jsonrpc4c::TcpServer server(3232);
server.Register(std::make_shared<IntRpc>(), "IntRpc");
server.Start(); // blocks — run it on its own thread

jsonrpc4c::TcpClient client("127.0.0.1", 3232);
int sum = client.Call<int>("IntRpc/Add", 1, 6);        // 7
std::string hi = client.Call<std::string>("IntRpc/Greet", "server");
```

- TCP 协议下自定义分包 EOF
```cpp
jsonrpc4c::TcpOption option{"\r\n", 1024 * 1024};
server.SetOption(option); // add before server.Start()
```

- 动态 JSON-RPC 客户端（不绑定类；按名称调用方法，显式指定返回类型）
```cpp
auto client = jsonrpc4c::NewClient("IntRpc", "streamable-http", "localhost:3200");
int sum = client->Call<int>("Add", 1, 6); // wire method "IntRpc/Add"
```

- 底层 MCP：手动注册工具并手写 schema（不需要反射时的替代方式）
```cpp
#include "jsonrpc4c/mcp-server.h"
#include "jsonrpc4c/transport.h"

using namespace jsonrpc4c;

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
```

## 📄 许可证

`jsonrpc4c` 源码基于 [Apache-2.0 许可证](LICENSE) 提供。
