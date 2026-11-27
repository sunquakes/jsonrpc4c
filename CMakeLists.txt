cmake_minimum_required(VERSION 3.25)
project(jsonrpc4c)

set(CMAKE_CXX_STANDARD 17)

add_library(jsonrpc4c)

target_sources(jsonrpc4c PUBLIC
        include/jsonrpc4c/properties.h
        include/jsonrpc4c/server.h
        include/jsonrpc4c/client.h
        include/jsonrpc4c/tcp-server.h
        include/jsonrpc4c/tcp-client.h
        include/jsonrpc4c/tcp-client-pool.h
        include/jsonrpc4c/discovery.h
        include/jsonrpc4c/string.h
        include/jsonrpc4c/transport.h
        include/jsonrpc4c/service.h
        include/jsonrpc4c/http.h
        include/jsonrpc4c/streamable-http-server.h
        include/jsonrpc4c/streamable-http-client.h
        include/jsonrpc4c/jsonrpc4c.h
        include/jsonrpc4c/mcp-types.h
        include/jsonrpc4c/mcp-server.h
        include/jsonrpc4c/mcp-client.h
        src/server/tcp-server.cc
        src/server/streamable-http-server.cc
        src/client/tcp-client.cc
        src/client/tcp-client-pool.cc
        src/client/streamable-http-client.cc
        src/http/http.cc
        src/mcp/stdio-transport.cc
        src/mcp/mcp-server.cc
        src/mcp/mcp-client.cc
        )

set(jsonrpc4c_build_include_dirs
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}")
include_directories(${jsonrpc4c_build_include_dirs})

add_subdirectory(test)
