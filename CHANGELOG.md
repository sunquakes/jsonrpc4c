# Changelog

All notable changes to this project are documented in this file.
The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [1.0.0] - 2026-11-26

First release: a C++17 port of the [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go) core, wire-compatible with the Go implementation.

### Added
- JSON-RPC 2.0 dispatch core (`Server::Handler`): single and batch requests,
  notifications, parse/invalid-request/method-not-found/invalid-params/
  internal/custom error codes identical to jsonrpc4go.
- `JSONRPC4C_REGISTER(C, Members)` reflection macro based on Boost.Describe:
  auto-binds public member functions like Go's `s.Register(new(IntRpc))` and
  generates Boost.JSON conversions for public data members.
- Manual method binding via `Server::Register(name).Method(...)` for lambdas,
  free functions and `std::function` objects.
- `TcpServer`: multi-threaded accept loop, EOF-delimited framing (default
  `\r\n`), configurable `TcpOption` package EOF and max length, graceful
  `Stop()`.
- `TcpClient`: typed `Call<T>` returning `(value, error)`, `Notify`,
  `BatchAppend`/`BatchCall`, `Bind<T, Args...>` typed method binding.
- Before/after hooks (`SetBeforeFunc`, `SetAfterFunc`) and token-bucket rate
  limiting (`SetRateLimit(rate, burst)`).
- `TcpClientPool`: idle-connection reuse, bounded borrow wait (5s), stale
  connection replacement with a single retry, round-robin client-side
  load-balancing across comma-separated addresses.
- `examples/tcp` server and client programs.
- GoogleTest suite covering dispatch, end-to-end TCP calls, batch, notify,
  hooks, rate limiting, custom EOF and load balancing.
- CI workflow (`.github/workflows/cpp.yml`): gcc/clang build + tests,
  example smoke test and a jsonrpc4go interop job.
