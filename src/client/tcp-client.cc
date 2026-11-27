#include "jsonrpc4c/tcp-client.h"
#include "jsonrpc4c/tcp-client-pool.h"

using namespace jsonrpc4c;

TcpClient::TcpClient(std::string ip, int port) {
    option_ = TcpOption{"\r\n", 1024 * 1024 * 2};
    pool_ = new TcpClientPool(ip, port);
}

TcpClient::~TcpClient() {
    delete pool_;
}
