# Contributing to jsonrpc4c

Thank you for considering contributing to jsonrpc4c! We welcome contributions from everyone, and we appreciate your efforts to make this project better.

jsonrpc4c is the C++ sibling of [jsonrpc4go](https://github.com/sunquakes/jsonrpc4go). Changes should keep the wire protocol, error codes and feature semantics aligned with the Go reference implementation unless there is a strong reason not to.

## Code of Conduct

By participating in this project, you agree to abide by our [Code of Conduct](CODE_OF_CONDUCT.md).

## How to Contribute

### Reporting Bugs
- Ensure the bug was not already reported by searching existing issues
- Use a clear and descriptive title
- Include as much relevant information possible (compiler, OS, CMake version)
- Provide a minimal reproduction case

### Suggesting Enhancements
- Use a clear and descriptive title
- Provide a step-by-step description of the suggested enhancement
- Explain why this enhancement would be useful
- If the feature exists in jsonrpc4go, link the corresponding file or release

### Pull Requests
- Fork the repository and create your branch from `development`
- Follow the existing code style (4-space indent, `snake_case_` private members)
- Write clear, descriptive commit messages (see `.trae/rules/git-commit-message.md`)
- Add tests for new functionality in `test/`
- Ensure all tests pass before submitting
- Update `README.md`, `README_ZH.md` and `CHANGELOG.md` for user-visible changes
- Submit your pull request to the `development` branch

## Development Setup

1. Clone your fork of the repository
2. Navigate to the project directory
3. Configure and build: `cmake -S . -B build && cmake --build build -j`
4. Run tests: `ctest --test-dir build --output-on-failure`
5. Try the examples: `./build/examples/tcp-server-example` and `./build/examples/tcp-client-example`

Boost dependencies (Boost.JSON, Boost.Describe, Boost.MP11) are vendored under `include/boost`; no external installation is required.

## Code Review Process

All submissions require review by project maintainers. When you submit a pull request:

1. Maintainers will review your code for correctness, style, and performance
2. Address any feedback provided during the review
3. Once approved, your changes will be merged

## Security Considerations

When contributing code, please consider:
- Validate and bound all network input (package length limits, JSON parse errors)
- Never log or propagate raw untrusted payloads beyond the protocol layer
- Keep the framing and dispatch rules compatible with jsonrpc4go
