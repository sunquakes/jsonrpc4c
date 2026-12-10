cmake_minimum_required(VERSION 3.25)
project(jsonrpc4c)

set(CMAKE_CXX_STANDARD 17)

find_package(Threads REQUIRED)

add_library(jsonrpc4c)

target_sources(jsonrpc4c PRIVATE
        include/jsonrpc4c/properties.h
        include/jsonrpc4c/server.h
        include/jsonrpc4c/client.h
        include/jsonrpc4c/tcp-server.h
        include/jsonrpc4c/tcp-client.h
        include/jsonrpc4c/tcp-client-pool.h
        include/jsonrpc4c/discovery.h
        include/jsonrpc4c/string.h
        include/jsonrpc4c/base64.h
        include/jsonrpc4c/http.h
        include/jsonrpc4c/json-util.h
        include/jsonrpc4c/discovery/consul.h
        include/jsonrpc4c/discovery/nacos.h
        include/jsonrpc4c/discovery/etcd.h
        include/jsonrpc4c/sse-server.h
        src/json.cc
        src/http/http.cc
        src/discovery/consul.cc
        src/discovery/nacos.cc
        src/discovery/etcd.cc
        src/server/sse-server.cc
        src/server/tcp-server.cc
        src/client/tcp-client.cc
        src/client/tcp-client-pool.cc
        )

target_link_libraries(jsonrpc4c PUBLIC Threads::Threads)

set(jsonrpc4c_build_include_dirs
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}")
include_directories(${jsonrpc4c_build_include_dirs})

add_subdirectory(test)
