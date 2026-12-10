add_subdirectory(googletest)

set(rpcgen_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${rpcgen_generated_dir}")

add_custom_command(
        OUTPUT "${rpcgen_generated_dir}/GeneratedRpc_client.h"
        COMMAND rpcgen "${CMAKE_CURRENT_SOURCE_DIR}/rpcgen/GeneratedRpc.json"
                "${rpcgen_generated_dir}/GeneratedRpc_client.h"
        DEPENDS rpcgen "${CMAKE_CURRENT_SOURCE_DIR}/rpcgen/GeneratedRpc.json"
        COMMENT "Generating GeneratedRpc client with rpcgen")

add_custom_target(rpcgen_test_client DEPENDS "${rpcgen_generated_dir}/GeneratedRpc_client.h")

add_executable(jsonrpc4c_test)
target_sources(jsonrpc4c_test PUBLIC
        tcp_test.cc
        boost_test.cc
        mcp_test.cc
        service_test.cc
        streamable_http_test.cc
        interface_test.cc
        rpcgen_test.cc
        )

add_dependencies(jsonrpc4c_test rpcgen_test_client)
target_include_directories(jsonrpc4c_test PRIVATE "${rpcgen_generated_dir}")

target_link_libraries(jsonrpc4c_test gtest gtest_main jsonrpc4c)

include(GoogleTest)
gtest_discover_tests(jsonrpc4c_test)
