#include "foundation/runtime.h"

int32_t foundation_runtime_process_executable(fdn_string *result) {
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    return 0;
}

/* A page builds without a cache, so no file has an identity to compare later. */
bool foundation_shell_cache_path_identity(
    const fdn_string *path, fdn_string *identity, uint64_t *changed) {
    (void)path;
    (void)identity;
    (void)changed;
    return false;
}
