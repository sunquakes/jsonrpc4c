# AGENTS.md

## README 双语一致性 / Bilingual README Consistency

`README.md` 包含中英文两个部分（`## Features` 等英文章节与 `## 中文` 下的对应章节）。
任何对 README 的修改都必须同时保持中英文一致：

- 新增、修改或删除任一语言的内容时，必须在另一语言中做对应变更。
- 中英文小节保持一一对应：Features/特性、Build/构建、MCP server/MCP 服务端、
  MCP client/MCP 客户端、Custom transports/自定义传输、Requirements/环境要求、
  License/许可证。
- 代码块与命令在两种语言中必须逐字节相同，不做翻译。
- 顶部语言链接（`[English](#jsonrpc4c) · [简体中文](#中文)`）与小节锚点保持有效。

`README.md` contains parallel English and Chinese sections. Every change to the
README must keep both languages in sync:

- Any addition, modification, or removal in one language must be mirrored in the
  other.
- Keep the sections one-to-one: Features/特性, Build/构建, MCP server/MCP 服务端,
  MCP client/MCP 客户端, Custom transports/自定义传输, Requirements/环境要求,
  License/许可证.
- Code blocks and commands must be byte-for-byte identical in both languages;
  never translate them.
- Keep the language links at the top (`[English](#jsonrpc4c) · [简体中文](#中文)`)
  and all section anchors valid.
