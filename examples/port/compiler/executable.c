#include "foundation/runtime.h"

int32_t foundation_runtime_process_executable(fdn_string *result) {
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    return 0;
}
