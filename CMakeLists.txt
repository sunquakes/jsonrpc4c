cmake_minimum_required(VERSION 3.25)
project(jsonrpc4c)

enable_testing()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

add_library(jsonrpc4c)

target_sources(jsonrpc4c PUBLIC
        include/jsonrpc4c/properties.h
        include/jsonrpc4c/common.h
        include/jsonrpc4c/server.h
        include/jsonrpc4c/client.h
        include/jsonrpc4c/tcp-server.h
        include/jsonrpc4c/tcp-client.h
        include/jsonrpc4c/tcp-client-pool.h
        include/jsonrpc4c/discovery.h
        include/jsonrpc4c/string.h
        src/json.cc
        src/server/tcp-server.cc
        src/client/tcp-client.cc
        src/client/tcp-client-pool.cc
        )

target_link_libraries(jsonrpc4c PUBLIC Threads::Threads)

set(jsonrpc4c_build_include_dirs
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}")
include_directories(${jsonrpc4c_build_include_dirs})

add_subdirectory(examples)
add_subdirectory(test)
