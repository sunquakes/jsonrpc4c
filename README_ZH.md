[English](README.md) | 中文
# jsonrpc4c

> 基于 C++17 的高性能 [JSON-RPC 2.0](https://www.jsonrpc.org/specification) 实现。本项目是 [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go) 的 C++ 姊妹实现：线格式、方法分发（`Service/Method`）、钩子、限流、批量调用、通知、TCP 分包以及客户端负载均衡均参照 Go 版实现，因此 `jsonrpc4c` 客户端可以直接调用 `jsonrpc4go` 服务端，反之亦然。

JSON-RPC 2.0 正是 **[MCP（Model Context Protocol）](https://modelcontextprotocol.io/)** 所采用的线协议——即大模型与外部工具/数据源之间的标准接口。`jsonrpc4c` 原生支持通过 TCP 使用该协议，可以让 C++ 服务把函数暴露为任何 JSON-RPC 客户端可调用的工具。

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

## 🔌 与 jsonrpc4go 互操作
TCP 分包（默认 `\r\n` 分隔符）、请求/响应信封与错误码均与 [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go) 完全一致：

```cpp
// jsonrpc4c 客户端直接调用 jsonrpc4go 服务端——无需任何改动。
jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232");
auto [sum, err] = client.Call<int>("Add", 1, 6);
```

## 🗺️ 路线图
对照 jsonrpc4go 的移植计划（HTTP 传输、服务注册发现、rpcgen 式类型安全客户端）见 [TASKS.md](TASKS.md)。

## 📄 许可证
`jsonrpc4c` 源码基于 [Apache-2.0 许可证](/LICENSE) 开源。
