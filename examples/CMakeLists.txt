add_executable(tcp-server-example tcp/server.cc)
target_link_libraries(tcp-server-example jsonrpc4c)

add_executable(tcp-client-example tcp/client.cc)
target_link_libraries(tcp-client-example jsonrpc4c)
