English | [🇨🇳中文](README_ZH.md)
# jsonrpc4c

> A high-performance [JSON-RPC 2.0](https://www.jsonrpc.org/specification) implementation in C++17. It provides TCP and **Streamable HTTP** transports with method dispatch (`Service/Method`), hooks, rate limiting, batch calls, notifications, TCP framing and client-side load-balancing.

JSON-RPC 2.0 is the wire protocol that powers **[MCP (Model Context Protocol)](https://modelcontextprotocol.io/)** — the standard interface between LLMs and external tools / data sources. `jsonrpc4c` speaks this protocol natively over TCP and **Streamable HTTP**, and ships a tools-only MCP server/client plus a reflection-based typed client, so C++ services can expose their functions as tools that any JSON-RPC (or MCP) client can call.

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

## 🤖 Use as an MCP framework
Registering a service publishes every public method as an [MCP](https://modelcontextprotocol.io) tool named `ServiceName_MethodName`, with an `inputSchema` generated from the signature (parameters are `arg0..argN`; C++ cannot reflect parameter names).

- MCP server over stdio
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
            std::make_shared<IntRpc>(), "IntRpc")); // tool "IntRpc_Add"

    jsonrpc4c::StdioTransport transport; // one JSON message per line
    server.Run(transport);               // serves until the host closes the pipe
}
```

- MCP client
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

- Manual tool registration (escape hatch when reflection is not wanted)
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

## 🌊 Streamable HTTP transport (MCP compatible)
A single `POST /mcp` endpoint implementing the [MCP Streamable HTTP transport](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports). MCP methods (`initialize`, `ping`, `tools/list`, `tools/call`) are served by an embedded `mcp::Server`; plain JSON-RPC calls (`Service/Method` with positional params) use the same endpoint. Sessions travel in `Mcp-Session-Id`; an unknown session gets `404`, notifications get `202`, `DELETE` ends the session and batch requests are answered with a JSON array. Responses are `application/json` (no SSE streaming).

- Server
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
            std::make_shared<IntRpc>(), "IntRpc"));         // MCP tool "IntRpc_Add"
    server->Start(); // serves http://0.0.0.0:3200/mcp
}
```

- Client (dynamic and typed)
```cpp
auto client = jsonrpc4c::NewClient("IntRpc", "streamable-http", "localhost:3200");
int sum = client->Call<int>("Add", 1, 6); // 7

// Typed client: the class is bound at construction, no method-name strings.
auto typed = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int typedSum = typed->Call(&IntRpc::Add, 1, 6); // 7
```

- Interface client (one macro declares the interface, the stub and the schema)
```cpp
// Each method tuple is (return type, method name, ((param type, param name), ...));
// use () for a method without parameters.
JSONRPC4C_INTERFACE(IntRpc,
                    (int, Add, ((int, a), (int, b))),
                    (std::string, Greet, ((const std::string &, who))),
                    (void, Reset, ()))

auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int sum = client->Add(1, 6);             // 7, wire method "IntRpc/Add"
std::string hi = client->Greet("world"); // "Hello, world!"
client->Reset();                         // no-argument method
```
Calls use plain method syntax; argument and return types are checked at compile time, with no method-name strings and no `<int>` at the call site. The macro also registers an MCP input schema that uses the declared parameter names (`a`, `b`) instead of `arg0..argN`. This is pure preprocessor generation: no build step, no runtime reflection, C++17 only.

- Client generator (`rpcgen`, no macros)
Describe the service in JSON (`IntRpc.json`):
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
Generate the client header (the `rpcgen` executable is part of the build):
```sh
cmake --build build --target rpcgen
./build/rpcgen IntRpc.json IntRpc_client.h
```
```cpp
#include "IntRpc_client.h"

auto client = jsonrpc4c::NewClient<IntRpc>("streamable-http", "localhost:3200");
int sum = client->Add(1, 6);             // 7, wire method "IntRpc/Add"
std::string hi = client->Greet("world"); // "Hello, world!"
client->Reset();                         // no-argument method
```
The generated header contains the abstract interface, the stub picked up by `NewClient<IntRpc>`, and the MCP schema with the declared parameter names, so it behaves exactly like `JSONRPC4C_INTERFACE` without using any macro. Unknown keys, invalid identifiers and duplicate method or parameter names are rejected at generation time.

- MCP client over Streamable HTTP
```cpp
jsonrpc4c::StreamableHttpTransport transport("localhost", 3200);
jsonrpc4c::mcp::Client client(transport, {"my-client", "1.0.0"});

client.Initialize();
auto tools = client.ListTools(); // IntRpc_Add
auto result = client.CallTool("IntRpc_Add", {{"arg0", 2}, {"arg1", 3}});
```

## 🗺️ Roadmap
`jsonrpc4c` supports TCP and Streamable HTTP transports plus an MCP server/client. Service discovery and SSE streaming responses are not included yet.

## 📄 License
Source code in `jsonrpc4c` is available under the [Apache-2.0 license](/LICENSE).
