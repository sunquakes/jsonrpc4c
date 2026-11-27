// TCP client example, mirroring jsonrpc4go/examples/tcp/client.
#include <iostream>

#include <jsonrpc4c/tcp-client.h>

#include "result.h"

using namespace jsonrpc4c;

int main(int argc, char** argv) {
    std::string address = argc > 1 ? argv[1] : "127.0.0.1:3232";

    TcpClient client("IntRpc", address);

    // data sent: {"id":"1","jsonrpc":"2.0","method":"IntRpc/Add","params":[1,6]}
    // data received: {"id":"1","jsonrpc":"2.0","result":7}
    auto [sum, err] = client.Call<int>("Add", 1, 6);
    std::cout << "Add(1, 6) = " << sum << ", err: " << (err.empty() ? "none" : err) << std::endl;

    // Struct results decode into typed values.
    auto [res, err2] = client.Call<Result>("Add2", 2, 3);
    std::cout << "Add2(2, 3).sum = " << res.sum << ", err: " << (err2.empty() ? "none" : err2) << std::endl;

    // Bind a method once, call it like a plain function.
    auto add = client.Bind<int, int, int>("Add");
    auto [sum2, err3] = add(4, 5);
    std::cout << "bound Add(4, 5) = " << sum2 << ", err: " << (err3.empty() ? "none" : err3) << std::endl;

    // Batch call.
    client.BatchAppend("Add", 1, 6);
    client.BatchAppend("Add2", 2, 3);
    auto [results, batchErr] = client.BatchCall();
    for (const auto& item: results) {
        std::cout << "batch: result=" << boost::json::serialize(item.result)
                  << ", error=" << (item.error.empty() ? "none" : item.error) << std::endl;
    }
    return batchErr.empty() ? 0 : 1;
}
