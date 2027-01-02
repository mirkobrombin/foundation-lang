#pragma once

#include "foundation/runtime_core.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* On Linux the compiler opens LLVM on the first call, so that work without
 * LLVM starts at once. FOUNDATION_LLVM_CALLS lists every function that crosses
 * into the library: X(result, name, parameters, arguments), and V for
 * functions without a result. */
#define FOUNDATION_LLVM_CALLS(X, V)                                                                \
    V(LLVMGetVersion, (uint32_t *major, uint32_t *minor, uint32_t *patch), (major, minor, patch))  \
    V(LLVMDisposeMessage, (char *message), (message))                                              \
    X(char *, LLVMGetDefaultTargetTriple, (void), ())                                              \
    X(char *, LLVMNormalizeTargetTriple, (const char *triple), (triple))                           \
    X(int, LLVMGetTargetFromTriple, (const char *triple, void **target, char **message),           \
      (triple, target, message))                                                                   \
    V(LLVMDisposeTargetMachine, (void *machine), (machine))                                        \
    X(void *, LLVMCreateTargetDataLayout, (void *machine), (machine))                              \
    V(LLVMDisposeTargetData, (void *layout), (layout))                                             \
    X(uint32_t, LLVMPointerSize, (void *layout), (layout))                                         \
    X(char *, LLVMCopyStringRepOfTargetData, (void *layout), (layout))                             \
    X(void *, LLVMContextCreate, (void), ())                                                       \
    V(LLVMContextDispose, (void *context), (context))                                              \
    X(void *, LLVMCreateMemoryBufferWithMemoryRangeCopy,                                           \
      (const char *data, size_t length, const char *name), (data, length, name))                   \
    X(int, LLVMParseIRInContext, (void *context, void *buffer, void **module, char **message),     \
      (context, buffer, module, message))                                                          \
    V(LLVMDisposeModule, (void *module), (module))                                                 \
    V(LLVMSetTarget, (void *module, const char *triple), (module, triple))                         \
    V(LLVMSetModuleDataLayout, (void *module, void *layout), (module, layout))                     \
    X(int, LLVMVerifyModule, (void *module, int failure, char **message),                          \
      (module, failure, message))                                                                  \
    X(void *, LLVMGetFirstFunction, (void *module), (module))                                      \
    X(void *, LLVMGetNextFunction, (void *function), (function))                                   \
    X(int, LLVMIsDeclaration, (void *global), (global))                                            \
    X(void *, LLVMCreateStringAttribute,                                                           \
      (void *context, const char *key, uint32_t key_length, const char *value,                     \
       uint32_t value_length),                                                                     \
      (context, key, key_length, value, value_length))                                             \
    V(LLVMAddAttributeAtIndex, (void *function, uint32_t index, void *marker),                     \
      (function, index, marker))                                                                   \
    X(void *, LLVMCreatePassBuilderOptions, (void), ())                                            \
    V(LLVMDisposePassBuilderOptions, (void *options), (options))                                   \
    X(void *, LLVMRunPasses, (void *module, const char *passes, void *machine, void *options),     \
      (module, passes, machine, options))                                                          \
    X(char *, LLVMGetErrorMessage, (void *error), (error))                                         \
    V(LLVMDisposeErrorMessage, (char *message), (message))                                         \
    X(int, LLVMTargetMachineEmitToMemoryBuffer,                                                    \
      (void *machine, void *module, int kind, char **message, void **buffer),                      \
      (machine, module, kind, message, buffer))                                                    \
    V(LLVMDisposeMemoryBuffer, (void *buffer), (buffer))                                           \
    X(int, LLVMWriteBitcodeToFile, (void *module, const char *output), (module, output))           \
    X(int, LLVMTargetMachineEmitToFile,                                                            \
      (void *machine, void *module, const char *path, int kind, char **message),                   \
      (machine, module, path, kind, message))                                                      \
    X(void *, foundation_llvm_module_buffer, (const fdn_string *source), (source))                 \
    V(foundation_llvm_initialize_targets, (void), ())                                              \
    X(void *, foundation_llvm_create_target_machine,                                               \
      (void *target, const uint8_t *triple, const uint8_t *cpu, const uint8_t *features,           \
       int32_t position_independent),                                                              \
      (target, triple, cpu, features, position_independent))                                       \
    X(int32_t, foundation_llvm_prepare_calls, (void *module), (module))                            \
    X(int32_t, foundation_llvm_emit_calls,                                                         \
      (void *machine, void *module, const uint8_t *path, char **message),                          \
      (machine, module, path, message))                                                            \
    X(int32_t, foundation_llvm_write_thin_modules,                                                 \
      (void *module, const uint8_t *output, bool batched, void *machine),                          \
      (module, output, batched, machine))                                                          \
    X(uint64_t, foundation_llvm_session_open, (fdn_string *diagnostic), (diagnostic))              \
    X(int32_t, foundation_llvm_session_evaluate,                                                   \
      (uint64_t handle, const fdn_string *ir, const fdn_string *entry, int32_t *value,             \
       bool *completed, fdn_string *diagnostic, const fdn_string *reusable, bool can_retire),      \
      (handle, ir, entry, value, completed, diagnostic, reusable, can_retire))                     \
    X(bool, foundation_llvm_session_replay,                                                        \
      (uint64_t handle, const fdn_string *source, int32_t *value, bool *completed),                \
      (handle, source, value, completed))                                                          \
    V(foundation_llvm_session_clear_replays, (uint64_t handle), (handle))                          \
    X(bool, foundation_llvm_session_binding_live, (uint64_t handle, const fdn_string *slot),       \
      (handle, slot))                                                                              \
    V(foundation_llvm_session_close, (uint64_t handle), (handle))                                  \
    X(int, foundation_llvm_column_width, (const char *data, size_t length), (data, length))

#define FOUNDATION_LLVM_FIELD(result, name, parameters, arguments) result(*name) parameters;
#define FOUNDATION_LLVM_VOID_FIELD(name, parameters, arguments) void(*name) parameters;

struct foundation_llvm_library {
    FOUNDATION_LLVM_CALLS(FOUNDATION_LLVM_FIELD, FOUNDATION_LLVM_VOID_FIELD)
};
