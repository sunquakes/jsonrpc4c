English | [🇨🇳中文](README_zh.md)

# jsonrpc4c

> A C++17 [JSON-RPC 2.0](https://www.jsonrpc.org/specification) implementation.
> Supports TCP server/client with a connection pool and a Streamable HTTP
> server/client (single `/mcp` endpoint), plus a tools-only
> [MCP (Model Context Protocol)](https://modelcontextprotocol.io) server and
> client over stdio and Streamable HTTP transports.

JSON-RPC 2.0 is the wire protocol that powers **[MCP (Model Context
Protocol)](https://modelcontextprotocol.io/)** — the standard interface between
LLMs and external tools / data sources. Because `jsonrpc4c` speaks this
protocol natively, it can serve both as a plain RPC stack and as the foundation
for building **MCP servers and clients** in C++, letting AI agents call your
services as first-class tools.

## 🤖 Use as an MCP framework

[Model Context Protocol (MCP)](https://modelcontextprotocol.io/) standardizes
how AI assistants discover and invoke external tools. Its message layer is
exactly JSON-RPC 2.0 — the same protocol `jsonrpc4c` is built on:

- **Expose C++ functions as MCP tools** — register a handler with `AddTool` and
  it becomes an AI-callable tool advertised through `tools/list`.
- **Reflection-based registration** — list a struct's methods with
  `JSONRPC4C_REGISTER`; every method becomes a JSON-RPC method
  (`Service/Method`) and, through `AddService`, an MCP tool named
  `Service_Method` with an `inputSchema` generated from the signature
  (parameters are `arg0..argN`; C++ cannot reflect names).
- **Typed client binding** — `NewClient<IntRpc>(...)` binds the class at
  construction; `client->Call(&IntRpc::Add, 1, 6)` resolves the wire method
  name through reflection and checks argument and result types at compile time.
- **Bidirectional role** — act as an MCP server (tools provider) or an MCP
  client (agent that calls remote tools) with the `mcp::Server` / `mcp::Client`
  APIs.
- **stdio transport out of the box** — MCP hosts (IDEs, chat clients) launch
  the server as a child process and exchange newline-delimited JSON on its
  stdin / stdout.
- **Pluggable transports** — `Transport` is a two-method interface
  (`ReadLine` / `WriteLine`), so the same server runs over sockets, pipes, or
  an in-memory loopback (used by the test suite).
- **Streamable HTTP** — a single `POST /mcp` endpoint with `Mcp-Session-Id`
  sessions, served through the jsonrpc4js-style `NewServer` / `NewClient` API.
- **Protocol support** — `initialize` (version negotiation for `2025-06-18`,
  `2025-03-26`, `2024-11-05`), `notifications/initialized`, `ping`,
  `tools/list`, `tools/call`. Notifications never get a reply; a tool that
  throws is reported as an `isError` content block instead of a protocol
  error.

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

## 🌊 Streamable HTTP transport (MCP compatible)

`StreamableHttpServer` serves everything on a single `POST /mcp` endpoint and
follows the [MCP Streamable HTTP transport](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports):

- MCP methods (`initialize`, `ping`, `tools/list`, `tools/call`) run through an
  embedded `mcp::Server`; plain JSON-RPC calls (`Service/Method` with
  positional params) run through the `Dispatcher` — both on the same endpoint.
- Batch requests (a JSON array of calls) are answered with a JSON array.
- `Mcp-Session-Id` sessions: `initialize` issues one, later MCP requests must
  carry it (unknown sessions get `404`), `DELETE /mcp` ends the session.
- Notifications are answered with `202`; unary results return `application/json`.
- The server→client SSE channel (GET) is not offered and answers `405`.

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

## 🧰 Installing

```bash
git clone https://github.com/sunquakes/jsonrpc4c
cd jsonrpc4c
cmake -S . -B build
cmake --build build -j
```

Boost.JSON / Boost.Describe and GoogleTest are vendored in the repository, so
no external dependency setup is required.

## 📖 Getting started

Register a struct once: its methods are immediately callable as JSON-RPC
(`Service/Method`, positional params) and as MCP tools (`Service_Method`,
schema generated from the signature).

- Server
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

- Client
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

- MCP client (full handshake, discovery, calls)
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

## ⚔️ Test

```bash
./build/test/jsonrpc4c_test
```

## 🚀 More features

- JSON-RPC over TCP
```cpp
jsonrpc4c::TcpServer server(3232);
server.Register(std::make_shared<IntRpc>(), "IntRpc");
server.Start(); // blocks — run it on its own thread

jsonrpc4c::TcpClient client("127.0.0.1", 3232);
int sum = client.Call<int>("IntRpc/Add", 1, 6);        // 7
std::string hi = client.Call<std::string>("IntRpc/Greet", "server");
```

- Custom package EOF when the protocol is tcp
```cpp
jsonrpc4c::TcpOption option{"\r\n", 1024 * 1024};
server.SetOption(option); // add before server.Start()
```

- Dynamic JSON-RPC client (no class binding; method by name, result type explicit)
```cpp
auto client = jsonrpc4c::NewClient("IntRpc", "streamable-http", "localhost:3200");
int sum = client->Call<int>("Add", 1, 6); // wire method "IntRpc/Add"
```

- Low-level MCP: manual tool registration with a hand-written schema (escape
  hatch when reflection is not wanted)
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

## 📄 License

Source code in `jsonrpc4c` is available under the
[Apache-2.0 license](LICENSE).
