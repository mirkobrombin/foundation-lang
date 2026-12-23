#include "foundation/llvm_library.h"

#define FOUNDATION_LLVM_DECLARE(result, name, parameters, arguments) extern result name parameters;
#define FOUNDATION_LLVM_VOID_DECLARE(name, parameters, arguments) extern void name parameters;
#define FOUNDATION_LLVM_ENTRY(result, name, parameters, arguments) .name = name,
#define FOUNDATION_LLVM_VOID_ENTRY(name, parameters, arguments) .name = name,

FOUNDATION_LLVM_CALLS(FOUNDATION_LLVM_DECLARE, FOUNDATION_LLVM_VOID_DECLARE)

__attribute__((visibility("default")))
const struct foundation_llvm_library foundation_llvm_library = {
    FOUNDATION_LLVM_CALLS(FOUNDATION_LLVM_ENTRY, FOUNDATION_LLVM_VOID_ENTRY)
};
