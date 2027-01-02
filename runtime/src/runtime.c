#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if !defined(_WIN32) && !defined(__FreeBSD__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif

#include "foundation/process_internal.h"
#include "foundation/runtime.h"
#include "bytes_internal.h"
#include "core_internal.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <locale.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#if defined(__APPLE__)
extern void arc4random_buf(void *buffer, size_t length);
#endif

_Static_assert(sizeof(uintptr_t) <= sizeof(uint64_t), "runtime handles require a 64-bit carrier");

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <wchar.h>
#include <windows.h>
#include <winioctl.h>
#include <bcrypt.h>
#if !defined(SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#if !defined(MAXIMUM_REPARSE_DATA_BUFFER_SIZE)
#define MAXIMUM_REPARSE_DATA_BUFFER_SIZE (16 * 1024)
#endif
static SRWLOCK fdn_stdout_lock = SRWLOCK_INIT;
static SRWLOCK fdn_stderr_lock = SRWLOCK_INIT;
static SRWLOCK fdn_stdin_lock = SRWLOCK_INIT;
static SRWLOCK fdn_uuid_lock = SRWLOCK_INIT;
#else
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#if defined(__linux__)
#include <linux/fs.h>
#include <sys/random.h>
#include <sys/syscall.h>
#endif
static atomic_flag fdn_uuid_lock = ATOMIC_FLAG_INIT;
#endif

static fdn_handle_count fdn_live_file_count;
static fdn_handle_count fdn_live_directory_count;

void fdn_retry_wait(uint32_t retry_index) {
    const uint32_t shift = retry_index > 10 ? 10 : retry_index;
    const uint32_t milliseconds = UINT32_C(1) << shift;
#if defined(_WIN32)
    Sleep((DWORD)milliseconds);
#else
    struct timespec delay = {(time_t)(milliseconds / 1000),
                             (long)(milliseconds % 1000) * 1000000L};
    while (nanosleep(&delay, &delay) != 0) {
        if (errno != EINTR) {
            fdn_panic_cstr("retry wait failed");
        }
    }
#endif
}

static int fdn_valid_env_name(const fdn_string *name) {
    size_t offset;
    if (name == NULL || name->data == NULL || name->length == 0) {
        return 0;
    }
    for (offset = 0; offset < name->length; ++offset) {
        if (name->data[offset] == '\0' || name->data[offset] == '=') {
            return 0;
        }
    }
    return 1;
}

static fdn_string fdn_string_copy(const char *value, size_t length) {
    fdn_string result;
    char *copy;
    if (length == 0) {
        return fdn_string_static("", 0);
    }
    copy = fdn_alloc(length);
    (void)memcpy(copy, value, length);
    result.data = copy;
    result.length = length;
    result.owned = 1;
    return result;
}

void fdn_println(fdn_string value) {
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_stdout_lock);
#else
    flockfile(stdout);
#endif
    if (value.data != NULL && value.length != 0) {
        (void)fwrite(value.data, 1, value.length, stdout);
    }
    fputc('\n', stdout);
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_stdout_lock);
#else
    funlockfile(stdout);
#endif
}

void fdn_flush_output(void) {
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_stdout_lock);
    (void)fflush(stdout);
    ReleaseSRWLockExclusive(&fdn_stdout_lock);
#else
    (void)fflush(stdout);
#endif
}

static int32_t fdn_write_standard(int error_stream, const uint8_t *data,
                                  size_t length) {
    FILE *stream = error_stream != 0 ? stderr : stdout;
    size_t offset = 0;
#if defined(_WIN32)
    SRWLOCK *lock = error_stream != 0 ? &fdn_stderr_lock : &fdn_stdout_lock;
    const DWORD identifier = error_stream != 0
                                 ? STD_ERROR_HANDLE
                                 : STD_OUTPUT_HANDLE;
    HANDLE output;
    AcquireSRWLockExclusive(lock);
    if (fflush(stream) != 0) {
        ReleaseSRWLockExclusive(lock);
        return 2;
    }
    output = GetStdHandle(identifier);
    if (output == NULL || output == INVALID_HANDLE_VALUE) {
        ReleaseSRWLockExclusive(lock);
        return 2;
    }
    while (offset < length) {
        const size_t remaining = length - offset;
        const DWORD requested = remaining > UINT32_MAX
                                    ? UINT32_MAX
                                    : (DWORD)remaining;
        DWORD written = 0;
        if (WriteFile(output, data + offset, requested, &written, NULL) == 0 ||
            written == 0) {
            ReleaseSRWLockExclusive(lock);
            return 2;
        }
        offset += (size_t)written;
    }
    ReleaseSRWLockExclusive(lock);
#else
    const int descriptor = fileno(stream);
    flockfile(stream);
    if (fflush(stream) != 0 || descriptor < 0) {
        funlockfile(stream);
        return 2;
    }
    while (offset < length) {
        const size_t remaining = length - offset;
        const size_t requested = remaining > (size_t)INT_MAX
                                     ? (size_t)INT_MAX
                                     : remaining;
        const ssize_t written = write(descriptor, data + offset, requested);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            funlockfile(stream);
            return 2;
        }
        if (written == 0) {
            funlockfile(stream);
            return 2;
        }
        offset += (size_t)written;
    }
    funlockfile(stream);
#endif
    return 0;
}

int32_t foundation_runtime_io_write_stdout_text(const fdn_string *value) {
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        return 1;
    }
    return fdn_write_standard(0, (const uint8_t *)value->data, value->length);
}

int32_t foundation_runtime_io_write_stderr_text(const fdn_string *value) {
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        return 1;
    }
    return fdn_write_standard(1, (const uint8_t *)value->data, value->length);
}

int32_t foundation_runtime_io_write_stdout_bytes(uint64_t handle) {
    const uint8_t *data;
    size_t length;
    if (fdn_bytes_view(handle, &data, &length) != 0) {
        return 1;
    }
    return fdn_write_standard(0, data, length);
}

int32_t foundation_runtime_io_write_stderr_bytes(uint64_t handle) {
    const uint8_t *data;
    size_t length;
    if (fdn_bytes_view(handle, &data, &length) != 0) {
        return 1;
    }
    return fdn_write_standard(1, data, length);
}

/* Whether a signal ended the read, which then goes on. The read may be on the thread that gets the
   signals of the process. */
static bool fdn_stdin_interrupted(void) {
#if defined(_WIN32)
    return false;
#else
    if (ferror(stdin) == 0 || errno != EINTR) return false;
    clearerr(stdin);
    return true;
#endif
}

int32_t foundation_runtime_io_read_stdin_line(fdn_string *result, bool *eof) {
    char *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    int value;
    if (result == NULL || eof == NULL) {
        return 1;
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    *eof = false;
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_stdin_lock);
#else
    flockfile(stdin);
#endif
    for (;;) {
        value = fgetc(stdin);
        if (value == EOF && fdn_stdin_interrupted()) continue;
        if (value == EOF || value == '\n') break;
        if (length == 1048576) {
            fdn_dealloc(data);
#if defined(_WIN32)
            ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
            funlockfile(stdin);
#endif
            return 4;
        }
        if (length == capacity) {
            const size_t next_capacity = capacity == 0 ? 128 : capacity * 2;
            char *grown = fdn_alloc(next_capacity);
            if (length != 0) {
                memcpy(grown, data, length);
            }
            fdn_dealloc(data);
            data = grown;
            capacity = next_capacity;
        }
        data[length++] = (char)value;
    }
    if (value == EOF && ferror(stdin) != 0) {
        fdn_dealloc(data);
#if defined(_WIN32)
        ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
        funlockfile(stdin);
#endif
        return 2;
    }
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
    funlockfile(stdin);
#endif
    if (value == EOF && length == 0) {
        fdn_dealloc(data);
        *eof = true;
        return 0;
    }
    if (length != 0 && data[length - 1] == '\r') {
        length--;
    }
    if (!fdn_utf8_valid(data, length)) {
        fdn_dealloc(data);
        return 3;
    }
    result->data = data;
    result->length = length;
    result->owned = data != NULL ? 1 : 0;
    return 0;
}

int32_t foundation_runtime_io_read_stdin_bytes(uint64_t limit, uint64_t *result) {
    uint8_t *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    if (result == NULL || limit > (uint64_t)SIZE_MAX) {
        return 1;
    }
    *result = 0;
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_stdin_lock);
    (void)_setmode(_fileno(stdin), _O_BINARY);
#else
    flockfile(stdin);
#endif
    while (length < (size_t)limit) {
        size_t chunk = (size_t)limit - length;
        size_t received;
        if (chunk > 65536) {
            chunk = 65536;
        }
        if (length + chunk > capacity) {
            const size_t next_capacity = length + chunk;
            uint8_t *grown = fdn_alloc(next_capacity);
            if (length != 0) {
                memcpy(grown, data, length);
            }
            fdn_dealloc(data);
            data = grown;
            capacity = next_capacity;
        }
        received = fread(data + length, 1, chunk, stdin);
        length += received;
        if (received != chunk) {
            break;
        }
    }
    if (length < (size_t)limit && ferror(stdin) != 0) {
        clearerr(stdin);
#if defined(_WIN32)
        ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
        funlockfile(stdin);
#endif
        fdn_dealloc(data);
        return 2;
    }
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
    funlockfile(stdin);
#endif
    if (fdn_bytes_adopt(data, length, capacity, result) != 0) {
        fdn_dealloc(data);
        return 2;
    }
    return 0;
}

int32_t foundation_runtime_io_read_stdin_text(uint64_t limit, fdn_string *result) {
    char *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    size_t count;
    if (result == NULL) {
        return 1;
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_stdin_lock);
#else
    flockfile(stdin);
#endif
    for (;;) {
        if (length == capacity) {
            const size_t next_capacity = capacity == 0 ? 4096 : capacity * 2;
            char *grown = fdn_alloc(next_capacity);
            if (length != 0) {
                memcpy(grown, data, length);
            }
            fdn_dealloc(data);
            data = grown;
            capacity = next_capacity;
        }
        count = fread(data + length, 1, capacity - length, stdin);
        const bool interrupted = count != capacity - length && fdn_stdin_interrupted();
        length += count;
        if ((uint64_t)length > limit) {
            fdn_dealloc(data);
#if defined(_WIN32)
            ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
            funlockfile(stdin);
#endif
            return 4;
        }
        if (count == 0 && !interrupted) {
            break;
        }
    }
    const int failed = ferror(stdin) != 0;
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_stdin_lock);
#else
    funlockfile(stdin);
#endif
    if (failed) {
        fdn_dealloc(data);
        return 2;
    }
    if (!fdn_utf8_valid(data, length)) {
        fdn_dealloc(data);
        return 3;
    }
    if (length == 0) {
        fdn_dealloc(data);
        return 0;
    }
    result->data = data;
    result->length = length;
    result->owned = 1;
    return 0;
}

void fdn_abi_println(const fdn_string *value) { fdn_println(*value); }

void fdn_text_println(const fdn_text *value) { fdn_println(fdn_text_lend(value)); }

int32_t fdn_bytes_adopt(uint8_t *data, size_t length, size_t capacity,
                        uint64_t *result) {
    fdn_bytes *value;
    if (result == NULL || length > capacity || (data == NULL && capacity != 0)) {
        return 1;
    }
    value = fdn_alloc(sizeof(*value));
    value->data = data;
    value->length = length;
    value->capacity = capacity;
    value->inline_data = false;
    *result = (uint64_t)(uintptr_t)value;
    return 0;
}

uint64_t foundation_runtime_bytes_take_raw(uint8_t *source, uint64_t length, uint64_t room) {
    uint64_t handle = 0;
    if (room > (uint64_t)SIZE_MAX ||
        fdn_bytes_adopt(source, (size_t)length, (size_t)room, &handle) != 0) {
        fdn_panic_cstr("invalid byte memory");
    }
    return handle;
}

int32_t fdn_bytes_view(uint64_t handle, const uint8_t **data, size_t *length) {
    const fdn_bytes *value = (const fdn_bytes *)(uintptr_t)handle;
    if (value == NULL || data == NULL || length == NULL) {
        return 1;
    }
    *data = value->data;
    *length = value->length;
    return 0;
}

int32_t foundation_runtime_env_read(const fdn_string *name, fdn_string *value) {
    if (value == NULL) {
        fdn_panic_cstr("environment output is null");
    }
    fdn_string_drop(value);
    *value = fdn_string_static("", 0);
    if (!fdn_valid_env_name(name) || !fdn_utf8_valid(name->data, name->length)) {
        return 2;
    }

#if defined(_WIN32)
    {
        wchar_t *wide_name;
        wchar_t *wide_value;
        char *utf8_value;
        int wide_name_length;
        DWORD required;
        DWORD copied;
        int utf8_length;

        if (name->length > (size_t)INT_MAX) {
            return 2;
        }
        wide_name_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name->data,
                                                (int)name->length, NULL, 0);
        if (wide_name_length == 0) {
            return 2;
        }
        wide_name = fdn_alloc(((size_t)wide_name_length + 1) * sizeof(*wide_name));
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name->data, (int)name->length,
                                wide_name, wide_name_length) != wide_name_length) {
            fdn_dealloc(wide_name);
            return 2;
        }
        wide_name[wide_name_length] = L'\0';

        SetLastError(ERROR_SUCCESS);
        required = GetEnvironmentVariableW(wide_name, NULL, 0);
        if (required == 0) {
            const DWORD error = GetLastError();
            fdn_dealloc(wide_name);
            return error == ERROR_ENVVAR_NOT_FOUND ? 0 : error == ERROR_SUCCESS ? 1 : 4;
        }
        wide_value = fdn_alloc((size_t)required * sizeof(*wide_value));
        copied = GetEnvironmentVariableW(wide_name, wide_value, required);
        fdn_dealloc(wide_name);
        if (copied == 0 || copied >= required || copied > (DWORD)INT_MAX) {
            fdn_dealloc(wide_value);
            return 4;
        }
        utf8_length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_value, (int)copied,
                                          NULL, 0, NULL, NULL);
        if (utf8_length == 0) {
            fdn_dealloc(wide_value);
            return 3;
        }
        utf8_value = fdn_alloc((size_t)utf8_length);
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_value, (int)copied,
                                utf8_value, utf8_length, NULL, NULL) != utf8_length) {
            fdn_dealloc(utf8_value);
            fdn_dealloc(wide_value);
            return 3;
        }
        fdn_dealloc(wide_value);
        value->data = utf8_value;
        value->length = (size_t)utf8_length;
        value->owned = 1;
        return 1;
    }
#else
    {
        char *native_name;
        const char *native_value;
        size_t length;
        if (name->length == SIZE_MAX) {
            return 2;
        }
        native_name = fdn_alloc(name->length + 1);
        (void)memcpy(native_name, name->data, name->length);
        native_name[name->length] = '\0';
        native_value = getenv(native_name);
        fdn_dealloc(native_name);
        if (native_value == NULL) {
            return 0;
        }
        length = strlen(native_value);
        if (!fdn_utf8_valid(native_value, length)) {
            return 3;
        }
        *value = fdn_string_copy(native_value, length);
        return 1;
    }
#endif
}

#if defined(_WIN32)
static wchar_t *fdn_env_wide(const fdn_string *text) {
    const int size = text->length == 0 ? 0 :
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text->data,
                            (int)text->length, NULL, 0);
    if (size == 0 && text->length != 0) {
        return NULL;
    }
    wchar_t *wide = fdn_alloc(((size_t)size + 1) * sizeof(*wide));
    if (size != 0 &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text->data,
                            (int)text->length, wide, size) != size) {
        fdn_dealloc(wide);
        return NULL;
    }
    wide[size] = L'\0';
    return wide;
}
#endif

int32_t foundation_runtime_env_set(const fdn_string *name, const fdn_string *value) {
    if (!fdn_valid_env_name(name) || name->length > (size_t)INT_MAX ||
        !fdn_utf8_valid(name->data, name->length)) {
        return 2;
    }
    if (value == NULL || value->length > (size_t)INT_MAX ||
        (value->length != 0 && value->data == NULL) ||
        (value->length != 0 && memchr(value->data, '\0', value->length) != NULL) ||
        !fdn_utf8_valid(value->data, value->length)) {
        return 3;
    }
#if defined(_WIN32)
    wchar_t *native_name = fdn_env_wide(name);
    wchar_t *native_value = fdn_env_wide(value);
    const bool success = native_name != NULL && native_value != NULL &&
        SetEnvironmentVariableW(native_name, native_value);
    fdn_dealloc(native_name);
    fdn_dealloc(native_value);
#else
    char *native_name = fdn_alloc(name->length + 1);
    char *native_value = fdn_alloc(value->length + 1);
    (void)memcpy(native_name, name->data, name->length);
    if (value->length != 0) {
        (void)memcpy(native_value, value->data, value->length);
    }
    native_name[name->length] = '\0';
    native_value[value->length] = '\0';
    const bool success = setenv(native_name, native_value, 1) == 0;
    fdn_dealloc(native_name);
    fdn_dealloc(native_value);
#endif
    return success ? 0 : 4;
}

int32_t foundation_runtime_shell_unset_env(const fdn_string *name) {
    if (!fdn_valid_env_name(name) || name->length > (size_t)INT_MAX ||
        !fdn_utf8_valid(name->data, name->length)) {
        return 2;
    }
#if defined(_WIN32)
    wchar_t *native = fdn_env_wide(name);
    if (native == NULL) return 4;
    const bool success = SetEnvironmentVariableW(native, NULL) ||
        GetLastError() == ERROR_ENVVAR_NOT_FOUND;
#else
    char *native = fdn_alloc(name->length + 1);
    memcpy(native, name->data, name->length);
    native[name->length] = '\0';
    const bool success = unsetenv(native) == 0;
#endif
    fdn_dealloc(native);
    return success ? 0 : 4;
}

static const char *fdn_system_architecture(void) {
#if defined(_M_X64) || defined(__x86_64__)
    return "amd64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "arm64";
#elif defined(_M_IX86) || defined(__i386__)
    return "386";
#elif defined(_M_ARM) || defined(__arm__)
    return "arm";
#elif defined(__riscv) && __riscv_xlen == 64
    return "riscv64";
#else
    return NULL;
#endif
}

void foundation_runtime_system_architecture(fdn_string *architecture) {
    const char *value;
    if (architecture == NULL) {
        fdn_panic_cstr("system architecture output is null");
    }
    value = fdn_system_architecture();
    fdn_string_drop(architecture);
    *architecture = value == NULL ? fdn_string_static("", 0)
                                  : fdn_string_static(value, strlen(value));
}

int32_t foundation_runtime_system_info(fdn_string *hostname,
                                       fdn_string *architecture,
                                       uint64_t *logical_cpus) {
    const char *architecture_value;
    uint64_t cpu_count;
    if (hostname == NULL || architecture == NULL || logical_cpus == NULL) {
        fdn_panic_cstr("system info output is null");
    }
    fdn_string_drop(hostname);
    fdn_string_drop(architecture);
    *hostname = fdn_string_static("", 0);
    *architecture = fdn_string_static("", 0);
    *logical_cpus = 0;
    architecture_value = fdn_system_architecture();
    if (architecture_value == NULL) {
        return 1;
    }
#if defined(_WIN32)
    {
        wchar_t wide_hostname[MAX_COMPUTERNAME_LENGTH + 1];
        DWORD wide_length = MAX_COMPUTERNAME_LENGTH + 1;
        DWORD native_cpu_count = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        int utf8_length;
        char *utf8_hostname;
        if (native_cpu_count == 0 ||
            !GetComputerNameW(wide_hostname, &wide_length) ||
            wide_length > (DWORD)INT_MAX) {
            return 1;
        }
        cpu_count = (uint64_t)native_cpu_count;
        utf8_length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                          wide_hostname, (int)wide_length,
                                          NULL, 0, NULL, NULL);
        if (utf8_length <= 0) {
            return 2;
        }
        utf8_hostname = fdn_alloc((size_t)utf8_length);
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_hostname,
                                (int)wide_length, utf8_hostname, utf8_length,
                                NULL, NULL) != utf8_length) {
            fdn_dealloc(utf8_hostname);
            return 2;
        }
        hostname->data = utf8_hostname;
        hostname->length = (size_t)utf8_length;
        hostname->owned = 1;
    }
#else
    {
        char native_hostname[256] = {0};
        long native_cpu_count = sysconf(_SC_NPROCESSORS_ONLN);
        size_t hostname_length;
        if (native_cpu_count <= 0 ||
            gethostname(native_hostname, sizeof(native_hostname) - 1) != 0) {
            return 1;
        }
        cpu_count = (uint64_t)native_cpu_count;
        hostname_length = strlen(native_hostname);
        if (!fdn_utf8_valid(native_hostname, hostname_length)) {
            return 2;
        }
        *hostname = foundation_runtime_string_copy(
            &(fdn_string){native_hostname, hostname_length, 0});
    }
#endif
    *architecture = foundation_runtime_string_copy(
        &(fdn_string){architecture_value, strlen(architecture_value), 0});
    *logical_cpus = cpu_count;
    return 0;
}

typedef struct fdn_guard_roles {
    fdn_string *values;
    size_t length;
    size_t capacity;
    size_t limit;
} fdn_guard_roles;

typedef struct fdn_guard_relationship {
    fdn_string identity;
    fdn_string role;
} fdn_guard_relationship;

typedef struct fdn_guard_relationships {
    fdn_guard_relationship *values;
    size_t length;
    size_t capacity;
    size_t limit;
} fdn_guard_relationships;

static bool fdn_guard_text_equal(const fdn_string *left, const fdn_string *right) {
    return left != NULL && right != NULL && left->length == right->length &&
           (left->length == 0 || memcmp(left->data, right->data, left->length) == 0);
}

static bool fdn_guard_text_valid(const fdn_string *value) {
    return value != NULL && value->length != 0 && value->data != NULL &&
           fdn_utf8_valid(value->data, value->length);
}

static bool fdn_guard_reserve(void **values, size_t element_size, size_t used,
                              size_t *capacity, size_t required, size_t limit) {
    size_t next;
    void *replacement;

    if (required <= *capacity) {
        return true;
    }
    if (required > limit || element_size == 0) {
        return false;
    }
    next = *capacity == 0 ? 4 : *capacity;
    while (next < required) {
        if (next > limit / 2) {
            next = limit;
            break;
        }
        next *= 2;
    }
    if (next > limit) {
        next = limit;
    }
    if (next < required || next > SIZE_MAX / element_size) {
        return false;
    }
    replacement = fdn_alloc(next * element_size);
    if (*values != NULL) {
        (void)memcpy(replacement, *values, used * element_size);
        fdn_dealloc(*values);
    }
    *values = replacement;
    *capacity = next;
    return true;
}

static fdn_guard_roles *fdn_guard_roles_create(size_t limit) {
    fdn_guard_roles *roles = fdn_alloc(sizeof(*roles));
    roles->values = NULL;
    roles->length = 0;
    roles->capacity = 0;
    roles->limit = limit;
    return roles;
}

static int32_t fdn_guard_roles_add(fdn_guard_roles *roles, const fdn_string *role) {
    size_t index;

    if (roles == NULL) {
        return 4;
    }
    if (!fdn_guard_text_valid(role)) {
        return 2;
    }
    for (index = 0; index < roles->length; ++index) {
        if (fdn_guard_text_equal(&roles->values[index], role)) {
            return 1;
        }
    }
    if (roles->length == roles->limit ||
        !fdn_guard_reserve((void **)&roles->values, sizeof(*roles->values), roles->length,
                           &roles->capacity, roles->length + 1, roles->limit)) {
        return 3;
    }
    roles->values[roles->length++] = foundation_runtime_string_copy(role);
    return 0;
}

int32_t foundation_runtime_guard_roles_open(uint64_t limit, uint64_t *result) {
    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (limit == 0 || limit > UINT64_C(65536) || limit > (uint64_t)SIZE_MAX) {
        return 1;
    }
    *result = (uint64_t)(uintptr_t)fdn_guard_roles_create((size_t)limit);
    return 0;
}

int32_t foundation_runtime_guard_roles_add(uint64_t handle, const fdn_string *role) {
    return fdn_guard_roles_add((fdn_guard_roles *)(uintptr_t)handle, role);
}

bool foundation_runtime_guard_roles_has(uint64_t handle, const fdn_string *role) {
    const fdn_guard_roles *roles = (const fdn_guard_roles *)(uintptr_t)handle;
    size_t index;

    if (roles == NULL || !fdn_guard_text_valid(role)) {
        return false;
    }
    for (index = 0; index < roles->length; ++index) {
        if (fdn_guard_text_equal(&roles->values[index], role)) {
            return true;
        }
    }
    return false;
}

int32_t foundation_runtime_guard_roles_count(uint64_t handle, uint64_t *result) {
    const fdn_guard_roles *roles = (const fdn_guard_roles *)(uintptr_t)handle;
    if (roles == NULL || result == NULL) {
        return 1;
    }
    *result = (uint64_t)roles->length;
    return 0;
}

int32_t foundation_runtime_guard_roles_at(uint64_t handle, uint64_t index,
                                          fdn_string *result) {
    const fdn_guard_roles *roles = (const fdn_guard_roles *)(uintptr_t)handle;
    if (roles == NULL || result == NULL) {
        return 1;
    }
    if (index >= roles->length) {
        return 2;
    }
    fdn_string_drop(result);
    *result = foundation_runtime_string_copy(&roles->values[(size_t)index]);
    return 0;
}

void foundation_runtime_guard_roles_close(uint64_t *handle) {
    fdn_guard_roles *roles;
    size_t index;

    if (handle == NULL || *handle == 0) {
        return;
    }
    roles = (fdn_guard_roles *)(uintptr_t)*handle;
    *handle = 0;
    for (index = 0; index < roles->length; ++index) {
        fdn_string_drop(&roles->values[index]);
    }
    fdn_dealloc(roles->values);
    fdn_dealloc(roles);
}

int32_t foundation_runtime_guard_relationships_open(uint64_t limit, uint64_t *result) {
    fdn_guard_relationships *relationships;

    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (limit == 0 || limit > UINT64_C(65536) || limit > (uint64_t)SIZE_MAX) {
        return 1;
    }
    relationships = fdn_alloc(sizeof(*relationships));
    relationships->values = NULL;
    relationships->length = 0;
    relationships->capacity = 0;
    relationships->limit = (size_t)limit;
    *result = (uint64_t)(uintptr_t)relationships;
    return 0;
}

int32_t foundation_runtime_guard_relationships_add(uint64_t handle,
                                                   const fdn_string *identity,
                                                   const fdn_string *role) {
    fdn_guard_relationships *relationships =
        (fdn_guard_relationships *)(uintptr_t)handle;
    size_t index;

    if (relationships == NULL) {
        return 4;
    }
    if (!fdn_guard_text_valid(identity) || !fdn_guard_text_valid(role)) {
        return 2;
    }
    for (index = 0; index < relationships->length; ++index) {
        if (fdn_guard_text_equal(&relationships->values[index].identity, identity) &&
            fdn_guard_text_equal(&relationships->values[index].role, role)) {
            return 1;
        }
    }
    if (relationships->length == relationships->limit ||
        !fdn_guard_reserve((void **)&relationships->values,
                           sizeof(*relationships->values), relationships->length,
                           &relationships->capacity, relationships->length + 1,
                           relationships->limit)) {
        return 3;
    }
    relationships->values[relationships->length].identity =
        foundation_runtime_string_copy(identity);
    relationships->values[relationships->length].role =
        foundation_runtime_string_copy(role);
    relationships->length += 1;
    return 0;
}

int32_t foundation_runtime_guard_relationships_roles(uint64_t handle,
                                                     const fdn_string *identity,
                                                     uint64_t *result) {
    const fdn_guard_relationships *relationships =
        (const fdn_guard_relationships *)(uintptr_t)handle;
    fdn_guard_roles *roles;
    size_t index;

    if (result == NULL) {
        return 1;
    }
    *result = 0;
    if (relationships == NULL || !fdn_guard_text_valid(identity)) {
        return 1;
    }
    roles = fdn_guard_roles_create((size_t)UINT64_C(65536));
    for (index = 0; index < relationships->length; ++index) {
        if (fdn_guard_text_equal(&relationships->values[index].identity, identity)) {
            const int32_t status =
                fdn_guard_roles_add(roles, &relationships->values[index].role);
            if (status != 0 && status != 1) {
                uint64_t role_handle = (uint64_t)(uintptr_t)roles;
                foundation_runtime_guard_roles_close(&role_handle);
                return 1;
            }
        }
    }
    *result = (uint64_t)(uintptr_t)roles;
    return 0;
}

void foundation_runtime_guard_relationships_close(uint64_t *handle) {
    fdn_guard_relationships *relationships;
    size_t index;

    if (handle == NULL || *handle == 0) {
        return;
    }
    relationships = (fdn_guard_relationships *)(uintptr_t)*handle;
    *handle = 0;
    for (index = 0; index < relationships->length; ++index) {
        fdn_string_drop(&relationships->values[index].identity);
        fdn_string_drop(&relationships->values[index].role);
    }
    fdn_dealloc(relationships->values);
    fdn_dealloc(relationships);
}

static fdn_string fdn_format_result(const char *type_name, char *buffer, size_t capacity,
                                    int length) {
    if (length < 0 || (size_t)length >= capacity) {
        char message[64];
        const int message_length =
            snprintf(message, sizeof(message), "%s formatting failed", type_name);
        if (message_length < 0 || (size_t)message_length >= sizeof(message)) {
            fdn_panic_cstr("scalar formatting failed");
        }
        fdn_panic_cstr(message);
    }
    return foundation_runtime_string_copy(&(fdn_string){buffer, (size_t)length, 0});
}

static int fdn_normalize_decimal_point(char *buffer, size_t capacity, int length) {
    const struct lconv *locale = localeconv();
    const char *point = locale == NULL ? NULL : locale->decimal_point;
    if (point == NULL || point[0] == '\0' || strcmp(point, ".") == 0) {
        return length;
    }
    char *position = strstr(buffer, point);
    if (position == NULL) {
        return length;
    }
    const size_t point_length = strlen(point);
    const size_t prefix_length = (size_t)(position - buffer);
    const size_t suffix_length = (size_t)length - prefix_length - point_length;
    if (prefix_length + 1 + suffix_length >= capacity) {
        fdn_panic_cstr("floating-point formatting failed");
    }
    position[0] = '.';
    memmove(position + 1, position + point_length, suffix_length + 1);
    return (int)(prefix_length + 1 + suffix_length);
}

#if defined(__SIZEOF_INT128__)
#define FDN_EXACT_DECIMALS 19U

__extension__ typedef unsigned __int128 fdn_decimal_wide;

static const uint64_t fdn_decimal_powers[FDN_EXACT_DECIMALS + 1U] = {
    UINT64_C(1), UINT64_C(10), UINT64_C(100), UINT64_C(1000), UINT64_C(10000), UINT64_C(100000),
    UINT64_C(1000000), UINT64_C(10000000), UINT64_C(100000000), UINT64_C(1000000000),
    UINT64_C(10000000000), UINT64_C(100000000000), UINT64_C(1000000000000),
    UINT64_C(10000000000000), UINT64_C(100000000000000), UINT64_C(1000000000000000),
    UINT64_C(10000000000000000), UINT64_C(100000000000000000), UINT64_C(1000000000000000000),
    UINT64_C(10000000000000000000)};

/* A number apart in its whole part and the 64 bits behind the point, or false where it has others. */
static bool fdn_decimal_split(double value, uint64_t *whole, uint64_t *part) {
    uint64_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    const unsigned int power = (unsigned int)(bits >> 52U) & 0x7ffU;
    uint64_t digits = bits & UINT64_C(0xfffffffffffff);
    *whole = 0;
    *part = 0;
    if (power == 0) return digits == 0;
    digits |= UINT64_C(1) << 52U;
    if (power >= 1075U) {
        if (power > 1085U) return false;
        *whole = digits << (power - 1075U);
        return true;
    }
    const unsigned int below = 1075U - power;
    if (below > 64U) return false;
    if (below < 53U) *whole = digits >> below;
    *part = below == 64U ? digits : digits << (64U - below);
    return true;
}

/* Rounds what is behind the point to some decimals, to the even one when both are as near. */
static uint64_t fdn_decimal_round(uint64_t *whole, uint64_t part, unsigned int decimals) {
    const uint64_t power = fdn_decimal_powers[decimals];
    const fdn_decimal_wide scaled = (fdn_decimal_wide)part * power;
    const uint64_t rest = (uint64_t)scaled;
    uint64_t digits = (uint64_t)(scaled >> 64U);
    const uint64_t half = UINT64_C(1) << 63U;
    const uint64_t last = decimals == 0 ? *whole : digits;
    if (rest > half || (rest == half && (last & 1U) != 0)) digits += 1;
    if (digits == power) {
        digits = 0;
        *whole += 1;
    }
    return digits;
}

static unsigned int fdn_decimal_count(uint64_t value) {
    unsigned int count = 1;
    while (count <= FDN_EXACT_DECIMALS && value >= fdn_decimal_powers[count]) ++count;
    return count;
}

static int fdn_decimal_write(char *buffer, bool negative, uint64_t whole, uint64_t digits,
                             unsigned int decimals) {
    int length = 0;
    if (negative) buffer[length++] = '-';
    const unsigned int count = fdn_decimal_count(whole);
    for (unsigned int place = count; place > 0; --place) {
        buffer[length + (int)place - 1] = (char)('0' + whole % 10U);
        whole /= 10U;
    }
    length += (int)count;
    if (decimals != 0) {
        buffer[length++] = '.';
        for (unsigned int place = decimals; place > 0; --place) {
            buffer[length + (int)place - 1] = (char)('0' + digits % 10U);
            digits /= 10U;
        }
        length += (int)decimals;
    }
    buffer[length] = '\0';
    return length;
}

/* Rounds a number to some digits as "%.*g" does. The digits behind the point end before their
   zeros. It leaves numbers alone that need an exponent or more bits. */
static bool fdn_decimal_general(double value, unsigned int precision, uint64_t *whole,
                                uint64_t *digits, unsigned int *decimals) {
    uint64_t part;
    if (!fdn_decimal_split(value, whole, &part)) return false;
    *digits = 0;
    *decimals = 0;
    unsigned int before = 0;
    if (*whole != 0) {
        const unsigned int count = fdn_decimal_count(*whole);
        if (count > precision) return false;
        if (part == 0) return true;
        *decimals = precision - count;
    } else {
        if (part == 0) return true;
        while (before < 4U &&
               (uint64_t)(((fdn_decimal_wide)part * fdn_decimal_powers[before + 1U]) >> 64U) == 0) {
            ++before;
        }
        if (before == 4U || precision + before > FDN_EXACT_DECIMALS) return false;
        *decimals = precision + before;
    }
    *digits = fdn_decimal_round(whole, part, *decimals);
    if (*decimals == 0 && precision <= FDN_EXACT_DECIMALS &&
        *whole >= fdn_decimal_powers[precision]) {
        return false;
    }
    if (*digits == 0) {
        *decimals = 0;
        return true;
    }
    while (*digits % 10000U == 0) {
        *digits /= 10000U;
        *decimals -= 4U;
    }
    while (*digits % 10U == 0) {
        *digits /= 10U;
        *decimals -= 1U;
    }
    return true;
}
#endif

/* Writes a finite number with some significant digits. */
static int fdn_write_general(char *buffer, size_t capacity, unsigned int precision, double value) {
#if defined(__SIZEOF_INT128__)
    uint64_t whole;
    uint64_t digits;
    unsigned int decimals;
    if (precision == 0) precision = 1;
    if (fdn_decimal_general(value, precision, &whole, &digits, &decimals)) {
        return fdn_decimal_write(buffer, signbit(value) != 0, whole, digits, decimals);
    }
#endif
    const int length = snprintf(buffer, capacity, "%.*g", (int)precision, value);
    if (length < 0 || (size_t)length >= capacity) return length;
    return fdn_normalize_decimal_point(buffer, capacity, length);
}

fdn_string foundation_runtime_format_f32(float value) {
    if (isnan(value)) {
        return foundation_runtime_string_copy(&(fdn_string){"NaN", 3, 0});
    }
    if (isinf(value)) {
        const char *text = signbit(value) ? "-Infinity" : "Infinity";
        return foundation_runtime_string_copy(
            &(fdn_string){text, signbit(value) ? (size_t)9 : (size_t)8, 0});
    }
    char buffer[32];
    const int length = fdn_write_general(buffer, sizeof(buffer), 9, (double)value);
    return fdn_format_result("f32", buffer, sizeof(buffer), length);
}

bool foundation_runtime_json_write_real(uint64_t handle, uint8_t before, double value,
                                        uint32_t digits) {
    if (!isfinite(value)) return false;
    char *to = foundation_runtime_string_builder_room(handle, 40);
    *to = (char)before;
    to += before != 0;
    const int length = fdn_write_general(to, 32, digits, value);
    if (length < 0 || length >= 32) fdn_panic_cstr("f64 formatting failed");
    foundation_runtime_string_builder_take(handle, (size_t)length + (before != 0));
    return true;
}

static fdn_string fdn_format_special(double value) {
    if (isnan(value)) {
        return foundation_runtime_string_copy(&(fdn_string){"NaN", 3, 0});
    }
    const char *text = signbit(value) ? "-Infinity" : "Infinity";
    return foundation_runtime_string_copy(
        &(fdn_string){text, signbit(value) ? (size_t)9 : (size_t)8, 0});
}

fdn_string foundation_runtime_format_f64(double value) {
    if (!isfinite(value)) {
        return fdn_format_special(value);
    }
    char buffer[32];
    const int length = fdn_write_general(buffer, sizeof(buffer), 17, value);
    return fdn_format_result("f64", buffer, sizeof(buffer), length);
}

fdn_string foundation_runtime_format_f64_fixed(double value, uint32_t decimals) {
    if (!isfinite(value)) {
        return fdn_format_special(value);
    }
    /* The largest value has 309 digits before the point. */
    char buffer[448];
#if defined(__SIZEOF_INT128__)
    uint64_t whole;
    uint64_t part;
    if (decimals <= FDN_EXACT_DECIMALS && fdn_decimal_split(value, &whole, &part)) {
        const uint64_t digits = fdn_decimal_round(&whole, part, decimals);
        const int written =
            fdn_decimal_write(buffer, signbit(value) != 0, whole, digits, decimals);
        return fdn_format_result("f64", buffer, sizeof(buffer), written);
    }
#endif
    const int precision = decimals > UINT32_C(100) ? 100 : (int)decimals;
    int length = snprintf(buffer, sizeof(buffer), "%.*f", precision, value);
    if (length >= 0 && (size_t)length < sizeof(buffer)) {
        length = fdn_normalize_decimal_point(buffer, sizeof(buffer), length);
    }
    return fdn_format_result("f64", buffer, sizeof(buffer), length);
}

fdn_string foundation_runtime_format_f64_general(double value, uint32_t digits) {
    if (!isfinite(value)) {
        return fdn_format_special(value);
    }
    char buffer[40];
    const unsigned int precision = digits > UINT32_C(17) ? 17U : (unsigned int)digits;
    const int length = fdn_write_general(buffer, sizeof(buffer), precision, value);
    return fdn_format_result("f64", buffer, sizeof(buffer), length);
}

/* Writes the fewest digits that read back as the same value and returns their count. */
static int fdn_shortest_digits(double value, char digits[24], int *exponent) {
    char buffer[40];
    /* Up to 15 digits always survive, so fewer need no trial unless precision is lost. */
    int precision = fabs(value) < DBL_MIN ? 1 : 15;
    for (; precision <= 17; precision++) {
        const int length = snprintf(buffer, sizeof(buffer), "%.*e", precision - 1, value);
        if (length < 0 || (size_t)length >= sizeof(buffer)) {
            fdn_panic_cstr("f64 formatting failed");
        }
        /* The same process locale writes the text and reads it back. */
        if (precision == 17 || strtod(buffer, NULL) == value) {
            break;
        }
    }
    int count = 0;
    const char *cursor = buffer;
    for (; *cursor != 'e'; cursor++) {
        if (*cursor >= '0' && *cursor <= '9') {
            digits[count++] = *cursor;
        }
    }
    *exponent = (int)strtol(cursor + 1, NULL, 10);
    while (count > 1 && digits[count - 1] == '0') {
        count--;
    }
    return count;
}

fdn_string foundation_runtime_format_f64_shortest(double value) {
    if (!isfinite(value)) {
        return fdn_format_special(value);
    }
    char digits[24];
    char buffer[48];
#if defined(__SIZEOF_INT128__)
    /* Fifteen digits that read back are the shortest, and both numbers here are exact. */
    uint64_t whole;
    uint64_t behind;
    unsigned int decimals;
    if (fdn_decimal_general(value, 15, &whole, &behind, &decimals) &&
        (double)(whole * fdn_decimal_powers[decimals] + behind) /
                (double)fdn_decimal_powers[decimals] == fabs(value)) {
        const int written =
            fdn_decimal_write(buffer, signbit(value) != 0, whole, behind, decimals);
        return fdn_format_result("f64", buffer, sizeof(buffer), written);
    }
#endif
    int exponent = 0;
    int length = 0;
    const int count = fdn_shortest_digits(fabs(value), digits, &exponent);
    if (signbit(value)) {
        buffer[length++] = '-';
    }
    if (exponent < -6 || exponent >= 21) {
        buffer[length++] = digits[0];
        if (count > 1) {
            buffer[length++] = '.';
            memcpy(buffer + length, digits + 1, (size_t)count - 1);
            length += count - 1;
        }
        length += snprintf(buffer + length, sizeof(buffer) - (size_t)length, "e%c%02d",
                           exponent < 0 ? '-' : '+', abs(exponent));
        return fdn_format_result("f64", buffer, sizeof(buffer), length);
    }
    if (exponent < 0) {
        buffer[length++] = '0';
        buffer[length++] = '.';
        for (int zero = -1; zero > exponent; zero--) {
            buffer[length++] = '0';
        }
    }
    for (int index = 0; index <= exponent || index < count; index++) {
        if (exponent >= 0 && index == exponent + 1) {
            buffer[length++] = '.';
        }
        buffer[length++] = index < count ? digits[index] : '0';
    }
    buffer[length] = '\0';
    return fdn_format_result("f64", buffer, sizeof(buffer), length);
}

int64_t foundation_runtime_f64_to_i64(double value) {
    if (isnan(value)) {
        return 0;
    }
    if (value >= 9223372036854775808.0) {
        return INT64_MAX;
    }
    if (value < -9223372036854775808.0) {
        return INT64_MIN;
    }
    return (int64_t)value;
}

double foundation_runtime_f64_from_i64(int64_t value) {
    return (double)value;
}

double foundation_runtime_f64_from_u64(uint64_t value) {
    return (double)value;
}

uint64_t foundation_runtime_time_unix_seconds(void) {
    const time_t value = time(NULL);
    if (value == (time_t)-1) {
        fdn_panic_cstr("system time is unavailable");
    }
    return (uint64_t)value;
}

uint64_t foundation_runtime_time_monotonic_nanoseconds(void) {
#if defined(_WIN32)
    LARGE_INTEGER counter;
    LARGE_INTEGER frequency;
    if (!QueryPerformanceCounter(&counter) ||
        !QueryPerformanceFrequency(&frequency) || counter.QuadPart < 0 ||
        frequency.QuadPart <= 0) {
        fdn_panic_cstr("monotonic clock failed");
    }
    const uint64_t ticks = (uint64_t)counter.QuadPart;
    const uint64_t ticks_per_second = (uint64_t)frequency.QuadPart;
    const uint64_t seconds = ticks / ticks_per_second;
    if (seconds > UINT64_MAX / UINT64_C(1000000000)) {
        fdn_panic_cstr("monotonic clock overflow");
    }
    const uint64_t remainder = ticks % ticks_per_second;
    const uint64_t nanoseconds = (uint64_t)(
        (long double)remainder * 1000000000.0L / (long double)ticks_per_second);
    return seconds * UINT64_C(1000000000) + nanoseconds;
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        fdn_panic_cstr("monotonic clock failed");
    }
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) +
           (uint64_t)value.tv_nsec;
#endif
}

int32_t foundation_runtime_time_format_utc(uint64_t unix_seconds, fdn_string *result) {
    struct tm calendar;
    char buffer[21];
    int length;
    if (result == NULL) {
        return 1;
    }
#if defined(_WIN32)
    {
        __time64_t native;
        if (unix_seconds > (uint64_t)INT64_MAX) {
            return 1;
        }
        native = (__time64_t)unix_seconds;
        if (_gmtime64_s(&calendar, &native) != 0) {
            return 1;
        }
    }
#else
    {
        time_t native = (time_t)unix_seconds;
        if (native < (time_t)0 || (uint64_t)native != unix_seconds ||
            gmtime_r(&native, &calendar) == NULL) {
            return 1;
        }
    }
#endif
    if (calendar.tm_year < -1900 || calendar.tm_year > 8099) {
        return 1;
    }
    length = snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                      calendar.tm_year + 1900, calendar.tm_mon + 1, calendar.tm_mday,
                      calendar.tm_hour, calendar.tm_min, calendar.tm_sec);
    if (length != 20) {
        return 1;
    }
    *result = foundation_runtime_string_copy(&(fdn_string){buffer, 20, 0});
    return 0;
}

static uint64_t fdn_uuid_unix_milliseconds(void) {
#if defined(_WIN32)
    FILETIME value;
    ULARGE_INTEGER ticks;
    GetSystemTimeAsFileTime(&value);
    ticks.LowPart = value.dwLowDateTime;
    ticks.HighPart = value.dwHighDateTime;
    return (ticks.QuadPart - UINT64_C(116444736000000000)) / UINT64_C(10000);
#else
    struct timespec value;
    if (clock_gettime(CLOCK_REALTIME, &value) != 0) {
        fdn_panic_cstr("UUID clock failed");
    }
    return (uint64_t)value.tv_sec * UINT64_C(1000) +
           (uint64_t)value.tv_nsec / UINT64_C(1000000);
#endif
}

static void fdn_random_words(void *buffer, size_t length) {
#if defined(_WIN32)
    if (BCryptGenRandom(NULL, (PUCHAR)buffer, (ULONG)length,
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        fdn_panic_cstr("system entropy failed");
    }
#elif defined(__APPLE__)
    arc4random_buf(buffer, length);
#elif defined(__linux__)
    size_t offset = 0;
    while (offset < length) {
        const ssize_t read = getrandom((unsigned char *)buffer + offset, length - offset, 0);
        if (read > 0) {
            offset += (size_t)read;
        } else if (read < 0 && errno == EINTR) {
            continue;
        } else {
            fdn_panic_cstr("system entropy failed");
        }
    }
#else
    FILE *source = fopen("/dev/urandom", "rb");
    if (source == NULL) {
        fdn_panic_cstr("system entropy failed");
    }
    if (fread(buffer, 1, length, source) != length) {
        (void)fclose(source);
        fdn_panic_cstr("system entropy failed");
    }
    if (fclose(source) != 0) {
        fdn_panic_cstr("system entropy failed");
    }
#endif
}

static uint64_t fdn_hash_seed_words[2];

#if defined(_WIN32)
static INIT_ONCE fdn_hash_seed_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK fdn_hash_seed_draw(PINIT_ONCE once, PVOID parameter, PVOID *context) {
    (void)once;
    (void)parameter;
    (void)context;
    fdn_random_words(fdn_hash_seed_words, sizeof(fdn_hash_seed_words));
    return TRUE;
}
#else
static pthread_once_t fdn_hash_seed_once = PTHREAD_ONCE_INIT;

static void fdn_hash_seed_draw(void) {
    fdn_random_words(fdn_hash_seed_words, sizeof(fdn_hash_seed_words));
}
#endif

void foundation_runtime_hash_seed(uint64_t *first, uint64_t *second) {
#if defined(_WIN32)
    if (!InitOnceExecuteOnce(&fdn_hash_seed_once, fdn_hash_seed_draw, NULL, NULL)) {
        fdn_panic_cstr("hash seed failed");
    }
#else
    if (pthread_once(&fdn_hash_seed_once, fdn_hash_seed_draw) != 0) {
        fdn_panic_cstr("hash seed failed");
    }
#endif
    *first = fdn_hash_seed_words[0];
    *second = fdn_hash_seed_words[1];
}

void foundation_runtime_uuid_v4(uint64_t *high, uint64_t *low) {
    uint64_t words[2];
    if (high == NULL || low == NULL) {
        fdn_panic_cstr("UUID output is null");
    }
    fdn_random_words(words, sizeof(words));
    *high = (words[0] & ~UINT64_C(0xf000)) | UINT64_C(0x4000);
    *low = (words[1] & UINT64_C(0x3fffffffffffffff)) |
           UINT64_C(0x8000000000000000);
}

void foundation_runtime_uuid_v7(uint64_t *high, uint64_t *low) {
    static bool initialized;
    static uint64_t last_low;
    uint64_t words[2] = {0, 0};
#if defined(_WIN32)
    static uint64_t last_high;
#else
    static _Atomic uint64_t shared_high;
    uint64_t last_high;
#endif
    const uint64_t milliseconds = fdn_uuid_unix_milliseconds();
    bool exhausted = false;

    if (high == NULL || low == NULL) {
        fdn_panic_cstr("UUID output is null");
    }
    if (milliseconds > UINT64_C(0xffffffffffff)) {
        fdn_panic_cstr("UUID v7 timestamp is out of range");
    }
#if defined(_WIN32)
    fdn_random_words(words, sizeof(words));
    AcquireSRWLockExclusive(&fdn_uuid_lock);
#else
    /* Only the first value of a millisecond is random, and the last one never goes back. */
    if (milliseconds > (atomic_load_explicit(&shared_high, memory_order_relaxed) >> 16U)) {
        fdn_random_words(words, sizeof(words));
    }
    while (atomic_flag_test_and_set_explicit(&fdn_uuid_lock, memory_order_acquire)) {
    }
    last_high = atomic_load_explicit(&shared_high, memory_order_relaxed);
#endif
    if (!initialized || milliseconds > (last_high >> 16U)) {
        *high = (milliseconds << 16U) | UINT64_C(0x7000) |
                (words[0] & UINT64_C(0x0fff));
        *low = (words[1] & UINT64_C(0x3fffffffffffffff)) |
               UINT64_C(0x8000000000000000);
    } else {
        *high = last_high;
        *low = last_low;
        if ((*low & UINT64_C(0x3fffffffffffffff)) !=
            UINT64_C(0x3fffffffffffffff)) {
            *low += 1;
        } else if ((*high & UINT64_C(0x0fff)) != UINT64_C(0x0fff)) {
            *high += 1;
            *low = UINT64_C(0x8000000000000000);
        } else {
            exhausted = true;
        }
    }
    if (!exhausted) {
        initialized = true;
#if defined(_WIN32)
        last_high = *high;
#else
        atomic_store_explicit(&shared_high, *high, memory_order_relaxed);
#endif
        last_low = *low;
    }
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_uuid_lock);
#else
    atomic_flag_clear_explicit(&fdn_uuid_lock, memory_order_release);
#endif
    if (exhausted) {
        fdn_panic_cstr("UUID v7 sequence exhausted");
    }
}

static int32_t fdn_fs_status(int error) {
    if (error == ENOENT) {
        return 1;
    }
    if (error == EACCES || error == EPERM) {
        return 2;
    }
    if (error == EINVAL || error == ENAMETOOLONG) {
        return 3;
    }
    if (error == EEXIST) {
        return 7;
    }
    if (error == ENOTDIR) {
        return 8;
    }
    if (error == EISDIR) {
        return 9;
    }
#if defined(ENOTSUP)
    if (error == ENOTSUP) {
        return 10;
    }
#endif
#if defined(EOPNOTSUPP) && (!defined(ENOTSUP) || EOPNOTSUPP != ENOTSUP)
    if (error == EOPNOTSUPP) {
        return 10;
    }
#endif
    if (error == ENOTEMPTY) {
        return 11;
    }
    if (error == EXDEV) {
        return 12;
    }
    return 4;
}

static int fdn_valid_path(const fdn_string *path) {
    size_t offset;
    if (path == NULL || path->data == NULL || path->length == 0 ||
        !fdn_utf8_valid(path->data, path->length)) {
        return 0;
    }
    for (offset = 0; offset < path->length; ++offset) {
        if (path->data[offset] == '\0') {
            return 0;
        }
    }
    return 1;
}

#if defined(_WIN32)
static wchar_t *fdn_windows_path(const fdn_string *path) {
    wchar_t *result;
    int length;
    if (!fdn_valid_path(path) || path->length > (size_t)INT_MAX) {
        return NULL;
    }
    length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path->data,
                                 (int)path->length, NULL, 0);
    if (length == 0) {
        return NULL;
    }
    result = fdn_alloc(((size_t)length + 1) * sizeof(*result));
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path->data, (int)path->length,
                            result, length) != length) {
        fdn_dealloc(result);
        return NULL;
    }
    result[length] = L'\0';
    return result;
}
#else
static char *fdn_native_path(const fdn_string *path) {
    char *result;
    if (!fdn_valid_path(path) || path->length == SIZE_MAX) {
        return NULL;
    }
    result = fdn_alloc(path->length + 1);
    (void)memcpy(result, path->data, path->length);
    result[path->length] = '\0';
    return result;
}
#endif

static FILE *fdn_fs_open_file(const fdn_string *path, int32_t *status) {
    FILE *file;
    if (status == NULL) {
        fdn_panic_cstr("file status output is null");
    }
    *status = 3;
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        if (native_path == NULL) {
            return NULL;
        }
        for (unsigned int attempt = 0;; ++attempt) {
            file = _wfsopen(native_path, L"rb", _SH_DENYNO);
            if (file != NULL || errno != EACCES || attempt + 1 >= 100 ||
                (_doserrno != ERROR_ACCESS_DENIED && _doserrno != ERROR_SHARING_VIOLATION &&
                 _doserrno != ERROR_LOCK_VIOLATION) ||
                (_doserrno == ERROR_ACCESS_DENIED &&
                 GetFileAttributesW(native_path) != INVALID_FILE_ATTRIBUTES)) {
                break;
            }
            Sleep(1);
        }
        fdn_dealloc(native_path);
    }
#else
    {
        char *native_path = fdn_native_path(path);
        if (native_path == NULL) {
            return NULL;
        }
        file = fopen(native_path, "rb");
        fdn_dealloc(native_path);
    }
#endif
    if (file == NULL) {
        *status = fdn_fs_status(errno);
        return NULL;
    }
    *status = 0;
    return file;
}

enum { FDN_LINE_BLOCK = 16384 };

/* A file that is read in blocks, and the bytes of the last one that no line has yet. */
typedef struct fdn_line_reader {
    FILE *file;
    size_t start;
    size_t end;
    char block[FDN_LINE_BLOCK];
} fdn_line_reader;

int32_t foundation_runtime_fs_open_lines(const fdn_string *path, uint64_t *handle) {
    fdn_line_reader *reader;
    FILE *file;
    int32_t status;
    if (handle == NULL) {
        fdn_panic_cstr("file handle output is null");
    }
    *handle = 0;
    file = fdn_fs_open_file(path, &status);
    if (file == NULL) {
        return status;
    }
    reader = fdn_alloc(sizeof(*reader));
    reader->file = file;
    reader->start = 0;
    reader->end = 0;
    *handle = (uint64_t)(uintptr_t)reader;
    fdn_handle_count_add(&fdn_live_file_count);
    return 0;
}

/* Reads the next block. A file that ended can have grown since. Returns the count of its bytes, 0
   at the end and a negative number after an error. */
static int fdn_lines_fill(fdn_line_reader *reader) {
    int count;
#if defined(_WIN32)
    count = _read(_fileno(reader->file), reader->block, FDN_LINE_BLOCK);
#else
    do {
        count = (int)read(fileno(reader->file), reader->block, FDN_LINE_BLOCK);
    } while (count < 0 && errno == EINTR);
#endif
    reader->start = 0;
    reader->end = count > 0 ? (size_t)count : 0;
    return count;
}

int32_t foundation_runtime_fs_next_line_limited(uint64_t handle, uint64_t max_length,
                                                fdn_string *line) {
    fdn_line_reader *reader = (fdn_line_reader *)(uintptr_t)handle;
    char *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    const size_t limit = max_length > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)max_length;
    bool fits = true;
    bool ended = false;
    int count = 1;
    if (reader == NULL || line == NULL) {
        return 4;
    }
    fdn_string_drop(line);
    *line = fdn_string_static("", 0);
    while (!ended) {
        if (reader->start == reader->end) {
            count = fdn_lines_fill(reader);
            if (count <= 0) {
                break;
            }
        }
        const char *part = reader->block + reader->start;
        const char *end = memchr(part, '\n', reader->end - reader->start);
        const size_t size = end != NULL ? (size_t)(end - part) : reader->end - reader->start;
        ended = end != NULL;
        reader->start += size + (ended ? 1U : 0U);
        fits = fits && size <= limit - length;
        if (!fits || size == 0) {
            continue;
        }
        if (size > capacity - length) {
            /* The last part of a line gets just the room that it needs. */
            const size_t wanted = length + size;
            const size_t room = ended || wanted > SIZE_MAX / 2U ? wanted : wanted * 2U;
            char *grown = fdn_alloc(room);
            if (length != 0) {
                (void)memcpy(grown, data, length);
            }
            fdn_dealloc(data);
            data = grown;
            capacity = room;
        }
        (void)memcpy(data + length, part, size);
        length += size;
    }
    if (count < 0 || !fits) {
        fdn_dealloc(data);
        return count < 0 ? 4 : 5;
    }
    if (!ended && length == 0) {
        return 0;
    }
    if (length != 0 && data[length - 1] == '\r') {
        --length;
    }
    if (!fdn_utf8_valid(data, length)) {
        fdn_dealloc(data);
        return 3;
    }
    if (length == 0) {
        fdn_dealloc(data);
        return 1;
    }
    line->data = data;
    line->length = length;
    line->owned = 1;
    return 1;
}

int32_t foundation_runtime_fs_next_line(uint64_t handle, fdn_string *line) {
    return foundation_runtime_fs_next_line_limited(handle, UINT64_MAX, line);
}

int32_t foundation_runtime_fs_close(uint64_t handle) {
    fdn_line_reader *reader = (fdn_line_reader *)(uintptr_t)handle;
    int status;
    if (reader == NULL) {
        return 0;
    }
    status = fclose(reader->file);
    fdn_dealloc(reader);
    fdn_handle_count_remove(&fdn_live_file_count);
    return status == 0 ? 0 : 4;
}

int32_t foundation_runtime_fs_size(const fdn_string *path, uint64_t *size) {
    if (size == NULL) {
        fdn_panic_cstr("file size output is null");
    }
    *size = 0;
#if defined(_WIN32)
    {
        struct _stat64 info;
        wchar_t *native_path = fdn_windows_path(path);
        int status;
        if (native_path == NULL) {
            return 3;
        }
        status = _wstat64(native_path, &info);
        fdn_dealloc(native_path);
        if (status != 0) {
            return fdn_fs_status(errno);
        }
        if (info.st_size < 0) {
            return 4;
        }
        *size = (uint64_t)info.st_size;
    }
#else
    {
        struct stat info;
        char *native_path = fdn_native_path(path);
        int status;
        if (native_path == NULL) {
            return 3;
        }
        status = stat(native_path, &info);
        fdn_dealloc(native_path);
        if (status != 0) {
            return fdn_fs_status(errno);
        }
        if (info.st_size < 0) {
            return 4;
        }
        *size = (uint64_t)info.st_size;
    }
#endif
    return 0;
}

uint64_t foundation_runtime_fs_live_handles(void) {
    return fdn_handle_count_read(&fdn_live_file_count);
}

#if defined(_WIN32)
typedef struct fdn_directory_handle {
    HANDLE search;
    WIN32_FIND_DATAW entry;
    int first;
} fdn_directory_handle;

static int32_t fdn_windows_fs_status(DWORD error) {
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
        return 1;
    }
    if (error == ERROR_ACCESS_DENIED || error == ERROR_PRIVILEGE_NOT_HELD) {
        return 2;
    }
    if (error == ERROR_INVALID_NAME || error == ERROR_BAD_PATHNAME) {
        return 3;
    }
    if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS) {
        return 7;
    }
    if (error == ERROR_DIRECTORY) {
        return 8;
    }
    if (error == ERROR_NOT_SUPPORTED || error == ERROR_CALL_NOT_IMPLEMENTED) {
        return 10;
    }
    if (error == ERROR_DIR_NOT_EMPTY) {
        return 11;
    }
    if (error == ERROR_NOT_SAME_DEVICE) {
        return 12;
    }
    return 4;
}

static int fdn_windows_text(fdn_string *name, const wchar_t *value,
                            size_t wide_length) {
    char *bytes;
    int length;
    if (wide_length > (size_t)INT_MAX) {
        return 0;
    }
    length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, (int)wide_length,
                                 NULL, 0, NULL, NULL);
    if (length == 0 && wide_length != 0) {
        return 0;
    }
    if (length == 0) {
        *name = fdn_string_static("", 0);
        return 1;
    }
    bytes = fdn_alloc((size_t)length);
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, (int)wide_length,
                            bytes, length, NULL, NULL) != length) {
        fdn_dealloc(bytes);
        return 0;
    }
    name->data = bytes;
    name->length = (size_t)length;
    name->owned = 1;
    return 1;
}

static int fdn_windows_name(fdn_string *name, const wchar_t *value) {
    return fdn_windows_text(name, value, wcslen(value));
}

static uint64_t fdn_windows_unix_seconds(FILETIME value) {
    ULARGE_INTEGER ticks;
    ticks.LowPart = value.dwLowDateTime;
    ticks.HighPart = value.dwHighDateTime;
    if (ticks.QuadPart < UINT64_C(116444736000000000)) {
        return 0;
    }
    return (ticks.QuadPart - UINT64_C(116444736000000000)) /
           UINT64_C(10000000);
}

static int fdn_windows_file_time(uint64_t seconds, FILETIME *value) {
    ULARGE_INTEGER ticks;
    if (value == NULL ||
        seconds > (UINT64_MAX - UINT64_C(116444736000000000)) /
                      UINT64_C(10000000)) {
        return 0;
    }
    ticks.QuadPart = seconds * UINT64_C(10000000) +
                     UINT64_C(116444736000000000);
    value->dwLowDateTime = ticks.LowPart;
    value->dwHighDateTime = ticks.HighPart;
    return 1;
}
#else
typedef struct fdn_directory_handle {
    DIR *directory;
} fdn_directory_handle;
#endif

int32_t foundation_runtime_fs_open_directory(const fdn_string *path, uint64_t *handle) {
    fdn_directory_handle *state;
    if (handle == NULL) {
        fdn_panic_cstr("directory handle output is null");
    }
    *handle = 0;
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        wchar_t *pattern;
        size_t length;
        DWORD attributes;
        if (native_path == NULL) {
            return 3;
        }
        attributes = GetFileAttributesW(native_path);
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            fdn_dealloc(native_path);
            return status;
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            fdn_dealloc(native_path);
            return 3;
        }
        length = wcslen(native_path);
        pattern = fdn_alloc((length + 3) * sizeof(*pattern));
        (void)memcpy(pattern, native_path, length * sizeof(*pattern));
        fdn_dealloc(native_path);
        if (length != 0 && pattern[length - 1] != L'\\' && pattern[length - 1] != L'/') {
            pattern[length++] = L'\\';
        }
        pattern[length++] = L'*';
        pattern[length] = L'\0';
        state = fdn_alloc(sizeof(*state));
        state->search = FindFirstFileW(pattern, &state->entry);
        state->first = 1;
        fdn_dealloc(pattern);
        if (state->search == INVALID_HANDLE_VALUE) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            fdn_dealloc(state);
            return status;
        }
    }
#else
    {
        char *native_path = fdn_native_path(path);
        if (native_path == NULL) {
            return 3;
        }
        state = fdn_alloc(sizeof(*state));
        state->directory = opendir(native_path);
        fdn_dealloc(native_path);
        if (state->directory == NULL) {
            const int32_t status = fdn_fs_status(errno);
            fdn_dealloc(state);
            return status;
        }
    }
#endif
    *handle = (uint64_t)(uintptr_t)state;
    fdn_handle_count_add(&fdn_live_directory_count);
    return 0;
}

int32_t foundation_runtime_fs_next_directory(uint64_t handle, fdn_string *name) {
    fdn_directory_handle *state = (fdn_directory_handle *)(uintptr_t)handle;
    if (state == NULL || name == NULL) {
        return 3;
    }
    fdn_string_drop(name);
    *name = fdn_string_static("", 0);
#if defined(_WIN32)
    while (1) {
        const wchar_t *value;
        if (state->first != 0) {
            state->first = 0;
        } else if (FindNextFileW(state->search, &state->entry) == 0) {
            return GetLastError() == ERROR_NO_MORE_FILES ? 0 : 3;
        }
        value = state->entry.cFileName;
        if (wcscmp(value, L".") == 0 || wcscmp(value, L"..") == 0) {
            continue;
        }
        return fdn_windows_name(name, value) ? 1 : 2;
    }
#else
    while (1) {
        struct dirent *entry;
        size_t length;
        errno = 0;
        entry = readdir(state->directory);
        if (entry == NULL) {
            return errno == 0 ? 0 : 3;
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        length = strlen(entry->d_name);
        if (!fdn_utf8_valid(entry->d_name, length)) {
            return 2;
        }
        *name = fdn_string_copy(entry->d_name, length);
        return 1;
    }
#endif
}

int32_t foundation_runtime_fs_close_directory(uint64_t handle) {
    fdn_directory_handle *state = (fdn_directory_handle *)(uintptr_t)handle;
    int status;
    if (state == NULL) {
        return 0;
    }
#if defined(_WIN32)
    status = FindClose(state->search) != 0 ? 0 : 4;
#else
    status = closedir(state->directory) == 0 ? 0 : 4;
#endif
    fdn_dealloc(state);
    fdn_handle_count_remove(&fdn_live_directory_count);
    return status;
}

typedef struct fdn_fs_tree_identity {
    uintmax_t device;
    uintmax_t inode;
    intmax_t size;
    intmax_t modified_seconds;
    intmax_t modified_nanoseconds;
    intmax_t changed_seconds;
    intmax_t changed_nanoseconds;
} fdn_fs_tree_identity;

typedef struct fdn_fs_tree_entry {
    char *path;
    size_t path_length;
    uint64_t size;
    uint64_t modified;
    uint32_t kind;
    uint32_t permissions;
    bool executable;
} fdn_fs_tree_entry;

typedef struct fdn_fs_tree {
    fdn_fs_tree_entry *entries;
    size_t count;
    size_t capacity;
    size_t cursor;
    size_t max_entries;
    size_t max_path_length;
    bool identities;
#if defined(_WIN32)
    wchar_t *root;
    HANDLE root_handle;
#else
    int root;
#endif
} fdn_fs_tree;

typedef struct fdn_fs_root {
#if defined(_WIN32)
    wchar_t *path;
    HANDLE directory;
#else
    int descriptor;
#endif
} fdn_fs_root;

typedef struct fdn_fs_file {
#if defined(_WIN32)
    HANDLE handle;
#else
    int descriptor;
#endif
    bool readable;
    bool writable;
} fdn_fs_file;

static int fdn_fs_relative_path_valid(const fdn_string *path) {
    size_t offset;
    size_t segment_start = 0;
    if (path == NULL || path->data == NULL || path->length == 0 ||
        !fdn_utf8_valid(path->data, path->length) || path->data[0] == '/' ||
        path->data[path->length - 1] == '/') {
        return 0;
    }
    for (offset = 0; offset <= path->length; ++offset) {
        const int at_end = offset == path->length;
        if (!at_end && path->data[offset] != '/') {
            if (path->data[offset] == '\\' || path->data[offset] == '\0') {
                return 0;
            }
            continue;
        }
        if (offset == segment_start ||
            (offset - segment_start == 1 && path->data[segment_start] == '.') ||
            (offset - segment_start == 2 && path->data[segment_start] == '.' &&
             path->data[segment_start + 1] == '.')) {
            return 0;
        }
        segment_start = offset + 1;
    }
    return 1;
}

static int fdn_fs_tree_entry_compare(const void *left, const void *right) {
    const fdn_fs_tree_entry *left_entry = left;
    const fdn_fs_tree_entry *right_entry = right;
    const size_t shared = left_entry->path_length < right_entry->path_length
                              ? left_entry->path_length
                              : right_entry->path_length;
    const int compared = memcmp(left_entry->path, right_entry->path, shared);
    if (compared != 0) {
        return compared;
    }
    if (left_entry->path_length < right_entry->path_length) {
        return -1;
    }
    return left_entry->path_length > right_entry->path_length ? 1 : 0;
}

static int32_t fdn_fs_tree_append(fdn_fs_tree *tree, const char *path,
                                  size_t path_length, uint32_t kind,
                                  bool executable, uint64_t size,
                                  uint32_t permissions, uint64_t modified,
                                  const fdn_fs_tree_identity *identity) {
    const size_t extra = identity == NULL ? 0 : sizeof(*identity);
    fdn_fs_tree_entry *grown;
    size_t next_capacity;
    if (path_length == 0 || path_length > tree->max_path_length ||
        tree->count >= tree->max_entries || path_length > SIZE_MAX - 1 - extra) {
        return 5;
    }
    if (tree->count == tree->capacity) {
        next_capacity = tree->capacity == 0 ? 32 : tree->capacity * 2;
        if (next_capacity < tree->capacity || next_capacity > tree->max_entries) {
            next_capacity = tree->max_entries;
        }
        if (next_capacity <= tree->capacity ||
            next_capacity > SIZE_MAX / sizeof(*grown)) {
            return 5;
        }
        grown = fdn_alloc(next_capacity * sizeof(*grown));
        if (tree->count != 0) {
            (void)memcpy(grown, tree->entries,
                         tree->count * sizeof(*grown));
        }
        fdn_dealloc(tree->entries);
        tree->entries = grown;
        tree->capacity = next_capacity;
    }
    tree->entries[tree->count].path = fdn_alloc(path_length + 1 + extra);
    (void)memcpy(tree->entries[tree->count].path, path, path_length);
    tree->entries[tree->count].path[path_length] = '\0';
    if (identity != NULL) {
        /* Keep the optional identity with its entry when entries are sorted. */
        (void)memcpy(tree->entries[tree->count].path + path_length + 1, identity, extra);
    }
    tree->entries[tree->count].path_length = path_length;
    tree->entries[tree->count].size = size;
    tree->entries[tree->count].modified = modified;
    tree->entries[tree->count].kind = kind;
    tree->entries[tree->count].permissions = permissions;
    tree->entries[tree->count].executable = executable;
    ++tree->count;
    return 0;
}

static void fdn_fs_tree_release(fdn_fs_tree *tree) {
    size_t index;
    if (tree == NULL) {
        return;
    }
    for (index = 0; index < tree->count; ++index) {
        fdn_dealloc(tree->entries[index].path);
    }
    fdn_dealloc(tree->entries);
#if defined(_WIN32)
    if (tree->root_handle != INVALID_HANDLE_VALUE) {
        (void)CloseHandle(tree->root_handle);
    }
    fdn_dealloc(tree->root);
#else
    if (tree->root >= 0) {
        (void)close(tree->root);
    }
#endif
    fdn_dealloc(tree);
}

#if defined(_WIN32)
static wchar_t *fdn_windows_join_relative(const wchar_t *root,
                                          const fdn_string *relative_path) {
    wchar_t *relative;
    wchar_t *result;
    size_t root_length;
    size_t relative_length;
    size_t index;
    if (!fdn_fs_relative_path_valid(relative_path)) {
        return NULL;
    }
    relative = fdn_windows_path(relative_path);
    if (relative == NULL) {
        return NULL;
    }
    root_length = wcslen(root);
    relative_length = wcslen(relative);
    if (root_length > SIZE_MAX - relative_length - 2 ||
        root_length + relative_length + 2 > SIZE_MAX / sizeof(*result)) {
        fdn_dealloc(relative);
        return NULL;
    }
    result = fdn_alloc((root_length + relative_length + 2) * sizeof(*result));
    (void)memcpy(result, root, root_length * sizeof(*result));
    if (root_length != 0 && result[root_length - 1] != L'\\' &&
        result[root_length - 1] != L'/') {
        result[root_length++] = L'\\';
    }
    for (index = 0; index < relative_length; ++index) {
        result[root_length + index] = relative[index] == L'/'
                                          ? L'\\'
                                          : relative[index];
    }
    result[root_length + relative_length] = L'\0';
    fdn_dealloc(relative);
    return result;
}

static HANDLE fdn_windows_open_directory_guard(const wchar_t *path) {
    HANDLE directory = CreateFileW(
        path, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (directory == INVALID_HANDLE_VALUE) {
        return INVALID_HANDLE_VALUE;
    }
    if (GetFileInformationByHandle(directory, &info) == 0 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        (void)CloseHandle(directory);
        SetLastError(ERROR_INVALID_NAME);
        return INVALID_HANDLE_VALUE;
    }
    return directory;
}

static void fdn_windows_close_directory_guards(HANDLE *guards,
                                               size_t count) {
    while (count > 0) {
        --count;
        (void)CloseHandle(guards[count]);
    }
}

static int32_t fdn_windows_lock_relative_directories(
    const wchar_t *root, const fdn_string *relative_path, int include_final,
    HANDLE guards[129], size_t *guard_count) {
    wchar_t *path = fdn_windows_join_relative(root, relative_path);
    const size_t root_length = wcslen(root);
    size_t offset;
    if (path == NULL || guard_count == NULL) {
        fdn_dealloc(path);
        return 3;
    }
    *guard_count = 0;
    for (offset = root_length + 1; ; ++offset) {
        const int at_end = path[offset] == L'\0';
        wchar_t saved;
        HANDLE guard;
        if (!at_end && path[offset] != L'\\' && path[offset] != L'/') {
            continue;
        }
        if (at_end && include_final == 0) {
            break;
        }
        if (*guard_count >= 129) {
            fdn_windows_close_directory_guards(guards, *guard_count);
            *guard_count = 0;
            fdn_dealloc(path);
            return 5;
        }
        saved = path[offset];
        path[offset] = L'\0';
        guard = fdn_windows_open_directory_guard(path);
        path[offset] = saved;
        if (guard == INVALID_HANDLE_VALUE) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            fdn_windows_close_directory_guards(guards, *guard_count);
            *guard_count = 0;
            fdn_dealloc(path);
            return status;
        }
        guards[(*guard_count)++] = guard;
        if (at_end) {
            break;
        }
    }
    fdn_dealloc(path);
    return 0;
}

static int32_t fdn_windows_tree_collect(fdn_fs_tree *tree,
                                        const wchar_t *directory,
                                        const char *prefix,
                                        size_t prefix_length,
                                        size_t depth) {
    WIN32_FIND_DATAW native_entry;
    HANDLE search;
    wchar_t *pattern;
    size_t directory_length;
    int32_t status = 0;
    if (depth > 128) {
        return 5;
    }
    directory_length = wcslen(directory);
    if (directory_length > SIZE_MAX - 3 ||
        directory_length + 3 > SIZE_MAX / sizeof(*pattern)) {
        return 5;
    }
    pattern = fdn_alloc((directory_length + 3) * sizeof(*pattern));
    (void)memcpy(pattern, directory, directory_length * sizeof(*pattern));
    if (directory_length != 0 && pattern[directory_length - 1] != L'\\' &&
        pattern[directory_length - 1] != L'/') {
        pattern[directory_length++] = L'\\';
    }
    pattern[directory_length++] = L'*';
    pattern[directory_length] = L'\0';
    search = FindFirstFileW(pattern, &native_entry);
    fdn_dealloc(pattern);
    if (search == INVALID_HANDLE_VALUE) {
        return fdn_windows_fs_status(GetLastError());
    }
    for (;;) {
        const wchar_t *native_name = native_entry.cFileName;
        if (wcscmp(native_name, L".") != 0 && wcscmp(native_name, L"..") != 0) {
            fdn_string converted = fdn_string_static("", 0);
            const size_t separator = prefix_length == 0 ? 0 : 1;
            size_t path_length;
            char *path;
            uint32_t kind;
            uint32_t permissions;
            bool executable = false;
            uint64_t size = 0;
            uint64_t modified;
            if (!fdn_windows_name(&converted, native_name) ||
                prefix_length > SIZE_MAX - separator ||
                prefix_length + separator > SIZE_MAX - converted.length) {
                fdn_string_drop(&converted);
                status = 6;
                break;
            }
            path_length = prefix_length + separator + converted.length;
            if (path_length > tree->max_path_length) {
                fdn_string_drop(&converted);
                status = 5;
                break;
            }
            path = fdn_alloc(path_length + 1);
            if (prefix_length != 0) {
                (void)memcpy(path, prefix, prefix_length);
                path[prefix_length] = '/';
            }
            if (converted.length != 0) {
                (void)memcpy(path + prefix_length + separator,
                             converted.data, converted.length);
            }
            path[path_length] = '\0';
            if ((native_entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
                native_entry.dwReserved0 == IO_REPARSE_TAG_SYMLINK) {
                kind = 3;
                permissions = 0777;
            } else if ((native_entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                kind = 4;
                permissions = 0;
            } else if ((native_entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                kind = 2;
                permissions = 0777;
            } else if ((native_entry.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) != 0) {
                kind = 4;
                permissions = 0;
            } else {
                kind = 1;
                permissions =
                    (native_entry.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0
                        ? 0444
                        : 0666;
                size = ((uint64_t)native_entry.nFileSizeHigh << 32U) |
                       (uint64_t)native_entry.nFileSizeLow;
            }
            modified = fdn_windows_unix_seconds(native_entry.ftLastWriteTime);
            status = fdn_fs_tree_append(tree, path, path_length, kind,
                                        executable, size, permissions,
                                        modified, NULL);
            if (status == 0 && kind == 2) {
                wchar_t *child;
                HANDLE guard;
                const size_t name_length = wcslen(native_name);
                size_t child_length = wcslen(directory);
                if (child_length > SIZE_MAX - name_length - 2 ||
                    child_length + name_length + 2 > SIZE_MAX / sizeof(*child)) {
                    status = 5;
                } else {
                    child = fdn_alloc((child_length + name_length + 2) *
                                      sizeof(*child));
                    (void)memcpy(child, directory,
                                 child_length * sizeof(*child));
                    if (child_length != 0 && child[child_length - 1] != L'\\' &&
                        child[child_length - 1] != L'/') {
                        child[child_length++] = L'\\';
                    }
                    (void)memcpy(child + child_length, native_name,
                                 (name_length + 1) * sizeof(*child));
                    guard = fdn_windows_open_directory_guard(child);
                    if (guard == INVALID_HANDLE_VALUE) {
                        status = fdn_windows_fs_status(GetLastError());
                    } else {
                        status = fdn_windows_tree_collect(tree, child, path,
                                                          path_length,
                                                          depth + 1);
                        (void)CloseHandle(guard);
                    }
                    fdn_dealloc(child);
                }
            }
            fdn_dealloc(path);
            fdn_string_drop(&converted);
            if (status != 0) {
                break;
            }
        }
        if (FindNextFileW(search, &native_entry) == 0) {
            const DWORD error = GetLastError();
            if (error != ERROR_NO_MORE_FILES) {
                status = fdn_windows_fs_status(error);
            }
            break;
        }
    }
    if (FindClose(search) == 0 && status == 0) {
        status = fdn_windows_fs_status(GetLastError());
    }
    return status;
}

static int32_t fdn_windows_read_tree_file(const wchar_t *root,
                                          const fdn_string *relative_path,
                                          uint64_t max_length,
                                          uint64_t *bytes_handle) {
    wchar_t *path = fdn_windows_join_relative(root, relative_path);
    HANDLE file;
    BY_HANDLE_FILE_INFORMATION info;
    uint8_t *data = NULL;
    size_t length;
    size_t offset = 0;
    uint64_t native_length;
    int32_t status = 0;
    HANDLE guards[129];
    size_t guard_count = 0;
    if (bytes_handle == NULL) {
        fdn_dealloc(path);
        return 4;
    }
    *bytes_handle = 0;
    if (path == NULL) {
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        return status;
    }
    file = CreateFileW(path, GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                       OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT |
                           FILE_FLAG_SEQUENTIAL_SCAN,
                       NULL);
    fdn_dealloc(path);
    if (file == INVALID_HANDLE_VALUE) {
        status = fdn_windows_fs_status(GetLastError());
        fdn_windows_close_directory_guards(guards, guard_count);
        return status;
    }
    if (GetFileInformationByHandle(file, &info) == 0 ||
        (info.dwFileAttributes &
         (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0) {
        (void)CloseHandle(file);
        fdn_windows_close_directory_guards(guards, guard_count);
        return 3;
    }
    native_length = ((uint64_t)info.nFileSizeHigh << 32U) |
                    (uint64_t)info.nFileSizeLow;
    if (native_length > max_length || native_length > SIZE_MAX) {
        (void)CloseHandle(file);
        fdn_windows_close_directory_guards(guards, guard_count);
        return 5;
    }
    length = (size_t)native_length;
    if (length != 0) {
        data = fdn_alloc(length);
    }
    while (offset < length) {
        const size_t remaining = length - offset;
        const DWORD requested = remaining > UINT32_MAX
                                    ? UINT32_MAX
                                    : (DWORD)remaining;
        DWORD count = 0;
        if (ReadFile(file, data + offset, requested, &count, NULL) == 0 ||
            count == 0) {
            status = 4;
            break;
        }
        offset += (size_t)count;
    }
    if (status == 0) {
        uint8_t probe;
        DWORD count = 0;
        if (ReadFile(file, &probe, 1, &count, NULL) == 0) {
            status = fdn_windows_fs_status(GetLastError());
        } else if (count != 0) {
            status = 5;
        }
    }
    if (CloseHandle(file) == 0 && status == 0) {
        status = 4;
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    if (status == 0 && fdn_bytes_adopt(data, offset, length, bytes_handle) == 0) {
        return 0;
    }
    if (data != NULL) {
        (void)memset(data, 0, length);
        fdn_dealloc(data);
    }
    return status == 0 ? 4 : status;
}

typedef struct fdn_windows_symbolic_link_reparse {
    DWORD tag;
    WORD data_length;
    WORD reserved;
    WORD substitute_offset;
    WORD substitute_length;
    WORD print_offset;
    WORD print_length;
    DWORD flags;
    WCHAR path[1];
} fdn_windows_symbolic_link_reparse;

static int32_t fdn_windows_read_symbolic_link_path(
    const wchar_t *path, uint64_t max_length, fdn_string *target, bool *directory) {
    union {
        uint64_t alignment;
        unsigned char data[MAXIMUM_REPARSE_DATA_BUFFER_SIZE];
    } buffer;
    fdn_windows_symbolic_link_reparse *reparse =
        (fdn_windows_symbolic_link_reparse *)buffer.data;
    HANDLE link;
    BY_HANDLE_FILE_INFORMATION info;
    DWORD returned = 0;
    size_t offset;
    size_t length;
    const wchar_t *value;
    int32_t status;
    if (target == NULL || directory == NULL) {
        return 4;
    }
    fdn_string_drop(target);
    *target = fdn_string_static("", 0);
    *directory = false;
    if (path == NULL) {
        return 3;
    }
    link = CreateFileW(path, 0,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT |
                           FILE_FLAG_BACKUP_SEMANTICS,
                       NULL);
    if (link == INVALID_HANDLE_VALUE) {
        return fdn_windows_fs_status(GetLastError());
    }
    if (GetFileInformationByHandle(link, &info) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        goto cleanup;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0 ||
        !DeviceIoControl(link, FSCTL_GET_REPARSE_POINT, NULL, 0,
                         buffer.data, sizeof(buffer.data), &returned, NULL)) {
        status = 3;
        goto cleanup;
    }
    if (returned < offsetof(fdn_windows_symbolic_link_reparse, path) ||
        reparse->tag != IO_REPARSE_TAG_SYMLINK) {
        status = 3;
        goto cleanup;
    }
    offset = reparse->print_length == 0
                 ? (size_t)reparse->substitute_offset
                 : (size_t)reparse->print_offset;
    length = reparse->print_length == 0
                 ? (size_t)reparse->substitute_length
                 : (size_t)reparse->print_length;
    if ((offset & 1U) != 0 || (length & 1U) != 0 ||
        offset > returned - offsetof(fdn_windows_symbolic_link_reparse, path) ||
        length > returned - offsetof(fdn_windows_symbolic_link_reparse, path) -
                     offset) {
        status = 3;
        goto cleanup;
    }
    value = (const wchar_t *)((const unsigned char *)reparse->path + offset);
    if (!fdn_windows_text(target, value, length / sizeof(*value))) {
        status = 6;
        goto cleanup;
    }
    if (target->length > max_length) {
        fdn_string_drop(target);
        *target = fdn_string_static("", 0);
        status = 5;
        goto cleanup;
    }
    *directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    status = 0;

cleanup:
    (void)CloseHandle(link);
    return status;
}

static int32_t fdn_windows_read_symbolic_link(
    const wchar_t *root, const fdn_string *relative_path,
    uint64_t max_length, fdn_string *target, bool *directory) {
    wchar_t *path = fdn_windows_join_relative(root, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    int32_t status;
    if (path == NULL) {
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root, relative_path, 0, guards, &guard_count);
    if (status == 0) {
        status = fdn_windows_read_symbolic_link_path(path, max_length, target, directory);
        fdn_windows_close_directory_guards(guards, guard_count);
    }
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_create_root_directory(fdn_fs_root *root,
                                                 const fdn_string *relative_path) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    const size_t root_length = wcslen(root->path);
    size_t offset;
    HANDLE guards[129];
    size_t guard_count = 0;
    if (path == NULL) {
        return 3;
    }
    for (offset = root_length + 1; ; ++offset) {
        wchar_t saved;
        DWORD attributes;
        if (path[offset] != L'\0' && path[offset] != L'\\' && path[offset] != L'/') {
            continue;
        }
        saved = path[offset];
        path[offset] = L'\0';
        if (CreateDirectoryW(path, NULL) == 0 &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            path[offset] = saved;
            fdn_windows_close_directory_guards(guards, guard_count);
            fdn_dealloc(path);
            return status;
        }
        attributes = GetFileAttributesW(path);
        path[offset] = saved;
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            fdn_windows_close_directory_guards(guards, guard_count);
            fdn_dealloc(path);
            return 3;
        }
        path[offset] = L'\0';
        if (guard_count >= 129) {
            path[offset] = saved;
            fdn_windows_close_directory_guards(guards, guard_count);
            fdn_dealloc(path);
            return 5;
        }
        guards[guard_count] = fdn_windows_open_directory_guard(path);
        path[offset] = saved;
        if (guards[guard_count] == INVALID_HANDLE_VALUE) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            fdn_windows_close_directory_guards(guards, guard_count);
            fdn_dealloc(path);
            return status;
        }
        ++guard_count;
        if (saved == L'\0') {
            break;
        }
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(path);
    return 0;
}

static int32_t fdn_windows_create_root_directory_entry(
    fdn_fs_root *root, const fdn_string *relative_path,
    uint32_t permissions) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    int32_t status;
    if (path == NULL || permissions > 511) {
        fdn_dealloc(path);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status == 0 && CreateDirectoryW(path, NULL) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    }
    if (status == 0 && (permissions & 0222U) == 0 &&
        SetFileAttributesW(path, FILE_ATTRIBUTE_READONLY) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        (void)RemoveDirectoryW(path);
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_write_root_file(fdn_fs_root *root,
                                           const fdn_string *relative_path,
                                           uint64_t bytes_handle,
                                           uint32_t permissions) {
    static volatile LONG64 sequence;
    const uint8_t *data;
    size_t length;
    fdn_string parent_relative = fdn_string_static("", 0);
    size_t separator = relative_path == NULL ? 0 : relative_path->length;
    wchar_t *target;
    wchar_t *last_separator;
    wchar_t temporary[32768];
    bool temporary_created = false;
    HANDLE file = INVALID_HANDLE_VALUE;
    size_t offset = 0;
    int32_t status = 4;
    HANDLE guards[129];
    size_t guard_count = 0;
    if (!fdn_fs_relative_path_valid(relative_path) || permissions > 511 ||
        fdn_bytes_view(bytes_handle, &data, &length) != 0) {
        return 3;
    }
    while (separator > 0 && relative_path->data[separator - 1] != '/') {
        --separator;
    }
    if (separator > 0) {
        parent_relative = fdn_string_static(relative_path->data, separator - 1);
        status = fdn_windows_create_root_directory(root, &parent_relative);
        if (status != 0) {
            return status;
        }
    }
    target = fdn_windows_join_relative(root->path, relative_path);
    if (target == NULL || wcslen(target) >= 32700) {
        fdn_dealloc(target);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(target);
        return status;
    }
    {
        const DWORD attributes = GetFileAttributesW(target);
        if (attributes != INVALID_FILE_ATTRIBUTES &&
            (attributes & (FILE_ATTRIBUTE_DIRECTORY |
                           FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
            fdn_dealloc(target);
            fdn_windows_close_directory_guards(guards, guard_count);
            return 3;
        }
    }
    last_separator = wcsrchr(target, L'\\');
    if (last_separator == NULL) {
        fdn_dealloc(target);
        fdn_windows_close_directory_guards(guards, guard_count);
        return 3;
    }
    for (;;) {
        const LONG64 current = InterlockedIncrement64(&sequence);
        const size_t parent_length = (size_t)(last_separator - target);
        int written;
        (void)memcpy(temporary, target, parent_length * sizeof(*temporary));
        written = _snwprintf_s(temporary + parent_length,
                               sizeof(temporary) / sizeof(*temporary) - parent_length,
                               _TRUNCATE, L"\\.foundation-%lu-%lld.tmp",
                               (unsigned long)GetCurrentProcessId(),
                               (long long)current);
        if (written < 0) {
            status = 4;
            goto cleanup;
        }
        file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY |
                               FILE_FLAG_OPEN_REPARSE_POINT,
                           NULL);
        if (file != INVALID_HANDLE_VALUE) {
            temporary_created = true;
            break;
        }
        if (GetLastError() != ERROR_FILE_EXISTS &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            status = fdn_windows_fs_status(GetLastError());
            goto cleanup;
        }
    }
    while (offset < length) {
        const size_t remaining = length - offset;
        const DWORD requested = remaining > UINT32_MAX
                                    ? UINT32_MAX
                                    : (DWORD)remaining;
        DWORD written = 0;
        if (WriteFile(file, data + offset, requested, &written, NULL) == 0 ||
            written == 0) {
            status = 4;
            goto cleanup;
        }
        offset += (size_t)written;
    }
    if (FlushFileBuffers(file) == 0) {
        status = 4;
        goto cleanup;
    }
    if (CloseHandle(file) == 0) {
        file = INVALID_HANDLE_VALUE;
        status = 4;
        goto cleanup;
    }
    file = INVALID_HANDLE_VALUE;
    if (MoveFileExW(temporary, target,
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        goto cleanup;
    }
    temporary_created = false;
    status = 0;

cleanup:
    if (file != INVALID_HANDLE_VALUE) {
        (void)CloseHandle(file);
    }
    if (temporary_created) {
        (void)DeleteFileW(temporary);
    }
    fdn_dealloc(target);
    fdn_windows_close_directory_guards(guards, guard_count);
    return status;
}

static int32_t fdn_windows_create_root_symbolic_link(
    fdn_fs_root *root, const fdn_string *relative_path,
    const fdn_string *target, bool directory) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    wchar_t *native_target = fdn_windows_path(target);
    HANDLE guards[129];
    size_t guard_count = 0;
    DWORD flags = directory ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
    int32_t status;
    if (path == NULL || native_target == NULL) {
        fdn_dealloc(path);
        fdn_dealloc(native_target);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        fdn_dealloc(native_target);
        return status;
    }
    if (CreateSymbolicLinkW(
            path, native_target,
            flags | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE) == 0) {
        DWORD error = GetLastError();
        if (error == ERROR_INVALID_PARAMETER &&
            CreateSymbolicLinkW(path, native_target, flags) != 0) {
            error = ERROR_SUCCESS;
        }
        status = error == ERROR_SUCCESS ? 0 : fdn_windows_fs_status(error);
    } else {
        status = 0;
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(native_target);
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_remove_root_file(
    fdn_fs_root *root, const fdn_string *relative_path) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    DWORD attributes;
    int32_t status;
    if (path == NULL) {
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        return status;
    }
    attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        status = fdn_windows_fs_status(GetLastError());
    } else if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
               (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        status = 3;
    } else if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        status = RemoveDirectoryW(path) != 0
                     ? 0
                     : fdn_windows_fs_status(GetLastError());
    } else {
        status = DeleteFileW(path) != 0
                     ? 0
                     : fdn_windows_fs_status(GetLastError());
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_remove_root_empty_directory(
    fdn_fs_root *root, const fdn_string *relative_path) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    DWORD attributes;
    int32_t status;
    if (path == NULL) {
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        return status;
    }
    attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        status = fdn_windows_fs_status(GetLastError());
    } else if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
               (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        status = 3;
    } else {
        status = RemoveDirectoryW(path) != 0
                     ? 0
                     : fdn_windows_fs_status(GetLastError());
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_rename_root_entry(
    fdn_fs_root *root, const fdn_string *source,
    const fdn_string *destination) {
    wchar_t *source_path = fdn_windows_join_relative(root->path, source);
    wchar_t *destination_path = fdn_windows_join_relative(root->path, destination);
    HANDLE source_guards[129];
    HANDLE destination_guards[129];
    size_t source_guard_count = 0;
    size_t destination_guard_count = 0;
    DWORD attributes;
    int32_t status;
    if (source_path == NULL || destination_path == NULL) {
        fdn_dealloc(source_path);
        fdn_dealloc(destination_path);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, source, 0, source_guards, &source_guard_count);
    if (status == 0) {
        status = fdn_windows_lock_relative_directories(
            root->path, destination, 0, destination_guards,
            &destination_guard_count);
    }
    if (status != 0) {
        goto cleanup;
    }
    attributes = GetFileAttributesW(source_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        status = fdn_windows_fs_status(GetLastError());
    } else if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        status = 3;
    } else if (MoveFileExW(source_path, destination_path,
                           MOVEFILE_WRITE_THROUGH) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    } else {
        status = 0;
    }

cleanup:
    fdn_windows_close_directory_guards(destination_guards,
                                       destination_guard_count);
    fdn_windows_close_directory_guards(source_guards, source_guard_count);
    fdn_dealloc(destination_path);
    fdn_dealloc(source_path);
    return status;
}

static int32_t fdn_windows_set_root_permissions(
    fdn_fs_root *root, const fdn_string *relative_path,
    uint32_t permissions) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    HANDLE entry = INVALID_HANDLE_VALUE;
    FILE_BASIC_INFO info;
    int32_t status;
    if (path == NULL || permissions > 511) {
        fdn_dealloc(path);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        return status;
    }
    entry = CreateFileW(path, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT |
                            FILE_FLAG_BACKUP_SEMANTICS,
                        NULL);
    if (entry == INVALID_HANDLE_VALUE) {
        status = fdn_windows_fs_status(GetLastError());
    } else if (GetFileInformationByHandleEx(
                   entry, FileBasicInfo, &info, sizeof(info)) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    } else if ((info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        status = 3;
    } else {
        if ((permissions & 0222U) == 0) {
            info.FileAttributes |= FILE_ATTRIBUTE_READONLY;
        } else {
            info.FileAttributes &= ~FILE_ATTRIBUTE_READONLY;
        }
        status = SetFileInformationByHandle(
                     entry, FileBasicInfo, &info, sizeof(info)) != 0
                     ? 0
                     : fdn_windows_fs_status(GetLastError());
    }
    if (entry != INVALID_HANDLE_VALUE) {
        (void)CloseHandle(entry);
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    fdn_dealloc(path);
    return status;
}

static int32_t fdn_windows_set_root_modified(
    fdn_fs_root *root, const fdn_string *relative_path, uint64_t modified) {
    wchar_t *path = fdn_windows_join_relative(root->path, relative_path);
    HANDLE guards[129];
    size_t guard_count = 0;
    HANDLE entry = INVALID_HANDLE_VALUE;
    BY_HANDLE_FILE_INFORMATION info;
    FILETIME value;
    int32_t status;
    if (path == NULL || !fdn_windows_file_time(modified, &value)) {
        fdn_dealloc(path);
        return 3;
    }
    status = fdn_windows_lock_relative_directories(
        root->path, relative_path, 0, guards, &guard_count);
    if (status != 0) {
        fdn_dealloc(path);
        return status;
    }
    entry = CreateFileW(path, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        NULL, OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT |
                            FILE_FLAG_BACKUP_SEMANTICS,
                        NULL);
    fdn_dealloc(path);
    if (entry == INVALID_HANDLE_VALUE) {
        status = fdn_windows_fs_status(GetLastError());
    } else if (GetFileInformationByHandle(entry, &info) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    } else if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        status = 3;
    } else {
        status = SetFileTime(entry, NULL, NULL, &value) != 0
                     ? 0
                     : fdn_windows_fs_status(GetLastError());
    }
    if (entry != INVALID_HANDLE_VALUE) {
        (void)CloseHandle(entry);
    }
    fdn_windows_close_directory_guards(guards, guard_count);
    return status;
}
#endif

#if !defined(_WIN32)
static int32_t fdn_posix_tree_collect(fdn_fs_tree *tree, int directory,
                                      const char *prefix, size_t prefix_length,
                                      size_t depth) {
    DIR *stream;
    struct dirent *entry;
    int duplicated;
    int32_t status = 0;
    if (depth > 128) {
        return 5;
    }
    duplicated = dup(directory);
    if (duplicated < 0) {
        return fdn_fs_status(errno);
    }
    stream = fdopendir(duplicated);
    if (stream == NULL) {
        status = fdn_fs_status(errno);
        (void)close(duplicated);
        return status;
    }
    errno = 0;
    while ((entry = readdir(stream)) != NULL) {
        const size_t name_length = strlen(entry->d_name);
        const size_t separator = prefix_length == 0 ? 0 : 1;
        size_t path_length;
        char *path;
        struct stat info;
        uint32_t kind;
        uint32_t permissions;
        bool executable;
        uint64_t modified;
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        if (!fdn_utf8_valid(entry->d_name, name_length) ||
            prefix_length > SIZE_MAX - separator ||
            prefix_length + separator > SIZE_MAX - name_length) {
            status = 6;
            break;
        }
        path_length = prefix_length + separator + name_length;
        if (path_length > tree->max_path_length) {
            status = 5;
            break;
        }
        path = fdn_alloc(path_length + 1);
        if (prefix_length != 0) {
            (void)memcpy(path, prefix, prefix_length);
            path[prefix_length] = '/';
        }
        (void)memcpy(path + prefix_length + separator, entry->d_name,
                     name_length);
        path[path_length] = '\0';
        if (fstatat(directory, entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
            status = fdn_fs_status(errno);
            fdn_dealloc(path);
            break;
        }
        if (S_ISREG(info.st_mode)) {
            kind = 1;
        } else if (S_ISDIR(info.st_mode)) {
            kind = 2;
        } else if (S_ISLNK(info.st_mode)) {
            kind = 3;
        } else {
            kind = 4;
        }
        executable = (info.st_mode & S_IXUSR) != 0;
        permissions = (uint32_t)(info.st_mode & 0777);
        modified = info.st_mtime < 0 ? 0 : (uint64_t)info.st_mtime;
        const fdn_fs_tree_identity *selected_identity = NULL;
#if defined(__linux__)
        fdn_fs_tree_identity identity;
        if (tree->identities && kind == 1) {
            identity = (fdn_fs_tree_identity){
                (uintmax_t)info.st_dev, (uintmax_t)info.st_ino, (intmax_t)info.st_size,
                (intmax_t)info.st_mtim.tv_sec, (intmax_t)info.st_mtim.tv_nsec,
                (intmax_t)info.st_ctim.tv_sec, (intmax_t)info.st_ctim.tv_nsec
            };
            selected_identity = &identity;
        }
#endif
        status = fdn_fs_tree_append(tree, path, path_length, kind,
                                    executable,
                                    kind != 1 || info.st_size < 0
                                        ? 0
                                        : (uint64_t)info.st_size,
                                    permissions, modified, selected_identity);
        if (status == 0 && kind == 2) {
            int flags = O_RDONLY | O_DIRECTORY;
            int child;
#if defined(O_CLOEXEC)
            flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
            flags |= O_NOFOLLOW;
#endif
            child = openat(directory, entry->d_name, flags);
            if (child < 0) {
                status = errno == ELOOP ? 3 : fdn_fs_status(errno);
            } else {
                status = fdn_posix_tree_collect(tree, child, path,
                                                path_length, depth + 1);
                (void)close(child);
            }
        }
        fdn_dealloc(path);
        if (status != 0) {
            break;
        }
        errno = 0;
    }
    if (status == 0 && errno != 0) {
        status = fdn_fs_status(errno);
    }
    if (closedir(stream) != 0 && status == 0) {
        status = fdn_fs_status(errno);
    }
    return status;
}

static int fdn_posix_open_relative_file(int root, const fdn_string *path) {
    char *copy;
    char *current_component;
    int current;
    if (!fdn_fs_relative_path_valid(path) || path->length == SIZE_MAX) {
        errno = EINVAL;
        return -1;
    }
    copy = fdn_alloc(path->length + 1);
    (void)memcpy(copy, path->data, path->length);
    copy[path->length] = '\0';
    current = dup(root);
    if (current < 0) {
        fdn_dealloc(copy);
        return -1;
    }
    current_component = copy;
    while (current_component != NULL) {
        char *separator = strchr(current_component, '/');
        int flags = O_RDONLY;
        int next;
        if (separator != NULL) {
            *separator = '\0';
            flags |= O_DIRECTORY;
        }
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        next = openat(current, current_component, flags);
        if (next < 0) {
            const int open_error = errno;
            (void)close(current);
            fdn_dealloc(copy);
            errno = open_error;
            return -1;
        }
        (void)close(current);
        current = next;
        current_component = separator == NULL ? NULL : separator + 1;
    }
    fdn_dealloc(copy);
    return current;
}

static int32_t fdn_posix_open_directory_path(int root, const char *path,
                                             int create, int *result) {
    char *copy;
    char *component;
    int current;
    if (result == NULL) {
        return 4;
    }
    *result = -1;
    if (path == NULL || path[0] == '\0') {
        current = dup(root);
        if (current < 0) {
            return fdn_fs_status(errno);
        }
        *result = current;
        return 0;
    }
    copy = fdn_alloc(strlen(path) + 1);
    (void)strcpy(copy, path);
    current = dup(root);
    if (current < 0) {
        fdn_dealloc(copy);
        return fdn_fs_status(errno);
    }
    component = copy;
    while (component != NULL) {
        char *separator = strchr(component, '/');
        struct stat info;
        int flags = O_RDONLY | O_DIRECTORY;
        int next;
        if (separator != NULL) {
            *separator = '\0';
        }
        if (create != 0 && mkdirat(current, component, S_IRWXU | S_IRGRP |
                                                        S_IXGRP | S_IROTH |
                                                        S_IXOTH) != 0 &&
            errno != EEXIST) {
            const int32_t status = fdn_fs_status(errno);
            (void)close(current);
            fdn_dealloc(copy);
            return status;
        }
        if (fstatat(current, component, &info, AT_SYMLINK_NOFOLLOW) != 0) {
            const int stat_error = errno;
            const int32_t status = fdn_fs_status(stat_error);
            (void)close(current);
            fdn_dealloc(copy);
            return status;
        }
        if (!S_ISDIR(info.st_mode)) {
            (void)close(current);
            fdn_dealloc(copy);
            return 3;
        }
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        next = openat(current, component, flags);
        if (next < 0) {
            const int open_error = errno;
            const int32_t status = open_error == ELOOP
                                       ? 3
                                       : fdn_fs_status(open_error);
            (void)close(current);
            fdn_dealloc(copy);
            return status;
        }
        (void)close(current);
        current = next;
        component = separator == NULL ? NULL : separator + 1;
    }
    fdn_dealloc(copy);
    *result = current;
    return 0;
}

static int32_t fdn_posix_open_root_parent(
    int root, const fdn_string *path, int create, int *directory,
    char **path_copy, char **name) {
    char *copy;
    char *separator;
    int32_t status;
    if (directory == NULL || path_copy == NULL || name == NULL ||
        !fdn_fs_relative_path_valid(path) || path->length == SIZE_MAX) {
        return 3;
    }
    *directory = -1;
    *path_copy = NULL;
    *name = NULL;
    copy = fdn_alloc(path->length + 1);
    (void)memcpy(copy, path->data, path->length);
    copy[path->length] = '\0';
    separator = strrchr(copy, '/');
    if (separator == NULL) {
        *name = copy;
        status = fdn_posix_open_directory_path(root, "", create, directory);
    } else {
        *separator = '\0';
        *name = separator + 1;
        status = fdn_posix_open_directory_path(root, copy, create, directory);
    }
    if (status != 0) {
        fdn_dealloc(copy);
        *name = NULL;
        return status;
    }
    *path_copy = copy;
    return 0;
}

static int32_t fdn_posix_read_symbolic_link_at(
    int parent, const char *name, uint64_t max_length,
    fdn_string *target, bool *directory) {
    struct stat info;
    size_t limit = max_length > SIZE_MAX - 1
                       ? SIZE_MAX - 1
                       : (size_t)max_length;
    size_t capacity;
    char *buffer = NULL;
    int32_t status;
    if (target == NULL || directory == NULL) {
        return 4;
    }
    fdn_string_drop(target);
    *target = fdn_string_static("", 0);
    *directory = false;
    if (fstatat(parent, name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    if (!S_ISLNK(info.st_mode)) {
        status = 3;
        goto cleanup;
    }
    capacity = info.st_size > 0 && (uint64_t)info.st_size < max_length
                   ? (size_t)info.st_size
                   : limit < 256 ? limit : 256;
    for (;;) {
        const size_t request = capacity + 1;
        ssize_t length;
        if (request == 0) {
            status = 5;
            break;
        }
        buffer = fdn_alloc(request);
        length = readlinkat(parent, name, buffer, request);
        if (length < 0) {
            status = fdn_fs_status(errno);
            break;
        }
        if ((size_t)length <= capacity &&
            (size_t)length < request) {
            if (!fdn_utf8_valid(buffer, (size_t)length)) {
                status = 6;
                break;
            }
            *target = fdn_string_copy(buffer, (size_t)length);
            status = 0;
            break;
        }
        fdn_dealloc(buffer);
        buffer = NULL;
        if (capacity == limit) {
            status = 5;
            break;
        }
        capacity = capacity > limit / 2 ? limit : capacity * 2;
        if (capacity == 0) {
            capacity = limit < 256 ? limit : 256;
        }
    }

cleanup:
    fdn_dealloc(buffer);
    return status;
}

static int32_t fdn_posix_read_symbolic_link(
    int root, const fdn_string *relative_path, uint64_t max_length,
    fdn_string *target, bool *directory) {
    int parent = -1;
    char *copy = NULL;
    char *name = NULL;
    int32_t status = fdn_posix_open_root_parent(root, relative_path, 0, &parent,
                                                &copy, &name);
    if (status != 0) {
        return status;
    }
    status = fdn_posix_read_symbolic_link_at(parent, name, max_length, target, directory);
    (void)close(parent);
    fdn_dealloc(copy);
    return status;
}

static int32_t fdn_posix_read_file(int file, uint64_t max_length,
                                   uint64_t *bytes_handle) {
    uint8_t *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    const size_t limit = max_length > SIZE_MAX ? SIZE_MAX : (size_t)max_length;
    struct stat info;
    int32_t status = 0;
    if (bytes_handle == NULL) {
        return 4;
    }
    *bytes_handle = 0;
    if (fstat(file, &info) != 0) {
        return fdn_fs_status(errno);
    }
    if (!S_ISREG(info.st_mode)) {
        return 3;
    }
    if (info.st_size < 0 || (uint64_t)info.st_size > max_length) {
        return 5;
    }
    capacity = (size_t)info.st_size;
    if (capacity != 0) {
        data = fdn_alloc(capacity);
    }
    for (;;) {
        ssize_t count;
        if (length == capacity) {
            uint8_t probe;
            count = read(file, &probe, 1);
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count < 0) {
                status = fdn_fs_status(errno);
            } else if (count > 0) {
                status = 5;
            }
            break;
        }
        count = read(file, data + length, capacity - length);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            status = fdn_fs_status(errno);
            break;
        }
        if (count == 0) {
            break;
        }
        length += (size_t)count;
    }
    if (status != 0) {
        if (data != NULL) {
            (void)memset(data, 0, capacity);
            fdn_dealloc(data);
        }
        return status;
    }
    if (length > limit || fdn_bytes_adopt(data, length, capacity, bytes_handle) != 0) {
        if (data != NULL) {
            (void)memset(data, 0, capacity);
            fdn_dealloc(data);
        }
        return 5;
    }
    return 0;
}

static int32_t fdn_posix_write_root_file(fdn_fs_root *root,
                                         const fdn_string *path,
                                         uint64_t bytes_handle,
                                         uint32_t permissions,
                                         bool durable) {
    static atomic_uint_fast64_t sequence = 0;
    const uint8_t *data;
    size_t length;
    char *copy;
    char *name;
    char *separator;
    int directory = -1;
    int file = -1;
    char temporary[96];
    size_t offset = 0;
    int32_t status;
    struct stat existing;
    if (!fdn_fs_relative_path_valid(path) || permissions > 511 ||
        fdn_bytes_view(bytes_handle, &data, &length) != 0) {
        return 3;
    }
    temporary[0] = '\0';
    copy = fdn_alloc(path->length + 1);
    (void)memcpy(copy, path->data, path->length);
    copy[path->length] = '\0';
    separator = strrchr(copy, '/');
    if (separator == NULL) {
        name = copy;
        status = fdn_posix_open_directory_path(root->descriptor, "", 1,
                                               &directory);
    } else {
        *separator = '\0';
        name = separator + 1;
        status = fdn_posix_open_directory_path(root->descriptor, copy, 1,
                                               &directory);
    }
    if (status != 0) {
        fdn_dealloc(copy);
        return status;
    }
    {
        const int existing_result =
            fstatat(directory, name, &existing, AT_SYMLINK_NOFOLLOW);
        const int existing_error = errno;
        if (existing_result == 0 && !S_ISREG(existing.st_mode)) {
            status = 3;
            goto cleanup;
        }
        if (existing_result != 0 && existing_error != ENOENT) {
            status = fdn_fs_status(existing_error);
            goto cleanup;
        }
    }
    for (;;) {
        const uint64_t current = atomic_fetch_add_explicit(
            &sequence, 1, memory_order_relaxed);
        const int written = snprintf(temporary, sizeof(temporary),
                                     ".foundation-%ld-%" PRIu64 ".tmp",
                                     (long)getpid(), current);
        int flags = O_WRONLY | O_CREAT | O_EXCL;
        if (written < 0 || (size_t)written >= sizeof(temporary)) {
            status = 4;
            goto cleanup;
        }
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        file = openat(directory, temporary, flags,
                      S_IRUSR | S_IWUSR);
        if (file >= 0) {
            break;
        }
        if (errno != EEXIST) {
            status = fdn_fs_status(errno);
            goto cleanup;
        }
    }
    while (offset < length) {
        const size_t remaining = length - offset;
        const size_t requested = remaining > (size_t)INT_MAX
                                     ? (size_t)INT_MAX
                                     : remaining;
        const ssize_t written = write(file, data + offset, requested);
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            status = written < 0 ? fdn_fs_status(errno) : 4;
            goto cleanup;
        }
        offset += (size_t)written;
    }
    if (fchmod(file, (mode_t)permissions) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    if (durable && fsync(file) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    if (close(file) != 0) {
        file = -1;
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    file = -1;
    if (renameat(directory, temporary, directory, name) != 0 ||
        (durable && fsync(directory) != 0
#if defined(__APPLE__)
         && errno != EINVAL && errno != ENOTSUP
#endif
         )) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    temporary[0] = '\0';
    status = 0;

cleanup:
    if (file >= 0) {
        (void)close(file);
    }
    if (temporary[0] != '\0') {
        (void)unlinkat(directory, temporary, 0);
    }
    (void)close(directory);
    fdn_dealloc(copy);
    return status;
}

static int32_t fdn_posix_create_root_symbolic_link(
    fdn_fs_root *root, const fdn_string *relative_path,
    const fdn_string *target) {
    int parent = -1;
    char *copy = NULL;
    char *name = NULL;
    char *native_target;
    int32_t status;
    if (!fdn_valid_path(target)) {
        return 3;
    }
    native_target = fdn_native_path(target);
    if (native_target == NULL) {
        return 3;
    }
    status = fdn_posix_open_root_parent(root->descriptor, relative_path, 0,
                                        &parent, &copy, &name);
    if (status == 0 && symlinkat(native_target, parent, name) != 0) {
        status = fdn_fs_status(errno);
    }
    if (parent >= 0) {
        (void)close(parent);
    }
    fdn_dealloc(copy);
    fdn_dealloc(native_target);
    return status;
}

static int32_t fdn_posix_create_root_directory_entry(
    fdn_fs_root *root, const fdn_string *relative_path,
    uint32_t permissions) {
    int parent = -1;
    int directory = -1;
    char *copy = NULL;
    char *name = NULL;
    int32_t status;
    if (permissions > 511) {
        return 3;
    }
    status = fdn_posix_open_root_parent(
        root->descriptor, relative_path, 0, &parent, &copy, &name);
    if (status == 0) {
        if (mkdirat(parent, name, (mode_t)permissions) != 0) {
            status = fdn_fs_status(errno);
        } else {
            directory = openat(parent, name,
                               O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (directory < 0 || fchmod(directory, (mode_t)permissions) != 0) {
                status = fdn_fs_status(errno);
                if (directory >= 0) {
                    (void)close(directory);
                    directory = -1;
                }
                (void)unlinkat(parent, name, AT_REMOVEDIR);
            }
        }
    }
    if (directory >= 0) {
        (void)close(directory);
    }
    if (parent >= 0) {
        (void)close(parent);
    }
    fdn_dealloc(copy);
    return status;
}

static int32_t fdn_posix_remove_root_entry(
    fdn_fs_root *root, const fdn_string *relative_path, bool directory) {
    int parent = -1;
    char *copy = NULL;
    char *name = NULL;
    struct stat info;
    int32_t status = fdn_posix_open_root_parent(
        root->descriptor, relative_path, 0, &parent, &copy, &name);
    if (status != 0) {
        return status;
    }
    if (fstatat(parent, name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
        status = fdn_fs_status(errno);
    } else if (directory ? !S_ISDIR(info.st_mode) || S_ISLNK(info.st_mode)
                         : S_ISDIR(info.st_mode) && !S_ISLNK(info.st_mode)) {
        status = 3;
    } else if (unlinkat(parent, name, directory ? AT_REMOVEDIR : 0) != 0) {
        status = fdn_fs_status(errno);
    }
    (void)close(parent);
    fdn_dealloc(copy);
    return status;
}

static int32_t fdn_posix_rename_root_entry(
    fdn_fs_root *root, const fdn_string *source,
    const fdn_string *destination) {
    int source_parent = -1;
    int destination_parent = -1;
    char *source_copy = NULL;
    char *destination_copy = NULL;
    char *source_name = NULL;
    char *destination_name = NULL;
    struct stat info;
    int32_t status = fdn_posix_open_root_parent(
        root->descriptor, source, 0, &source_parent, &source_copy,
        &source_name);
    if (status != 0) {
        return status;
    }
    status = fdn_posix_open_root_parent(
        root->descriptor, destination, 0, &destination_parent,
        &destination_copy, &destination_name);
    if (status != 0) {
        goto cleanup;
    }
    if (fstatat(source_parent, source_name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
        status = fdn_fs_status(errno);
    } else if (S_ISLNK(info.st_mode)) {
        status = 3;
    } else {
#if defined(__linux__) && defined(SYS_renameat2)
        if (syscall(SYS_renameat2, source_parent, source_name,
                    destination_parent, destination_name,
                    RENAME_NOREPLACE) == 0) {
            status = 0;
        } else if (errno == ENOSYS || errno == EINVAL ||
                   errno == EOPNOTSUPP) {
            status = 10;
        } else {
            status = fdn_fs_status(errno);
        }
#elif defined(__APPLE__)
        if (renameatx_np(source_parent, source_name, destination_parent,
                         destination_name, RENAME_EXCL) == 0) {
            status = 0;
        } else if (errno == ENOTSUP || errno == EOPNOTSUPP) {
            status = 10;
        } else {
            status = fdn_fs_status(errno);
        }
#else
        status = 10;
#endif
    }

cleanup:
    if (destination_parent >= 0) {
        (void)close(destination_parent);
    }
    if (source_parent >= 0) {
        (void)close(source_parent);
    }
    fdn_dealloc(destination_copy);
    fdn_dealloc(source_copy);
    return status;
}

static int32_t fdn_posix_open_root_metadata(
    fdn_fs_root *root, const fdn_string *relative_path, int *entry) {
    int parent = -1;
    char *copy = NULL;
    char *name = NULL;
    struct stat info;
    int flags = O_RDONLY;
    int32_t status = fdn_posix_open_root_parent(
        root->descriptor, relative_path, 0, &parent, &copy, &name);
    if (entry == NULL) {
        if (status == 0) {
            (void)close(parent);
            fdn_dealloc(copy);
        }
        return 4;
    }
    *entry = -1;
    if (status != 0) {
        return status;
    }
    if (fstatat(parent, name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    if (!S_ISREG(info.st_mode) && !S_ISDIR(info.st_mode)) {
        status = 3;
        goto cleanup;
    }
    if (S_ISDIR(info.st_mode)) {
        flags |= O_DIRECTORY;
    }
#if defined(O_CLOEXEC)
    flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
    flags |= O_NOFOLLOW;
#endif
    *entry = openat(parent, name, flags);
    if (*entry < 0) {
        status = errno == ELOOP ? 3 : fdn_fs_status(errno);
    }

cleanup:
    (void)close(parent);
    fdn_dealloc(copy);
    return status;
}

static int32_t fdn_posix_set_root_permissions(
    fdn_fs_root *root, const fdn_string *relative_path,
    uint32_t permissions) {
    int entry = -1;
    int32_t status;
    if (permissions > 511) {
        return 3;
    }
    status = fdn_posix_open_root_metadata(root, relative_path, &entry);
    if (status == 0 && fchmod(entry, (mode_t)permissions) != 0) {
        status = fdn_fs_status(errno);
    }
    if (entry >= 0) {
        (void)close(entry);
    }
    return status;
}

static int32_t fdn_posix_set_root_modified(
    fdn_fs_root *root, const fdn_string *relative_path, uint64_t modified) {
    int entry = -1;
    const time_t seconds = (time_t)modified;
    struct timespec times[2];
    int32_t status;
    if (seconds < (time_t)0 || (uint64_t)seconds != modified) {
        return 3;
    }
    status = fdn_posix_open_root_metadata(root, relative_path, &entry);
    if (status != 0) {
        return status;
    }
    times[0].tv_sec = 0;
    times[0].tv_nsec = UTIME_OMIT;
    times[1].tv_sec = seconds;
    times[1].tv_nsec = 0;
    if (futimens(entry, times) != 0) {
        status = fdn_fs_status(errno);
    }
    (void)close(entry);
    return status;
}
#endif

static int32_t fdn_fs_tree_open(const fdn_string *path, bool identities,
                                        uint64_t max_entries,
                                        uint64_t max_path_length,
                                        uint64_t *handle) {
    fdn_fs_tree *tree;
    if (handle == NULL) {
        return 4;
    }
    *handle = 0;
    if (max_entries == 0 || max_entries > SIZE_MAX ||
        max_path_length == 0 || max_path_length > SIZE_MAX) {
        return 5;
    }
    tree = fdn_alloc(sizeof(*tree));
    (void)memset(tree, 0, sizeof(*tree));
    tree->max_entries = (size_t)max_entries;
    tree->max_path_length = (size_t)max_path_length;
#if defined(__linux__)
    tree->identities = identities;
#else
    (void)identities;
#endif
#if defined(_WIN32)
    {
        int32_t status;
        tree->root = fdn_windows_path(path);
        tree->root_handle = INVALID_HANDLE_VALUE;
        if (tree->root == NULL) {
            fdn_fs_tree_release(tree);
            return 3;
        }
        tree->root_handle = fdn_windows_open_directory_guard(tree->root);
        if (tree->root_handle == INVALID_HANDLE_VALUE) {
            status = fdn_windows_fs_status(GetLastError());
            fdn_fs_tree_release(tree);
            return status;
        }
        status = fdn_windows_tree_collect(tree, tree->root, "", 0, 0);
        if (status != 0) {
            fdn_fs_tree_release(tree);
            return status;
        }
    }
#else
    {
        char *native_path = fdn_native_path(path);
        int flags = O_RDONLY | O_DIRECTORY;
        int32_t status;
        struct stat info;
        tree->root = -1;
        if (native_path == NULL) {
            fdn_fs_tree_release(tree);
            return 3;
        }
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        tree->root = open(native_path, flags);
        fdn_dealloc(native_path);
        if (tree->root < 0) {
            status = errno == ELOOP ? 3 : fdn_fs_status(errno);
            fdn_fs_tree_release(tree);
            return status;
        }
        if (fstat(tree->root, &info) != 0 || !S_ISDIR(info.st_mode)) {
            fdn_fs_tree_release(tree);
            return 3;
        }
        status = fdn_posix_tree_collect(tree, tree->root, "", 0, 0);
        if (status != 0) {
            fdn_fs_tree_release(tree);
            return status;
        }
    }
#endif
    if (tree->count > 1) {
        qsort(tree->entries, tree->count, sizeof(*tree->entries),
              fdn_fs_tree_entry_compare);
    }
    *handle = (uint64_t)(uintptr_t)tree;
    fdn_handle_count_add(&fdn_live_directory_count);
    return 0;
}

int32_t foundation_runtime_fs_tree_open(const fdn_string *path,
                                        uint64_t max_entries,
                                        uint64_t max_path_length,
                                        uint64_t *handle) {
    return fdn_fs_tree_open(path, false, max_entries, max_path_length, handle);
}

int32_t foundation_runtime_fs_tree_open_identities(const fdn_string *path,
                                                   uint64_t max_entries,
                                                   uint64_t max_path_length,
                                                   uint64_t *handle) {
    return fdn_fs_tree_open(path, true, max_entries, max_path_length, handle);
}

bool foundation_runtime_fs_tree_current_identity(uint64_t handle, fdn_string *output) {
    const fdn_fs_tree *tree = (const fdn_fs_tree *)(uintptr_t)handle;
    if (tree == NULL || !tree->identities || tree->cursor == 0 || output == NULL) {
        return false;
    }
    const fdn_fs_tree_entry *entry = &tree->entries[tree->cursor - 1];
    if (entry->kind != 1) return false;
    fdn_fs_tree_identity identity;
    (void)memcpy(&identity, entry->path + entry->path_length + 1, sizeof(identity));
    char stamp[192];
    const int size = snprintf(stamp, sizeof(stamp), "%ju:%ju:%jd:%jd:%jd:%jd:%jd",
                              identity.device, identity.inode, identity.size,
                              identity.modified_seconds, identity.modified_nanoseconds,
                              identity.changed_seconds, identity.changed_nanoseconds);
    if (size <= 0 || (size_t)size >= sizeof(stamp)) return false;
    fdn_string_drop(output);
    *output = fdn_string_copy(stamp, (size_t)size);
    return true;
}

int32_t foundation_runtime_fs_tree_next_metadata(
    uint64_t handle, fdn_string *path, uint32_t *kind, bool *executable,
    uint64_t *size, uint32_t *permissions, uint64_t *modified) {
    fdn_fs_tree *tree = (fdn_fs_tree *)(uintptr_t)handle;
    const fdn_fs_tree_entry *entry;
    if (tree == NULL || path == NULL || kind == NULL || executable == NULL ||
        size == NULL || permissions == NULL || modified == NULL) {
        return 4;
    }
    fdn_string_drop(path);
    *path = fdn_string_static("", 0);
    *kind = 0;
    *executable = false;
    *size = 0;
    *permissions = 0;
    *modified = 0;
    if (tree->cursor >= tree->count) {
        return 0;
    }
    entry = &tree->entries[tree->cursor++];
    *path = fdn_string_copy(entry->path, entry->path_length);
    *kind = entry->kind;
    *executable = entry->executable;
    *size = entry->size;
    *permissions = entry->permissions;
    *modified = entry->modified;
    return 1;
}

int32_t foundation_runtime_fs_tree_next(uint64_t handle, fdn_string *path,
                                        uint32_t *kind, bool *executable,
                                        uint64_t *size) {
    uint32_t permissions = 0;
    uint64_t modified = 0;
    return foundation_runtime_fs_tree_next_metadata(
        handle, path, kind, executable, size, &permissions, &modified);
}

int32_t foundation_runtime_fs_tree_read(uint64_t handle,
                                        const fdn_string *relative_path,
                                        uint64_t max_length,
                                        uint64_t *bytes_handle) {
    fdn_fs_tree *tree = (fdn_fs_tree *)(uintptr_t)handle;
    if (tree == NULL || bytes_handle == NULL) {
        return 4;
    }
    *bytes_handle = 0;
#if defined(_WIN32)
    return fdn_windows_read_tree_file(tree->root, relative_path,
                                      max_length, bytes_handle);
#else
    {
        const int file = fdn_posix_open_relative_file(tree->root,
                                                      relative_path);
        int32_t status;
        if (file < 0) {
            return errno == ELOOP ? 3 : fdn_fs_status(errno);
        }
        status = fdn_posix_read_file(file, max_length, bytes_handle);
        if (close(file) != 0 && status == 0) {
            status = fdn_fs_status(errno);
        }
        return status;
    }
#endif
}

int32_t foundation_runtime_fs_read_link(const fdn_string *path,
                                        uint64_t max_length,
                                        fdn_string *target) {
    bool directory = false;
    int32_t status;
#if defined(_WIN32)
    wchar_t *native_path = fdn_windows_path(path);
    if (native_path == NULL) {
        return 3;
    }
    status = fdn_windows_read_symbolic_link_path(
        native_path, max_length, target, &directory);
#else
    char *native_path = fdn_native_path(path);
    if (native_path == NULL) {
        return 3;
    }
    status = fdn_posix_read_symbolic_link_at(
        AT_FDCWD, native_path, max_length, target, &directory);
#endif
    fdn_dealloc(native_path);
    return status;
}

int32_t foundation_runtime_fs_tree_read_symbolic_link(
    uint64_t handle, const fdn_string *relative_path, uint64_t max_length,
    fdn_string *target, bool *directory) {
    fdn_fs_tree *tree = (fdn_fs_tree *)(uintptr_t)handle;
    if (tree == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_read_symbolic_link(tree->root, relative_path,
                                          max_length, target, directory);
#else
    return fdn_posix_read_symbolic_link(tree->root, relative_path,
                                        max_length, target, directory);
#endif
}

int32_t foundation_runtime_fs_tree_close(uint64_t *handle) {
    fdn_fs_tree *tree;
    if (handle == NULL) {
        return 4;
    }
    tree = (fdn_fs_tree *)(uintptr_t)*handle;
    *handle = 0;
    if (tree == NULL) {
        return 0;
    }
    fdn_fs_tree_release(tree);
    fdn_handle_count_remove(&fdn_live_directory_count);
    return 0;
}

int32_t foundation_runtime_fs_root_open(const fdn_string *path,
                                        uint64_t *handle) {
    fdn_fs_root *root;
    int32_t status;
    if (handle == NULL) {
        return 4;
    }
    *handle = 0;
    status = foundation_runtime_fs_create_private_directory(path);
    if (status != 0) {
        return status;
    }
    root = fdn_alloc(sizeof(*root));
#if defined(_WIN32)
    root->path = fdn_windows_path(path);
    root->directory = INVALID_HANDLE_VALUE;
    if (root->path == NULL) {
        fdn_dealloc(root);
        return 3;
    }
    root->directory = fdn_windows_open_directory_guard(root->path);
    if (root->directory == INVALID_HANDLE_VALUE) {
        status = fdn_windows_fs_status(GetLastError());
        fdn_dealloc(root->path);
        fdn_dealloc(root);
        return status;
    }
#else
    {
        char *native_path = fdn_native_path(path);
        int flags = O_RDONLY | O_DIRECTORY;
        struct stat info;
        if (native_path == NULL) {
            fdn_dealloc(root);
            return 3;
        }
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        root->descriptor = open(native_path, flags);
        fdn_dealloc(native_path);
        if (root->descriptor < 0) {
            status = errno == ELOOP ? 3 : fdn_fs_status(errno);
            fdn_dealloc(root);
            return status;
        }
        if (fstat(root->descriptor, &info) != 0 || !S_ISDIR(info.st_mode)) {
            (void)close(root->descriptor);
            fdn_dealloc(root);
            return 3;
        }
    }
#endif
    *handle = (uint64_t)(uintptr_t)root;
    fdn_handle_count_add(&fdn_live_directory_count);
    return 0;
}

int32_t foundation_runtime_fs_root_create_directory(
    uint64_t handle, const fdn_string *relative_path) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL || !fdn_fs_relative_path_valid(relative_path)) {
        return 3;
    }
#if defined(_WIN32)
    return fdn_windows_create_root_directory(root, relative_path);
#else
    {
        char *path = fdn_native_path(relative_path);
        int directory = -1;
        int32_t status;
        if (path == NULL) {
            return 3;
        }
        status = fdn_posix_open_directory_path(root->descriptor, path, 1,
                                               &directory);
        fdn_dealloc(path);
        if (directory >= 0) {
            if (fchmod(directory, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH |
                                      S_IXOTH) != 0 && status == 0) {
                status = fdn_fs_status(errno);
            }
            (void)close(directory);
        }
        return status;
    }
#endif
}

int32_t foundation_runtime_fs_root_create_directory_entry(
    uint64_t handle, const fdn_string *relative_path,
    uint32_t permissions) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL || !fdn_fs_relative_path_valid(relative_path)) {
        return 3;
    }
#if defined(_WIN32)
    return fdn_windows_create_root_directory_entry(
        root, relative_path, permissions);
#else
    return fdn_posix_create_root_directory_entry(
        root, relative_path, permissions);
#endif
}

int32_t foundation_runtime_fs_root_write_file(
    uint64_t handle, const fdn_string *relative_path, uint64_t bytes_handle,
    uint32_t permissions) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_write_root_file(root, relative_path, bytes_handle,
                                       permissions);
#else
    return fdn_posix_write_root_file(root, relative_path, bytes_handle,
                                     permissions, true);
#endif
}

int32_t foundation_runtime_fs_root_write_cache_file(
    uint64_t handle, const fdn_string *relative_path, uint64_t bytes_handle) {
#if defined(_WIN32)
    return foundation_runtime_fs_root_write_file(handle, relative_path, bytes_handle, 0600);
#else
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
    return fdn_posix_write_root_file(root, relative_path, bytes_handle, 0600, false);
#endif
}

int32_t foundation_runtime_fs_root_create_symbolic_link(
    uint64_t handle, const fdn_string *relative_path,
    const fdn_string *target, bool directory) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_create_root_symbolic_link(
        root, relative_path, target, directory);
#else
    (void)directory;
    return fdn_posix_create_root_symbolic_link(root, relative_path, target);
#endif
}

int32_t foundation_runtime_fs_root_remove_file(
    uint64_t handle, const fdn_string *relative_path) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_remove_root_file(root, relative_path);
#else
    return fdn_posix_remove_root_entry(root, relative_path, false);
#endif
}

int32_t foundation_runtime_fs_root_remove_empty_directory(
    uint64_t handle, const fdn_string *relative_path) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_remove_root_empty_directory(root, relative_path);
#else
    return fdn_posix_remove_root_entry(root, relative_path, true);
#endif
}

int32_t foundation_runtime_fs_root_rename(
    uint64_t handle, const fdn_string *source,
    const fdn_string *destination) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL || !fdn_fs_relative_path_valid(source) ||
        !fdn_fs_relative_path_valid(destination)) {
        return 3;
    }
#if defined(_WIN32)
    return fdn_windows_rename_root_entry(root, source, destination);
#else
    return fdn_posix_rename_root_entry(root, source, destination);
#endif
}

int32_t foundation_runtime_fs_root_set_permissions(
    uint64_t handle, const fdn_string *relative_path,
    uint32_t permissions) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_set_root_permissions(root, relative_path, permissions);
#else
    return fdn_posix_set_root_permissions(root, relative_path, permissions);
#endif
}

int32_t foundation_runtime_fs_root_set_modified(
    uint64_t handle, const fdn_string *relative_path, uint64_t modified) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)handle;
    if (root == NULL) {
        return 4;
    }
#if defined(_WIN32)
    return fdn_windows_set_root_modified(root, relative_path, modified);
#else
    return fdn_posix_set_root_modified(root, relative_path, modified);
#endif
}

int32_t foundation_runtime_fs_root_close(uint64_t *handle) {
    fdn_fs_root *root;
    int32_t status = 0;
    if (handle == NULL) {
        return 4;
    }
    root = (fdn_fs_root *)(uintptr_t)*handle;
    *handle = 0;
    if (root == NULL) {
        return 0;
    }
#if defined(_WIN32)
    if (CloseHandle(root->directory) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    }
    fdn_dealloc(root->path);
#else
    if (close(root->descriptor) != 0) {
        status = fdn_fs_status(errno);
    }
#endif
    fdn_dealloc(root);
    fdn_handle_count_remove(&fdn_live_directory_count);
    return status;
}

#if defined(_WIN32)
static int32_t fdn_windows_file_adopt(HANDLE handle, uint32_t mode,
                                      uint64_t *result) {
    BY_HANDLE_FILE_INFORMATION info;
    fdn_fs_file *file;
    if (GetFileType(handle) != FILE_TYPE_DISK) {
        (void)CloseHandle(handle);
        return 3;
    }
    if (GetFileInformationByHandle(handle, &info) == 0) {
        const int32_t status = fdn_windows_fs_status(GetLastError());
        (void)CloseHandle(handle);
        return status;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        (void)CloseHandle(handle);
        return 9;
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        (void)CloseHandle(handle);
        return 3;
    }
    file = fdn_alloc(sizeof(*file));
    file->handle = handle;
    file->readable = mode == 1;
    file->writable = mode == 2 || mode == 3 || mode == 4;
    *result = (uint64_t)(uintptr_t)file;
    return 0;
}

static int32_t fdn_windows_file_open_path(const wchar_t *path, uint32_t mode,
                                          uint64_t *result) {
    const DWORD access = mode == 1 ? GENERIC_READ : GENERIC_WRITE;
    const DWORD creation = mode == 1 ? OPEN_EXISTING
                                     : mode == 2 ? OPEN_ALWAYS
                                     : mode == 3 ? CREATE_ALWAYS : CREATE_NEW;
    HANDLE handle;
    if (mode < 1 || mode > 4) {
        return 3;
    }
    handle = CreateFileW(path, access,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, creation,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT |
                             FILE_FLAG_SEQUENTIAL_SCAN,
                         NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return fdn_windows_fs_status(GetLastError());
    }
    return fdn_windows_file_adopt(handle, mode, result);
}
#else
static int32_t fdn_posix_file_adopt(int descriptor, uint32_t mode,
                                    uint64_t *result) {
    struct stat info;
    fdn_fs_file *file;
    int flags;
    if (fstat(descriptor, &info) != 0) {
        const int32_t status = fdn_fs_status(errno);
        (void)close(descriptor);
        return status;
    }
    if (!S_ISREG(info.st_mode)) {
        const int32_t status = S_ISDIR(info.st_mode) ? 9 : 3;
        (void)close(descriptor);
        return status;
    }
    flags = fcntl(descriptor, F_GETFL);
    if (flags < 0 || fcntl(descriptor, F_SETFL, flags & ~O_NONBLOCK) != 0) {
        const int32_t status = fdn_fs_status(errno);
        (void)close(descriptor);
        return status;
    }
    file = fdn_alloc(sizeof(*file));
    file->descriptor = descriptor;
    file->readable = mode == 1;
    file->writable = mode == 2 || mode == 3 || mode == 4;
    *result = (uint64_t)(uintptr_t)file;
    return 0;
}

static int fdn_posix_file_flags(uint32_t mode) {
    int flags;
    if (mode == 1) {
        flags = O_RDONLY;
    } else if (mode == 2) {
        flags = O_WRONLY | O_CREAT;
    } else if (mode == 3) {
        flags = O_WRONLY | O_CREAT | O_TRUNC;
    } else if (mode == 4) {
        flags = O_WRONLY | O_CREAT | O_EXCL;
    } else {
        return -1;
    }
    flags |= O_NONBLOCK;
#if defined(O_CLOEXEC)
    flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
    flags |= O_NOFOLLOW;
#endif
    return flags;
}

static int32_t fdn_posix_file_open_path(const char *path, uint32_t mode,
                                        uint64_t *result) {
    const int flags = fdn_posix_file_flags(mode);
    int descriptor;
    if (flags < 0) {
        return 3;
    }
    descriptor = open(path, flags, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    if (descriptor < 0) {
        return errno == ELOOP ? 3 : fdn_fs_status(errno);
    }
    return fdn_posix_file_adopt(descriptor, mode, result);
}

static int32_t fdn_posix_root_file_open(fdn_fs_root *root,
                                        const fdn_string *path,
                                        uint32_t mode,
                                        uint64_t *result) {
    char *copy;
    char *name;
    char *separator;
    int directory = -1;
    int descriptor;
    int flags;
    int32_t status;
    if (!fdn_fs_relative_path_valid(path) || path->length == SIZE_MAX) {
        return 3;
    }
    flags = fdn_posix_file_flags(mode);
    if (flags < 0) {
        return 3;
    }
    copy = fdn_alloc(path->length + 1);
    (void)memcpy(copy, path->data, path->length);
    copy[path->length] = '\0';
    separator = strrchr(copy, '/');
    if (separator == NULL) {
        name = copy;
        status = fdn_posix_open_directory_path(root->descriptor, "", 0,
                                               &directory);
    } else {
        *separator = '\0';
        name = separator + 1;
        status = fdn_posix_open_directory_path(root->descriptor, copy, 0,
                                               &directory);
    }
    if (status != 0) {
        fdn_dealloc(copy);
        return status;
    }
    descriptor = openat(directory, name, flags,
                        S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    if (descriptor < 0) {
        status = errno == ELOOP ? 3 : fdn_fs_status(errno);
        (void)close(directory);
        fdn_dealloc(copy);
        return status;
    }
    (void)close(directory);
    fdn_dealloc(copy);
    return fdn_posix_file_adopt(descriptor, mode, result);
}
#endif

int32_t foundation_runtime_fs_file_open(const fdn_string *path,
                                        uint32_t mode,
                                        uint64_t *handle) {
    if (handle == NULL) {
        return 4;
    }
    *handle = 0;
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        int32_t status;
        if (native_path == NULL) {
            return 3;
        }
        status = fdn_windows_file_open_path(native_path, mode, handle);
        fdn_dealloc(native_path);
        return status;
    }
#else
    {
        char *native_path = fdn_native_path(path);
        int32_t status;
        if (native_path == NULL) {
            return 3;
        }
        status = fdn_posix_file_open_path(native_path, mode, handle);
        fdn_dealloc(native_path);
        return status;
    }
#endif
}

int32_t foundation_runtime_fs_root_file_open(uint64_t root_handle,
                                             const fdn_string *path,
                                             uint32_t mode,
                                             uint64_t *handle) {
    fdn_fs_root *root = (fdn_fs_root *)(uintptr_t)root_handle;
    if (handle == NULL) {
        return 4;
    }
    *handle = 0;
    if (root == NULL || !fdn_fs_relative_path_valid(path)) {
        return 3;
    }
#if defined(_WIN32)
    {
        wchar_t *native_path;
        HANDLE guards[129];
        size_t guard_count = 0;
        int32_t status = fdn_windows_lock_relative_directories(
            root->path, path, 0, guards, &guard_count);
        if (status != 0) {
            return status;
        }
        native_path = fdn_windows_join_relative(root->path, path);
        if (native_path == NULL) {
            fdn_windows_close_directory_guards(guards, guard_count);
            return 3;
        }
        status = fdn_windows_file_open_path(native_path, mode, handle);
        fdn_dealloc(native_path);
        fdn_windows_close_directory_guards(guards, guard_count);
        return status;
    }
#else
    return fdn_posix_root_file_open(root, path, mode, handle);
#endif
}

int32_t foundation_runtime_fs_file_read(uint64_t handle,
                                        uint64_t limit,
                                        uint64_t *bytes_handle) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    uint8_t *data;
    size_t capacity;
    size_t length = 0;
    int32_t status = 0;
    if (bytes_handle == NULL) {
        return 4;
    }
    *bytes_handle = 0;
    if (file == NULL) {
        return 4;
    }
    if (!file->readable) {
        return 2;
    }
    if (limit == 0 || limit > SIZE_MAX) {
        return 5;
    }
#if defined(_WIN32)
    capacity = limit > UINT32_MAX ? UINT32_MAX : (size_t)limit;
#else
    capacity = limit > (uint64_t)SSIZE_MAX ? (size_t)SSIZE_MAX : (size_t)limit;
#endif
    data = fdn_alloc(capacity);
#if defined(_WIN32)
    {
        DWORD count = 0;
        if (ReadFile(file->handle, data, (DWORD)capacity, &count, NULL) == 0) {
            status = fdn_windows_fs_status(GetLastError());
        } else {
            length = (size_t)count;
        }
    }
#else
    for (;;) {
        const ssize_t count = read(file->descriptor, data, capacity);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            status = fdn_fs_status(errno);
        } else {
            length = (size_t)count;
        }
        break;
    }
#endif
    if (status != 0 || length == 0) {
        (void)memset(data, 0, capacity);
        fdn_dealloc(data);
        return status;
    }
    if (fdn_bytes_adopt(data, length, capacity, bytes_handle) != 0) {
        (void)memset(data, 0, capacity);
        fdn_dealloc(data);
        return 4;
    }
    return 0;
}

int32_t foundation_runtime_fs_file_write(uint64_t handle,
                                         uint64_t bytes_handle) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    const uint8_t *data;
    size_t length;
    size_t offset = 0;
    if (file == NULL || fdn_bytes_view(bytes_handle, &data, &length) != 0) {
        return 4;
    }
    if (!file->writable) {
        return 2;
    }
    while (offset < length) {
#if defined(_WIN32)
        const size_t remaining = length - offset;
        const DWORD requested = remaining > UINT32_MAX
                                    ? UINT32_MAX
                                    : (DWORD)remaining;
        DWORD written = 0;
        if (WriteFile(file->handle, data + offset, requested, &written, NULL) == 0) {
            return fdn_windows_fs_status(GetLastError());
        }
        if (written == 0) {
            return 4;
        }
        offset += (size_t)written;
#else
        const size_t remaining = length - offset;
        const size_t requested = remaining > (size_t)SSIZE_MAX
                                     ? (size_t)SSIZE_MAX
                                     : remaining;
        const ssize_t written = write(file->descriptor, data + offset,
                                      requested);
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            return written < 0 ? fdn_fs_status(errno) : 4;
        }
        offset += (size_t)written;
#endif
    }
    return 0;
}

int32_t foundation_runtime_fs_file_seek(uint64_t handle, uint64_t offset) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    if (file == NULL) {
        return 4;
    }
#if defined(_WIN32)
    {
        LARGE_INTEGER position;
        if (offset > INT64_MAX) {
            return 5;
        }
        position.QuadPart = (LONGLONG)offset;
        if (SetFilePointerEx(file->handle, position, NULL, FILE_BEGIN) == 0) {
            return fdn_windows_fs_status(GetLastError());
        }
    }
#else
    {
        const off_t position = (off_t)offset;
        if (position < 0 || (uint64_t)position != offset) {
            return 5;
        }
        if (lseek(file->descriptor, position, SEEK_SET) < 0) {
            return fdn_fs_status(errno);
        }
    }
#endif
    return 0;
}

int32_t foundation_runtime_fs_file_resize(uint64_t handle, uint64_t size) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    if (file == NULL) {
        return 4;
    }
    if (!file->writable) {
        return 2;
    }
#if defined(_WIN32)
    {
        LARGE_INTEGER current;
        LARGE_INTEGER position;
        LARGE_INTEGER zero;
        DWORD error;
        if (size > INT64_MAX) {
            return 5;
        }
        zero.QuadPart = 0;
        if (SetFilePointerEx(file->handle, zero, &current, FILE_CURRENT) == 0) {
            return fdn_windows_fs_status(GetLastError());
        }
        position.QuadPart = (LONGLONG)size;
        if (SetFilePointerEx(file->handle, position, NULL, FILE_BEGIN) == 0 ||
            SetEndOfFile(file->handle) == 0) {
            error = GetLastError();
            (void)SetFilePointerEx(file->handle, current, NULL, FILE_BEGIN);
            return fdn_windows_fs_status(error);
        }
        if (SetFilePointerEx(file->handle, current, NULL, FILE_BEGIN) == 0) {
            return fdn_windows_fs_status(GetLastError());
        }
    }
#else
    {
        const off_t length = (off_t)size;
        if (length < 0 || (uint64_t)length != size) {
            return 5;
        }
        if (ftruncate(file->descriptor, length) != 0) {
            return fdn_fs_status(errno);
        }
    }
#endif
    return 0;
}

int32_t foundation_runtime_fs_file_size(uint64_t handle, uint64_t *size) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    if (size == NULL) {
        return 4;
    }
    *size = 0;
    if (file == NULL) {
        return 4;
    }
#if defined(_WIN32)
    {
        LARGE_INTEGER length;
        if (GetFileSizeEx(file->handle, &length) == 0) {
            return fdn_windows_fs_status(GetLastError());
        }
        if (length.QuadPart < 0) {
            return 4;
        }
        *size = (uint64_t)length.QuadPart;
    }
#else
    {
        struct stat info;
        if (fstat(file->descriptor, &info) != 0) {
            return fdn_fs_status(errno);
        }
        if (info.st_size < 0) {
            return 4;
        }
        *size = (uint64_t)info.st_size;
    }
#endif
    return 0;
}

int32_t foundation_runtime_fs_file_sync(uint64_t handle) {
    fdn_fs_file *file = (fdn_fs_file *)(uintptr_t)handle;
    if (file == NULL) {
        return 4;
    }
    if (!file->writable) {
        return 2;
    }
#if defined(_WIN32)
    if (FlushFileBuffers(file->handle) == 0) {
        return fdn_windows_fs_status(GetLastError());
    }
#else
    if (fsync(file->descriptor) != 0) {
        return fdn_fs_status(errno);
    }
#endif
    return 0;
}

int32_t foundation_runtime_fs_file_close(uint64_t *handle) {
    fdn_fs_file *file;
    int32_t status = 0;
    if (handle == NULL) {
        return 4;
    }
    file = (fdn_fs_file *)(uintptr_t)*handle;
    *handle = 0;
    if (file == NULL) {
        return 0;
    }
#if defined(_WIN32)
    if (CloseHandle(file->handle) == 0) {
        status = fdn_windows_fs_status(GetLastError());
    }
#else
    if (close(file->descriptor) != 0) {
        status = fdn_fs_status(errno);
    }
#endif
    fdn_dealloc(file);
    return status;
}

int32_t foundation_runtime_fs_is_directory(const fdn_string *path, bool *result) {
    if (result == NULL) {
        fdn_panic_cstr("directory result is null");
    }
    *result = false;
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        DWORD attributes;
        if (native_path == NULL) {
            return 3;
        }
        attributes = GetFileAttributesW(native_path);
        fdn_dealloc(native_path);
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            return fdn_windows_fs_status(GetLastError());
        }
        *result = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
#else
    {
        struct stat info;
        char *native_path = fdn_native_path(path);
        int status;
        if (native_path == NULL) {
            return 3;
        }
        status = stat(native_path, &info);
        fdn_dealloc(native_path);
        if (status != 0) {
            return fdn_fs_status(errno);
        }
        *result = S_ISDIR(info.st_mode);
    }
#endif
    return 0;
}

int32_t foundation_runtime_fs_modified(const fdn_string *path, uint64_t *unix_seconds) {
    if (unix_seconds == NULL) {
        fdn_panic_cstr("file modification output is null");
    }
    *unix_seconds = 0;
#if defined(_WIN32)
    {
        struct _stat64 info;
        wchar_t *native_path = fdn_windows_path(path);
        int status;
        if (native_path == NULL) {
            return 3;
        }
        status = _wstat64(native_path, &info);
        fdn_dealloc(native_path);
        if (status != 0) {
            return fdn_fs_status(errno);
        }
        if (info.st_mtime < 0) {
            return 4;
        }
        *unix_seconds = (uint64_t)info.st_mtime;
    }
#else
    {
        struct stat info;
        char *native_path = fdn_native_path(path);
        int status;
        if (native_path == NULL) {
            return 3;
        }
        status = stat(native_path, &info);
        fdn_dealloc(native_path);
        if (status != 0) {
            return fdn_fs_status(errno);
        }
        if (info.st_mtime < 0) {
            return 4;
        }
        *unix_seconds = (uint64_t)info.st_mtime;
    }
#endif
    return 0;
}

static size_t fdn_text_read_capacity(FILE *file, size_t limit) {
#if defined(_WIN32)
    struct _stat64 info;
    const bool regular = _fstat64(_fileno(file), &info) == 0 &&
                         (info.st_mode & _S_IFMT) == _S_IFREG;
#else
    struct stat info;
    const bool regular = fstat(fileno(file), &info) == 0 && S_ISREG(info.st_mode);
#endif
    // Treat file size as a bounded hint: a stream or a changing file may need more reads.
    if (regular && info.st_size > 0 && (uint64_t)info.st_size <= limit) {
        const uint64_t max_hint = UINT64_C(16777216);
        return (size_t)((uint64_t)info.st_size < max_hint ? (uint64_t)info.st_size : max_hint);
    }
    return 0;
}

int32_t foundation_runtime_fs_read_text_limited(const fdn_string *path, uint64_t max_length,
                                                fdn_string *result) {
    char *data = NULL;
    size_t length = 0;
    const size_t limit = max_length > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)max_length;
    int32_t status;
    FILE *file;
    if (result == NULL) {
        fdn_panic_cstr("file text output is null");
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
    file = fdn_fs_open_file(path, &status);
    if (file == NULL) {
        return status;
    }
    size_t capacity = fdn_text_read_capacity(file, limit);
    if (capacity != 0) {
        data = fdn_alloc(capacity);
    }
    for (;;) {
        if (length == capacity) {
            const int next = fgetc(file);
            if (next == EOF) {
                break;
            }
            if (length == limit) {
                fdn_dealloc(data);
                (void)fclose(file);
                return 5;
            }
            size_t grown_capacity = capacity > limit / 2 ? limit : capacity * 2;
            if (capacity == 0) {
                grown_capacity = limit < 4096 ? limit : 4096;
            }
            char *grown = fdn_alloc(grown_capacity);
            if (length != 0) {
                (void)memcpy(grown, data, length);
            }
            fdn_dealloc(data);
            data = grown;
            capacity = grown_capacity;
            data[length++] = (char)next;
        }
        const size_t requested = capacity - length;
        const size_t count = fread(data + length, 1, requested, file);
        length += count;
        if (count != requested) {
            break;
        }
    }
    const bool read_failed = ferror(file) != 0;
    if (fclose(file) != 0 || read_failed) {
        fdn_dealloc(data);
        return 4;
    }
    if (!fdn_utf8_valid(data, length)) {
        fdn_dealloc(data);
        return 6;
    }
    if (length == 0) {
        fdn_dealloc(data);
        return 0;
    }
    result->data = data;
    result->length = length;
    result->owned = 1;
    return 0;
}

int32_t foundation_runtime_fs_read_private_text_limited(const fdn_string *path,
                                                        uint64_t max_length,
                                                        fdn_string *result) {
    char chunk[4096];
    char *data = NULL;
    size_t length = 0;
    size_t capacity = 0;
    const size_t limit = max_length > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)max_length;
    if (result == NULL) {
        fdn_panic_cstr("private file text output is null");
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        HANDLE file;
        BY_HANDLE_FILE_INFORMATION info;
        if (native_path == NULL) {
            return 3;
        }
        file = CreateFileW(native_path, GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        fdn_dealloc(native_path);
        if (file == INVALID_HANDLE_VALUE) {
            return fdn_windows_fs_status(GetLastError());
        }
        if (GetFileInformationByHandle(file, &info) == 0 ||
            (info.dwFileAttributes &
             (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) != 0) {
            (void)CloseHandle(file);
            return 3;
        }
        for (;;) {
            DWORD count = 0;
            if (ReadFile(file, chunk, (DWORD)sizeof(chunk), &count, NULL) == 0) {
                fdn_dealloc(data);
                (void)CloseHandle(file);
                return 4;
            }
            if (count == 0) {
                break;
            }
            if ((size_t)count > limit - length) {
                fdn_dealloc(data);
                (void)CloseHandle(file);
                return 5;
            }
            {
                const size_t required = length + (size_t)count;
                if (required > capacity) {
                    size_t next_capacity = capacity == 0 ? sizeof(chunk) : capacity;
                    char *grown;
                    if (next_capacity > limit) {
                        next_capacity = limit;
                    }
                    while (next_capacity < required) {
                        next_capacity = next_capacity > limit / 2 ? limit : next_capacity * 2;
                    }
                    grown = fdn_alloc(next_capacity);
                    if (length != 0) {
                        (void)memcpy(grown, data, length);
                    }
                    fdn_dealloc(data);
                    data = grown;
                    capacity = next_capacity;
                }
                (void)memcpy(data + length, chunk, (size_t)count);
                length = required;
            }
        }
        if (CloseHandle(file) == 0) {
            fdn_dealloc(data);
            return 4;
        }
    }
#else
    {
        char *native_path = fdn_native_path(path);
        int flags = O_RDONLY;
        int file;
        struct stat info;
#if defined(O_CLOEXEC)
        flags |= O_CLOEXEC;
#endif
#if defined(O_NOFOLLOW)
        flags |= O_NOFOLLOW;
#endif
        if (native_path == NULL) {
            return 3;
        }
        file = open(native_path, flags);
        fdn_dealloc(native_path);
        if (file < 0) {
#if defined(ELOOP)
            if (errno == ELOOP) {
                return 3;
            }
#endif
            return fdn_fs_status(errno);
        }
        if (fstat(file, &info) != 0 || !S_ISREG(info.st_mode)) {
            (void)close(file);
            return 3;
        }
        for (;;) {
            const ssize_t count = read(file, chunk, sizeof(chunk));
            if (count < 0) {
                if (errno == EINTR) {
                    continue;
                }
                fdn_dealloc(data);
                (void)close(file);
                return 4;
            }
            if (count == 0) {
                break;
            }
            if ((size_t)count > limit - length) {
                fdn_dealloc(data);
                (void)close(file);
                return 5;
            }
            {
                const size_t required = length + (size_t)count;
                if (required > capacity) {
                    size_t next_capacity = capacity == 0 ? sizeof(chunk) : capacity;
                    char *grown;
                    if (next_capacity > limit) {
                        next_capacity = limit;
                    }
                    while (next_capacity < required) {
                        next_capacity = next_capacity > limit / 2 ? limit : next_capacity * 2;
                    }
                    grown = fdn_alloc(next_capacity);
                    if (length != 0) {
                        (void)memcpy(grown, data, length);
                    }
                    fdn_dealloc(data);
                    data = grown;
                    capacity = next_capacity;
                }
                (void)memcpy(data + length, chunk, (size_t)count);
                length = required;
            }
        }
        if (close(file) != 0) {
            fdn_dealloc(data);
            return 4;
        }
    }
#endif
    if (!fdn_utf8_valid(data, length)) {
        fdn_dealloc(data);
        return 6;
    }
    if (length == 0) {
        fdn_dealloc(data);
        return 0;
    }
    result->data = data;
    result->length = length;
    result->owned = 1;
    return 0;
}

#if defined(_WIN32)
static int32_t fdn_windows_create_private_directory_path(wchar_t *path) {
    size_t offset;
    const size_t length = wcslen(path);
    size_t first = 0;
    if (length == 0) {
        return 3;
    }
    if (length >= 3 && path[1] == L':' &&
        (path[2] == L'\\' || path[2] == L'/')) {
        first = 3;
    } else if (length >= 2 &&
               (path[0] == L'\\' || path[0] == L'/') &&
               (path[1] == L'\\' || path[1] == L'/')) {
        unsigned int separators = 0;
        first = 2;
        while (first < length && separators < 2) {
            if (path[first] == L'\\' || path[first] == L'/') {
                ++separators;
            }
            ++first;
        }
    }
    for (offset = first; offset <= length; ++offset) {
        wchar_t saved;
        DWORD attributes;
        if (offset != length && path[offset] != L'\\' && path[offset] != L'/') {
            continue;
        }
        if (offset == 0 || (offset > 0 &&
                            (path[offset - 1] == L'\\' || path[offset - 1] == L'/'))) {
            continue;
        }
        saved = path[offset];
        path[offset] = L'\0';
        if (CreateDirectoryW(path, NULL) == 0 && GetLastError() != ERROR_ALREADY_EXISTS) {
            const int32_t status = fdn_windows_fs_status(GetLastError());
            path[offset] = saved;
            return status;
        }
        attributes = GetFileAttributesW(path);
        path[offset] = saved;
        if (attributes == INVALID_FILE_ATTRIBUTES ||
            (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            return 3;
        }
    }
    return 0;
}
#else
static int32_t fdn_posix_create_private_directory_path(char *path) {
    size_t offset;
    size_t length = strlen(path);
    const size_t first = length != 0 && path[0] == '/' ? 1 : 0;
    if (length == 0) {
        return 3;
    }
    while (length > first && path[length - 1] == '/') {
        path[--length] = '\0';
    }
    if (first == 1 && length == 1) {
        return 3;
    }
    for (offset = first; offset <= length; ++offset) {
        char saved;
        struct stat info;
        int created = 0;
        if (offset != length && path[offset] != '/') {
            continue;
        }
        if (offset == 0 || (offset > 0 && path[offset - 1] == '/')) {
            continue;
        }
        saved = path[offset];
        path[offset] = '\0';
        if (mkdir(path, S_IRWXU) == 0) {
            created = 1;
        } else if (errno != EEXIST) {
            const int32_t mkdir_status = fdn_fs_status(errno);
            path[offset] = saved;
            return mkdir_status;
        }
        if (stat(path, &info) != 0) {
            const int32_t stat_status = fdn_fs_status(errno);
            path[offset] = saved;
            return stat_status;
        }
        if (!S_ISDIR(info.st_mode)) {
            path[offset] = saved;
            return 3;
        }
        if ((created != 0 || offset == length) && chmod(path, S_IRWXU) != 0) {
            const int32_t chmod_status = fdn_fs_status(errno);
            path[offset] = saved;
            return chmod_status;
        }
        path[offset] = saved;
    }
    return 0;
}
#endif

int32_t foundation_runtime_fs_create_private_directory(const fdn_string *path) {
#if defined(_WIN32)
    wchar_t *native_path = fdn_windows_path(path);
    int32_t status;
    if (native_path == NULL) {
        return 3;
    }
    status = fdn_windows_create_private_directory_path(native_path);
    fdn_dealloc(native_path);
    return status;
#else
    char *native_path = fdn_native_path(path);
    int32_t status;
    if (native_path == NULL) {
        return 3;
    }
    status = fdn_posix_create_private_directory_path(native_path);
    fdn_dealloc(native_path);
    return status;
#endif
}

#if defined(_WIN32)
static wchar_t *fdn_windows_parent_path(const wchar_t *path) {
    const wchar_t *backslash = wcsrchr(path, L'\\');
    const wchar_t *slash = wcsrchr(path, L'/');
    const wchar_t *separator = backslash;
    wchar_t *result;
    size_t length;
    if (separator == NULL || (slash != NULL && slash > separator)) {
        separator = slash;
    }
    if (separator == NULL) {
        result = fdn_alloc(2 * sizeof(*result));
        result[0] = L'.';
        result[1] = L'\0';
        return result;
    }
    if (separator == path) {
        length = 1;
    } else if (separator == path + 2 && path[1] == L':') {
        length = 3;
    } else {
        length = (size_t)(separator - path);
    }
    result = fdn_alloc((length + 1) * sizeof(*result));
    (void)memcpy(result, path, length * sizeof(*result));
    result[length] = L'\0';
    return result;
}

static int32_t fdn_windows_write_private_text_atomic(const wchar_t *path,
                                                     const fdn_string *value) {
    wchar_t *directory = fdn_windows_parent_path(path);
    wchar_t temporary[MAX_PATH];
    HANDLE file = INVALID_HANDLE_VALUE;
    size_t offset = 0;
    int32_t status = 4;
    temporary[0] = L'\0';
    if (GetTempFileNameW(directory, L"fdn", 0, temporary) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        goto cleanup;
    }
    file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
                       FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        status = fdn_windows_fs_status(GetLastError());
        goto cleanup;
    }
    while (offset < value->length) {
        const size_t remaining = value->length - offset;
        const DWORD requested =
            remaining > (size_t)UINT32_MAX ? UINT32_MAX : (DWORD)remaining;
        DWORD written = 0;
        if (WriteFile(file, value->data + offset, requested, &written, NULL) == 0 ||
            written == 0) {
            status = fdn_windows_fs_status(GetLastError());
            goto cleanup;
        }
        offset += (size_t)written;
    }
    if (FlushFileBuffers(file) == 0) {
        status = 4;
        goto cleanup;
    }
    if (CloseHandle(file) == 0) {
        file = INVALID_HANDLE_VALUE;
        status = 4;
        goto cleanup;
    }
    file = INVALID_HANDLE_VALUE;
    if (MoveFileExW(temporary, path,
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        goto cleanup;
    }
    temporary[0] = L'\0';
    status = 0;

cleanup:
    if (file != INVALID_HANDLE_VALUE) {
        (void)CloseHandle(file);
    }
    if (temporary[0] != L'\0') {
        (void)DeleteFileW(temporary);
    }
    fdn_dealloc(directory);
    return status;
}
#else
static char *fdn_posix_parent_path(const char *path) {
    const char *separator = strrchr(path, '/');
    char *result;
    size_t length;
    if (separator == NULL) {
        result = fdn_alloc(2);
        result[0] = '.';
        result[1] = '\0';
        return result;
    }
    length = separator == path ? 1 : (size_t)(separator - path);
    result = fdn_alloc(length + 1);
    (void)memcpy(result, path, length);
    result[length] = '\0';
    return result;
}

static int32_t fdn_posix_write_private_text_atomic(const char *path,
                                                   const fdn_string *value) {
    char *directory = fdn_posix_parent_path(path);
    const size_t directory_length = strlen(directory);
    static const char suffix[] = "/.fn.XXXXXX";
    char *temporary;
    int file;
    size_t offset = 0;
    int32_t status = 4;
    if (directory_length > SIZE_MAX - sizeof(suffix)) {
        fdn_dealloc(directory);
        return 3;
    }
    temporary = fdn_alloc(directory_length + sizeof(suffix));
    (void)memcpy(temporary, directory, directory_length);
    (void)memcpy(temporary + directory_length, suffix, sizeof(suffix));
    fdn_dealloc(directory);
    file = mkstemp(temporary);
    if (file < 0) {
        status = fdn_fs_status(errno);
        fdn_dealloc(temporary);
        return status;
    }
    if (fchmod(file, S_IRUSR | S_IWUSR) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    while (offset < value->length) {
        const size_t remaining = value->length - offset;
        const size_t requested = remaining > (size_t)INT_MAX ? (size_t)INT_MAX : remaining;
        const ssize_t written = write(file, value->data + offset, requested);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            status = fdn_fs_status(errno);
            goto cleanup;
        }
        if (written == 0) {
            goto cleanup;
        }
        offset += (size_t)written;
    }
    if (fsync(file) != 0 || close(file) != 0) {
        file = -1;
        goto cleanup;
    }
    file = -1;
    if (rename(temporary, path) != 0) {
        status = fdn_fs_status(errno);
        goto cleanup;
    }
    status = 0;

cleanup:
    if (file >= 0) {
        (void)close(file);
    }
    if (status != 0) {
        (void)unlink(temporary);
    }
    fdn_dealloc(temporary);
    return status;
}
#endif

int32_t foundation_runtime_fs_write_private_text_atomic(const fdn_string *path,
                                                        const fdn_string *value,
                                                        uint64_t max_length) {
    if (value == NULL || (value->data == NULL && value->length != 0)) {
        return 4;
    }
    if (value->length > max_length) {
        return 5;
    }
#if defined(_WIN32)
    {
        wchar_t *native_path = fdn_windows_path(path);
        int32_t status;
        if (native_path == NULL) {
            return 3;
        }
        status = fdn_windows_write_private_text_atomic(native_path, value);
        fdn_dealloc(native_path);
        return status;
    }
#else
    {
        char *native_path = fdn_native_path(path);
        int32_t status;
        if (native_path == NULL) {
            return 3;
        }
        status = fdn_posix_write_private_text_atomic(native_path, value);
        fdn_dealloc(native_path);
        return status;
    }
#endif
}

int32_t foundation_runtime_fs_delete_private_file(const fdn_string *path) {
#if defined(_WIN32)
    wchar_t *native_path = fdn_windows_path(path);
    DWORD attributes;
    int32_t status;
    if (native_path == NULL) {
        return 3;
    }
    attributes = GetFileAttributesW(native_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        status = fdn_windows_fs_status(GetLastError());
        fdn_dealloc(native_path);
        return status;
    }
    if ((attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0) {
        fdn_dealloc(native_path);
        return 3;
    }
    if (DeleteFileW(native_path) == 0) {
        status = fdn_windows_fs_status(GetLastError());
        fdn_dealloc(native_path);
        return status;
    }
    fdn_dealloc(native_path);
    return 0;
#else
    char *native_path = fdn_native_path(path);
    struct stat info;
    int32_t status;
    if (native_path == NULL) {
        return 3;
    }
    if (lstat(native_path, &info) != 0) {
        status = fdn_fs_status(errno);
        fdn_dealloc(native_path);
        return status;
    }
    if (!S_ISREG(info.st_mode)) {
        fdn_dealloc(native_path);
        return 3;
    }
    if (unlink(native_path) != 0) {
        status = fdn_fs_status(errno);
        fdn_dealloc(native_path);
        return status;
    }
    fdn_dealloc(native_path);
    return 0;
#endif
}

uint64_t foundation_runtime_fs_live_directories(void) {
    return fdn_handle_count_read(&fdn_live_directory_count);
}
