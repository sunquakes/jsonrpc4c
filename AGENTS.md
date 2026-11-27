# AGENTS.md

## README 双语一致性 / Bilingual README Consistency

本仓库有两份 README：`README.md`（英文）与 `README_zh.md`（中文）。任何对其中
一份的修改都必须同步到另一份，保持一致：

- 新增、修改或删除任一语言的内容时，必须在另一语言文件中做对应变更。
- 两份文件的小节保持一一对应（顺序相同）：标题下的简介、🤖 Use as an MCP
  framework/作为 MCP 框架使用、🌊 Streamable HTTP transport (MCP compatible)/
  Streamable HTTP 传输（兼容 MCP）、🧰 Installing/安装、📖 Getting started/快速开始、
  ⚔️ Test/测试、🚀 More features/更多特性、📄 License/许可证。
- 代码块与命令在两份文件中必须逐字节相同，不做翻译。
- 两份文件顶部的语言链接保持一致：英文文件为 `English | [🇨🇳中文](README_zh.md)`，
  中文文件为 `[English](README.md) | 🇨🇳中文`。

This repository keeps two READMEs: `README.md` (English) and `README_zh.md`
(Chinese). Any change to one must be mirrored in the other:

- Any addition, modification, or removal in one language must be reflected in
  the other file.
- Keep the sections one-to-one, in the same order: the intro under the title,
  🤖 Use as an MCP framework/作为 MCP 框架使用, 🌊 Streamable HTTP transport
  (MCP compatible)/Streamable HTTP 传输（兼容 MCP）, 🧰 Installing/安装,
  📖 Getting started/快速开始, ⚔️ Test/测试, 🚀 More features/更多特性,
  📄 License/许可证.
- Code blocks and commands must be byte-for-byte identical in both files;
  never translate them.
- Both files carry matching language links at the top:
  `English | [🇨🇳中文](README_zh.md)` in the English file and
  `[English](README.md) | 🇨🇳中文` in the Chinese file.

## README 与功能一致性 / README-Feature Consistency

README 必须与当前代码实现保持一致：

- 新增、修改或删除功能、API、传输方式、协议支持、构建/测试命令时，必须在
  同一次变更中同步更新两份 README（见上一节的双语规则）。
- README 中出现的类型名、方法名、签名、命令必须与代码库中的真实定义一致
  （如 `NewServer` / `NewClient` / `Register` / `AddService` / `AddTool` /
  `Call<R>` / `mcp::Client::Initialize` 等）。
- 所有代码示例必须能通过当前代码树编译（至少 `g++ -std=c++17 -fsyntax-only`
  校验通过），不引用不存在的头文件或符号。
- 不得声称未实现的能力（例如 SSE 流式响应、resources/prompts、服务发现）；
  若某能力只是部分实现或有已知限制，必须如实说明。
- 修改完一次功能后，重新核对 README 的相关小节，再运行全量测试确认文档
  描述的命令与行为仍然成立。

The READMEs must stay consistent with the current implementation:

- When a feature, API, transport, protocol support, or build/test command is
  added, changed, or removed, update both READMEs in the same change (see the
  bilingual rule above).
- Type names, method names, signatures, and commands shown in the READMEs must
  match the real definitions in the codebase (e.g. `NewServer` / `NewClient` /
  `Register` / `AddService` / `AddTool` / `Call<R>` / `mcp::Client::Initialize`).
- Every code example must compile against the current tree (at minimum, pass
  `g++ -std=c++17 -fsyntax-only`); never reference headers or symbols that do
  not exist.
- Never advertise unimplemented capabilities (e.g. SSE streaming responses,
  resources/prompts, service discovery); if a capability is partial or has a
  known limitation, state it explicitly.
- After changing a feature, re-check the relevant README sections and run the
  full test suite to confirm the documented commands and behavior still hold.
