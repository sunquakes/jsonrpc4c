// TCP server example, mirroring jsonrpc4go/examples/tcp/server.
#include <iostream>

#include <jsonrpc4c/tcp-server.h>

#include "result.h"

using namespace jsonrpc4c;

class IntRpc {
public:
    int Add(int a, int b) {
        return a + b;
    }

    Result Add2(int a, int b) {
        return Result{a + b};
    }
};
JSONRPC4C_REGISTER(IntRpc, (Add, Add2))

int main(int argc, char** argv) {
    int port = argc > 1 ? std::stoi(argv[1]) : 3232;

    IntRpc intRpc;
    TcpServer server(port);
    server.Register("IntRpc", &intRpc);
    std::cout << "jsonrpc4c tcp server listening on " << port << std::endl;
    server.Start();
    return 0;
}
