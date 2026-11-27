English | [🇨🇳中文](README_ZH.md)
# jsonrpc4c

> A high-performance [JSON-RPC 2.0](https://www.jsonrpc.org/specification) implementation in C++17. This is the C++ sibling of [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go): the wire format, method dispatch (`Service/Method`), hooks, rate limiting, batch calls, notifications, TCP framing and client-side load-balancing all follow the Go reference implementation, so a `jsonrpc4c` client talks to a `jsonrpc4go` server and vice versa.

JSON-RPC 2.0 is the wire protocol that powers **[MCP (Model Context Protocol)](https://modelcontextprotocol.io/)** — the standard interface between LLMs and external tools / data sources. Because `jsonrpc4c` speaks this protocol natively over TCP, it lets C++ services expose their functions as tools that any JSON-RPC (or MCP) client can call.

## 🧰 Installing
The library vendors its Boost dependencies (Boost.JSON + Boost.Describe), so it builds anywhere with CMake ≥ 3.25 and a C++17 compiler:

```cmake
include(FetchContent)
FetchContent_Declare(jsonrpc4c
        GIT_REPOSITORY https://github.com/sunquakes/jsonrpc4c
        GIT_TAG main)
FetchContent_MakeAvailable(jsonrpc4c)
target_link_libraries(your_target jsonrpc4c)
```

Or add the repository as a submodule and `add_subdirectory(jsonrpc4c)`.

## 📖 Getting started
Server methods are ordinary member functions taking value arguments and returning the result directly (optionally throwing `jsonrpc4c::RpcError` for a custom error). Arguments travel as a positional JSON array (`"params":[1,6]`).

- Server
```cpp
#include <jsonrpc4c/tcp-server.h>

class IntRpc {
public:
    int Add(int a, int b) { return a + b; }
};
JSONRPC4C_REGISTER(IntRpc, (Add)) // reflect the public methods

int main() {
    IntRpc intRpc;
    jsonrpc4c::TcpServer server(3232); // the protocol is tcp
    server.Register("IntRpc", &intRpc);
    server.Start();
}
```
- Client
```cpp
#include <jsonrpc4c/tcp-client.h>

int main() {
    jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232");
    auto [result, err] = client.Call<int>("Add", 1, 6);
    // data sent: {"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]}
    // data received: {"id":"1","jsonrpc":"2.0","result":7}
    std::cout << err << std::endl;  // (empty)
    std::cout << result << std::endl; // 7
}
```
Runnable versions live in [`examples/tcp`](examples/tcp).

## ⚔️ Test
```
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## 🚀 More features
- Struct results and arguments
```cpp
struct Result { int sum = 0; };
JSONRPC4C_REGISTER(Result, (sum))

class IntRpc {
public:
    Result Add2(int a, int b) { return Result{a + b}; }
};
JSONRPC4C_REGISTER(IntRpc, (Add2))

// client
auto [res, err] = client.Call<Result>("Add2", 2, 3); // res.sum == 5
```

- Hooks (add the following code before `server.Start()`)
```cpp
// Set the hook function of before method execution; returning a non-empty
// string aborts the request with a custom error (-32000) carrying it.
server.SetBeforeFunc([](const boost::json::value& id, const std::string& method,
                        const boost::json::value& params) -> std::string {
    return method == "Add" ? "Custom Error" : "";
});
// Set the hook function of after method execution
server.SetAfterFunc([](const boost::json::value& id, const std::string& method,
                       const boost::json::value& result) -> std::string {
    return "";
});
```

- Rate limit (add the following code before `server.Start()`)
```cpp
server.SetRateLimit(20, 10); // max concurrent burst 10, max 20 requests per second
```

- Custom package EOF when the protocol is tcp
```cpp
// Add the following code before 'server.Start()'
server.SetOptions(jsonrpc4c::TcpOption{"aaaaaa", 1024 * 1024 * 2});
// Add the following code before the first client call
client.SetOptions(jsonrpc4c::TcpOption{"aaaaaa", 1024 * 1024 * 2});
```

- Notify
```cpp
// notify: no result is returned, only an error
std::string err = client.Notify("SetStored", 1);
// data sent: {"jsonrpc":"2.0","method":"IntRpc/SetStored","params":[1]}
```

- Batch call
```cpp
client.BatchAppend("Add", 1, 6);
client.BatchAppend("Add2", 2, 3);
auto [results, err] = client.BatchCall();
// data sent: [{"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]},{"id":"2",...}]
// data received: [{"id":"1","jsonrpc":"2.0","result":7},{"id":"2","jsonrpc":"2.0","result":{"sum":5}}]
std::cout << results[0].error;  // (empty)
std::cout << results[1].result; // {"sum":5}
```

- Client-Side Load-Balancing
```cpp
jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232,127.0.0.1:3233,127.0.0.1:3234");
```

- Bind a method to a typed function
```cpp
// Bind fixes the client, method and result type once.
auto add = client.Bind<int, int, int>("Add");
auto [sum, err] = add(1, 6); // 7, ""
```

- Manual method binding (lambdas, free functions, `std::function`)
```cpp
server.Register("IntRpc")
    .Method("Add", std::function<int(int, int)>([](int a, int b) { return a + b; }));
```

## 🔌 Interoperability with jsonrpc4go
The TCP framing (default `\r\n` package delimiter), request/response envelopes and error codes are identical to [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go):

```cpp
// A jsonrpc4c client against a jsonrpc4go server — no changes needed.
jsonrpc4c::TcpClient client("IntRpc", "127.0.0.1:3232");
auto [sum, err] = client.Call<int>("Add", 1, 6);
```

## 🗺️ Roadmap
`jsonrpc4c` currently mirrors the TCP transport of jsonrpc4go. HTTP transport, service discovery and an rpcgen-style typed client generator are not ported yet.

## 📄 License
Source code in `jsonrpc4c` is available under the [Apache-2.0 license](/LICENSE).
