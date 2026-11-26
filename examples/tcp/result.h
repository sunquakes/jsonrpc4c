#ifndef JSONRPC4C_EXAMPLE_RESULT_H
#define JSONRPC4C_EXAMPLE_RESULT_H

#include <jsonrpc4c/common.h>

struct Result {
    int sum = 0;
};
JSONRPC4C_REGISTER(Result, (sum))

#endif //JSONRPC4C_EXAMPLE_RESULT_H
