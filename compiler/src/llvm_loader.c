#define _GNU_SOURCE
#include "foundation/llvm_library.h"

#include <dlfcn.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const struct foundation_llvm_library *library;
static pthread_once_t opened = PTHREAD_ONCE_INIT;

/* The library sits next to the build tree's compiler or in the installed SDK. */
static void open_library(void) {
    static const char *const places[] = {"libexec/foundation", "../libexec/foundation"};
    char path[PATH_MAX];
    const ssize_t length = readlink("/proc/self/exe", path, sizeof path - 1);
    if (length > 0) {
        path[length] = '\0';
        char *const name = strrchr(path, '/') + 1;
        const size_t left = sizeof path - (size_t)(name - path);
        for (size_t i = 0; i < sizeof places / sizeof *places; ++i) {
            const int written = snprintf(name, left, "%s/foundation-llvm.so", places[i]);
            if (written < 0 || (size_t)written >= left || access(path, F_OK) != 0) continue;
            void *const handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
            if (handle) library = dlsym(handle, "foundation_llvm_library");
            if (library) return;
            fprintf(stderr, "foundationc: cannot open the LLVM library: %s\n", dlerror());
            exit(1);
        }
    }
    fputs("foundationc: cannot find libexec/foundation/foundation-llvm.so; "
          "reinstall the SDK or use --backend forge\n", stderr);
    exit(1);
}

#define FOUNDATION_LLVM_FORWARD(result, name, parameters, arguments)                               \
    __attribute__((visibility("hidden"))) result name parameters {                                 \
        pthread_once(&opened, open_library);                                                       \
        return library->name arguments;                                                            \
    }
#define FOUNDATION_LLVM_VOID_FORWARD(name, parameters, arguments)                                  \
    __attribute__((visibility("hidden"))) void name parameters {                                   \
        pthread_once(&opened, open_library);                                                       \
        library->name arguments;                                                                   \
    }

FOUNDATION_LLVM_CALLS(FOUNDATION_LLVM_FORWARD, FOUNDATION_LLVM_VOID_FORWARD)
