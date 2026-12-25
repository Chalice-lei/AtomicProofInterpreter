#ifndef APC_INTERPRETER_TRANSACTION_DATA_LOADER_H
#define APC_INTERPRETER_TRANSACTION_DATA_LOADER_H

#include <string>
#include <vector>

#include "debugger/vm/bvm_simulator.h"

namespace apc_interpreter
{

struct TransactionDataLoadOptions
{
    bool chineseMessages = true;
    bool acceptEqualsDelimiter = true;
};

bool loadTransactionDataFromFile(
    const std::string& filename,
    apc_debug::TransactionData& txData,
    std::vector<std::string>& warnings,
    std::string& errorMessage,
    const TransactionDataLoadOptions& options = {}
);

bool applyTransactionDataAssignment(
    apc_debug::TransactionData& txData,
    std::vector<std::string>& warnings,
    std::string& errorMessage,
    const std::string& rawKey,
    const std::string& rawValue,
    const std::string& sourceLabel,
    const TransactionDataLoadOptions& options = {}
);

} // namespace apc_interpreter

#endif // APC_INTERPRETER_TRANSACTION_DATA_LOADER_H
