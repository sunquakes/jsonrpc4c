[English](README.md) | 中文
# jsonrpc4c

> 基于 C++17 的高性能 [JSON-RPC 2.0](https://www.jsonrpc.org/specification) 实现，提供 TCP 与 **Streamable HTTP** 两种传输，支持方法分发（`Service/Method`）、钩子、限流、批量调用、通知、TCP 分包以及客户端负载均衡。

JSON-RPC 2.0 正是 **[MCP（Model Context Protocol）](https://modelcontextprotocol.io/)** 所采用的线协议——即大模型与外部工具/数据源之间的标准接口。`jsonrpc4c` 原生支持通过 TCP 与 **Streamable HTTP** 使用该协议，并内置仅工具（tools-only）的 MCP 服务端/客户端以及基于反射的类型安全客户端，可以让 C++ 服务把函数暴露为任何 JSON-RPC（或 MCP）客户端可调用的工具。

## 🧰 安装
库内已内置所需的 Boost 依赖（Boost.JSON + Boost.Describe），只要有 CMake ≥ 3.25 和 C++17 编译器即可构建：

```cmake
include(FetchContent)
FetchContent_Declare(jsonrpc4c
        GIT_REPOSITORY https://github.com/sunquakes/jsonrpc4c
        GIT_TAG main)
FetchContent_MakeAvailable(jsonrpc4c)
target_link_libraries(your_target jsonrpc4c)
```

也可以将仓库作为子模块引入并 `add_subdirectory(jsonrpc4c)`。

## 📖 快速开始
服务端方法是普通的成员函数：按值接收参数、直接返回结果（需要自定义错误时抛出 `jsonrpc4c::RpcError`）。参数以位置数组传输（`"params":[1,6]`）。

- 服务端
```cpp
#include <jsonrpc4c/tcp-server.h>

class IntRpc {
public:
    int Add(int a, int b) { return a + b; }
};
JSONRPC4C_REGISTER(IntRpc, (Add)) // 反射注册公有方法

int main() {
    IntRpc intRpc;
    jsonrpc4c::TcpServer server(3232); // 协议为 tcp
    server.Register("IntRpc", &intRpc);
    server.Start();
}
```
- 客户端
```cpp
#include <jsonrpc4c/tcp-client.h>

int main() {
    jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232");
    auto [result, err] = client.Call<int>("Add", 1, 6);
    // 发送数据：{"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]}
    // 接收数据：{"id":"1","jsonrpc":"2.0","result":7}
    std::cout << err << std::endl;    // （空）
    std::cout << result << std::endl; // 7
}
```
可运行示例见 [`examples/tcp`](examples/tcp)。

## ⚔️ 测试
```
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## 🚀 更多特性
- 结构体出入参
```cpp
struct Result { int sum = 0; };
JSONRPC4C_REGISTER(Result, (sum))

class IntRpc {
public:
    Result Add2(int a, int b) { return Result{a + b}; }
};
JSONRPC4C_REGISTER(IntRpc, (Add2))

// 客户端
auto [res, err] = client.Call<Result>("Add2", 2, 3); // res.sum == 5
```

- 钩子（在 `server.Start()` 之前添加以下代码）
```cpp
// 方法执行前的钩子；返回非空字符串将以自定义错误（-32000）中断执行并返回该消息
server.SetBeforeFunc([](const boost::json::value& id, const std::string& method,
                        const boost::json::value& params) -> std::string {
    return method == "Add" ? "Custom Error" : "";
});
// 方法执行后的钩子
server.SetAfterFunc([](const boost::json::value& id, const std::string& method,
                       const boost::json::value& result) -> std::string {
    return "";
});
```

- 限流（在 `server.Start()` 之前添加以下代码）
```cpp
server.SetRateLimit(20, 10); // 最大并发 10，每秒最多 20 次请求
```

- 自定义分包 EOF（协议为 tcp 时）
```cpp
// 在 'server.Start()' 之前添加
server.SetOptions(jsonrpc4c::TcpOption{"aaaaaa", 1024 * 1024 * 2});
// 在客户端首次调用之前添加
client.SetOptions(jsonrpc4c::TcpOption{"aaaaaa", 1024 * 1024 * 2});
```

- 通知
```cpp
// notify：不返回结果，只返回错误
std::string err = client.Notify("SetStored", 1);
// 发送数据：{"jsonrpc":"2.0","method":"IntRpc/SetStored","params":[1]}
```

- 批量调用
```cpp
client.BatchAppend("Add", 1, 6);
client.BatchAppend("Add2", 2, 3);
auto [results, err] = client.BatchCall();
// 发送数据：[{"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]},{"id":"2",...}]
// 接收数据：[{"id":"1","jsonrpc":"2.0","result":7},{"id":"2","jsonrpc":"2.0","result":{"sum":5}}]
std::cout << results[0].error;  // （空）
std::cout << results[1].result; // {"sum":5}
```

- 客户端负载均衡
```cpp
jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232,127.0.0.1:3233,127.0.0.1:3234");
```

- 把方法绑定为类型安全的函数
```cpp
// Bind 一次性固定客户端、方法与结果类型。
auto add = client.Bind<int, int, int>("Add");
auto [sum, err] = add(1, 6); // 7, ""
```

- 手动绑定方法（lambda、自由函数、`std::function`）
```cpp
server.Register("IntRpc")
    .Method("Add", std::function<int(int, int)>([](int a, int b) { return a + b; }));
```

## 🤖 作为 MCP 框架使用
注册服务后，其每个公有方法都会成为一个名为 `ServiceName_MethodName` 的 [MCP](https://modelcontextprotocol.io) 工具，`inputSchema` 由方法签名自动生成（参数名为 `arg0..argN`，C++ 无法反射参数名）。

- 基于 stdio 的 MCP 服务端
```cpp
#include <memory>

#include <jsonrpc4c/mcp-server.h>
#include <jsonrpc4c/service.h>
#include <jsonrpc4c/transport.h>

class IntRpc {
public:
    int Add(int a, int b) { return a + b; }
};
JSONRPC4C_REGISTER(IntRpc, (Add))

int main() {
    jsonrpc4c::mcp::Server server({"my-server", "1.0.0"});
    server.AddService(std::make_shared<jsonrpc4c::ToolService<IntRpc>>(
            std::make_shared<IntRpc>(), "IntRpc")); // 工具名 "IntRpc_Add"

    jsonrpc4c::StdioTransport transport; // 每行一条 JSON 消息
    server.Run(transport);               // 服务直到宿主关闭管道
}
```

- MCP 客户端
```cpp
#include <iostream>

#include <jsonrpc4c/mcp-client.h>
#include <jsonrpc4c/transport.h>

int main() {
    jsonrpc4c::StdioTransport transport;
    jsonrpc4c::mcp::Client client(transport, {"my-client", "1.0.0"});

    client.Initialize();
    for (const jsonrpc4c::mcp::Tool& tool: client.ListTools()) {
        std::cout << tool.name << std::endl; // IntRpc_Add
    }
    jsonrpc4c::mcp::ToolResult result = client.CallTool("IntRpc_Add", {{"arg0", 2}, {"arg1", 3}});
    std::cout << jsonrpc4c::mcp::TextContent(result) << std::endl; // 5
}
```

- 手动注册工具（不想用反射时的替代方式）
```cpp
jsonrpc4c::mcp::Tool add;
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
server.AddTool(add, [](const boost::json::object& args) {
    long long sum = args.at("a").as_int64() + args.at("b").as_int64();
    return jsonrpc4c::mcp::ToolResult::Text(std::to_string(sum));
});
```

## 🌊 Streamable HTTP 传输（兼容 MCP）
单一 `POST /mcp` 端点，实现 [MCP Streamable HTTP 传输](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports)。MCP 方法（`initialize`、`ping`、`tools/list`、`tools/call`）由内嵌的 `mcp::Server` 处理；普通 JSON-RPC 调用（`Service/Method` + 位置参数）共用同一端点。会话通过 `Mcp-Session-Id` 传递；未知会话返回 `404`，通知返回 `202`，`DELETE` 结束会话，批量请求以 JSON 数组应答。响应为 `application/json`（暂不支持 SSE 流式响应）。

- 服务端
```cpp
#include <memory>

#include <jsonrpc4c/jsonrpc4c.h>

class IntRpc {
public:
    int Add(int a, int b) { return a + b; }
};
JSONRPC4C_REGISTER(IntRpc, (Add))

int main() {
    auto server = jsonrpc4c::NewServer("streamable-http", 3200);
    server->Register(std::make_shared<IntRpc>(), "IntRpc"); // JSON-RPC "IntRpc/Add"
    server->AddService(std::make_shared<jsonrpc4c::ToolService<IntRpc>>(
            std::make_shared<IntRpc>(), "IntRpc"));         // MCP 工具 "IntRpc_Add"
    server->Start(); // 提供 http://0.0.0.0:3200/mcp
}
```

- 客户端（动态与强类型）
```cpp
auto client = jsonrpc4c::NewClient("IntRpc", "streamable-http", "localhost:3200");
int sum = client->Call<int>("Add", 1, 6); // 7

// 强类型客户端：构造时绑定类，无需传方法名字符串。
auto typed = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int typedSum = typed->Call(&IntRpc::Add, 1, 6); // 7
```

- 接口式客户端（一个宏同时声明接口、Stub 与 schema）
```cpp
// 每个方法元组为 (返回类型, 方法名, ((参数类型, 参数名), ...))；
// 无参数方法写 ()。
JSONRPC4C_INTERFACE(IntRpc,
                    (int, Add, ((int, a), (int, b))),
                    (std::string, Greet, ((const std::string &, who))),
                    (void, Reset, ()))

auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int sum = client->Add(1, 6);             // 7，线上方法为 "IntRpc/Add"
std::string hi = client->Greet("world"); // "Hello, world!"
client->Reset();                         // 无参数方法
```
调用即普通方法调用，参数与返回类型都在编译期检查，调用处没有方法名字符串、也没有 `<int>`。该宏还会注册使用真实参数名（`a`、`b`，而非 `arg0..argN`）的 MCP 输入 schema。全部由预处理器生成：无构建步骤、无运行时反射，仅需 C++17。

- 客户端生成器（`rpcgen`，不使用宏）
用 JSON 描述服务（`IntRpc.json`）：
```json
{
  "service": "IntRpc",
  "methods": [
    {"name": "Add", "return": "int",
     "params": [{"type": "int", "name": "a"}, {"type": "int", "name": "b"}]},
    {"name": "Greet", "return": "std::string",
     "params": [{"type": "const std::string &", "name": "who"}]},
    {"name": "Reset", "return": "void", "params": []}
  ]
}
```
生成客户端头文件（`rpcgen` 可执行文件随构建产生）：
```sh
cmake --build build --target rpcgen
./build/rpcgen IntRpc.json IntRpc_client.h
```
```cpp
#include "IntRpc_client.h"

auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int sum = client->Add(1, 6);             // 7，线上方法为 "IntRpc/Add"
std::string hi = client->Greet("world"); // "Hello, world!"
client->Reset();                         // 无参数方法
```
生成的头文件包含抽象接口、被 `NewClient<IntRpc>` 自动发现的 Stub 以及使用真实参数名的 MCP schema，行为与 `JSONRPC4C_INTERFACE` 一致但不使用任何宏。未知字段、非法标识符以及重复的方法名或参数名会在生成阶段报错。

- 基于 Streamable HTTP 的 MCP 客户端
```cpp
jsonrpc4c::StreamableHttpTransport transport("localhost", 3200);
jsonrpc4c::mcp::Client client(transport, {"my-client", "1.0.0"});

client.Initialize();
auto tools = client.ListTools(); // IntRpc_Add
auto result = client.CallTool("IntRpc_Add", {{"arg0", 2}, {"arg1", 3}});
```

## 🗺️ 路线图
`jsonrpc4c` 目前支持 TCP 与 Streamable HTTP 传输，并提供 MCP 服务端/客户端。服务注册发现与 SSE 流式响应尚未实现。

## 📄 许可证
`jsonrpc4c` 源码基于 [Apache-2.0 许可证](/LICENSE) 开源。
