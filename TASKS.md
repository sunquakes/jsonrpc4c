# Tasks

Porting plan for jsonrpc4c, tracked against the reference implementation
[sunquakes/jsonrpc4go](https://github.com/sunquakes/jsonrpc4go).

## Done

- [x] Core JSON-RPC 2.0 envelope: request/response/error builders, standard
      error codes (`common/request.go`, `common/response.go`, `common/error.go`)
- [x] Method-name parsing (`Service/Method`, `Service.Method`, leading-separator
      tolerance) and snake_case → CamelCase service fallback (`common/server.go`)
- [x] Service registration with reflection (`server.Register(new(IntRpc))` →
      `JSONRPC4C_REGISTER` + `Server::Register(name, &obj)`)
- [x] Single + batch + notification dispatch (`Server::Handler`)
- [x] Before/after hooks (`SetBeforeFunc`, `SetAfterFunc`)
- [x] Rate limiting (`SetRateLimit(rate, burst)`, token bucket)
- [x] TCP server with EOF-delimited framing and max package length
      (`server/tcp.go` → `TcpServer`)
- [x] TCP client: `Call`, `Notify`, `BatchAppend`, `BatchCall`,
      `SetOptions` (`client/tcp.go` → `TcpClient`)
- [x] Connection pool with load-balancing, stale-connection retry and borrow
      timeout (`client/pool.go` → `TcpClientPool`)
- [x] Typed result decoding (`jsonrpc4go.Call[T]` → `TcpClient::Call<T>`)
- [x] Typed method binding (`jsonrpc4go.Bind[T]` → `TcpClient::Bind<T, Args...>`)
- [x] Struct arguments/results via Boost.Describe + Boost.JSON tag_invoke
- [x] Examples (`examples/tcp`) and GoogleTest suite
- [x] Project scaffolding mirrored from jsonrpc4go: README(+ZH), AGENTS.md,
      CHANGELOG, CONTRIBUTING, SECURITY, CODE_OF_CONDUCT, CI workflow,
      `.trae/rules`

## Open

- [ ] HTTP transport (`server/http.go`, `client/http.go`) — needs an HTTP
      server implementation or a vendored dependency
- [ ] Streamable HTTP / MCP transport (`server/streamable_http.go`) — SSE,
      `Mcp-Session-Id`, protocol-version negotiation
- [ ] Service discovery drivers: Consul, Nacos, etcd (`discovery/`) —
      `Discovery` is currently a stub
- [ ] Typed client generation (`cmd/rpcgen` equivalent) — code generator for
      compile-time-checked client stubs
- [ ] Streaming results (methods returning containers pushed value-by-value
      on streaming transports)
- [ ] TLS support for the TCP transports
- [ ] Fuzzing of the request parser (mirrors the Go `FuzzParseRequestBody` job)
- [ ] MCP conformance job in CI once the streamable-http transport lands
