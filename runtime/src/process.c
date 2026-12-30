#if defined(__linux__)
#define _GNU_SOURCE
#endif
#if !defined(_WIN32) && !defined(__FreeBSD__)
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0601
#endif

#include "foundation/process_internal.h"
#include "foundation/runtime.h"
#include "bytes_internal.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#if defined(_MSC_VER)
#define FDN_PROCESS_THREAD_LOCAL __declspec(thread)
#else
#define FDN_PROCESS_THREAD_LOCAL _Thread_local FDN_RUNTIME_TLS_MODEL
#endif

static FDN_PROCESS_THREAD_LOCAL int32_t fdn_shell_status;
static FDN_PROCESS_THREAD_LOCAL int32_t fdn_shell_pending_status;

#if !defined(_WIN32)
static _Atomic uint64_t fdn_shell_request_deadline;
static atomic_int fdn_shell_request_cancelled;

void foundation_runtime_shell_begin_request(uint64_t milliseconds) {
    atomic_store(&fdn_shell_request_cancelled, 0);
    atomic_store(&fdn_shell_request_deadline,
        foundation_runtime_time_monotonic_nanoseconds() + milliseconds * UINT64_C(1000000));
}

void foundation_runtime_shell_cancel_request(void) {
    atomic_store(&fdn_shell_request_cancelled, 1);
}

int32_t foundation_runtime_shell_end_request(void) {
    const uint64_t deadline = atomic_exchange(&fdn_shell_request_deadline, 0);
    if (atomic_load(&fdn_shell_request_cancelled)) return 130;
    if (deadline != 0 && foundation_runtime_time_monotonic_nanoseconds() >= deadline) return 124;
    return 0;
}
#endif

void foundation_runtime_shell_record_status(int32_t status) {
    fdn_shell_status = status;
    fdn_shell_pending_status = status;
}

int32_t foundation_runtime_shell_status(void) {
    return fdn_shell_status;
}

int32_t foundation_runtime_shell_take_status(void) {
    int32_t status = fdn_shell_pending_status;
    fdn_shell_pending_status = 0;
    return status;
}

enum {
    FDN_PROCESS_NOT_FOUND = 1,
    FDN_PROCESS_PERMISSION = 2,
    FDN_PROCESS_INVALID_ARGUMENT = 3,
    FDN_PROCESS_INVALID_ENVIRONMENT = 4,
    FDN_PROCESS_INVALID_WORKING_DIRECTORY = 5,
    FDN_PROCESS_OUTPUT_LIMIT = 6,
    FDN_PROCESS_RESOURCE_LIMIT = 7,
    FDN_PROCESS_IO = 8,
    FDN_PROCESS_CLOSED = 9,
    FDN_PROCESS_UNAVAILABLE = 10,
};

typedef struct fdn_process_redirections {
    fdn_string paths[3];
    bool append[3];
    bool merge_stderr;
} fdn_process_redirections;

struct fdn_process {
    fdn_process_redirections redirections;
    fdn_string program;
    fdn_string working_directory;
    fdn_string *arguments;
    size_t argument_count;
    size_t argument_capacity;
    fdn_string *environment;
    size_t environment_count;
    size_t environment_capacity;
    size_t output_limit;
    uint64_t timeout_ms;
    bool has_working_directory;
    bool inherit_environment;
};

typedef struct fdn_process_capture {
    uint8_t *data;
    size_t length;
    size_t capacity;
    size_t limit;
    bool exceeded;
    bool failed;
} fdn_process_capture;

#if defined(_WIN32)
static volatile LONG64 fdn_live_process_count;
#else
static atomic_uint_fast64_t fdn_live_process_count;
#endif

static void fdn_process_count_add(void) {
#if defined(_WIN32)
    if (InterlockedIncrement64(&fdn_live_process_count) <= 0) {
        fdn_panic_cstr("process handle count overflow");
    }
#else
    if (atomic_fetch_add_explicit(&fdn_live_process_count, 1,
                                  memory_order_relaxed) == UINT64_MAX) {
        fdn_panic_cstr("process handle count overflow");
    }
#endif
}

static void fdn_process_count_remove(void) {
#if defined(_WIN32)
    if (InterlockedDecrement64(&fdn_live_process_count) < 0) {
        fdn_panic_cstr("process handle count underflow");
    }
#else
    if (atomic_fetch_sub_explicit(&fdn_live_process_count, 1,
                                  memory_order_relaxed) == 0) {
        fdn_panic_cstr("process handle count underflow");
    }
#endif
}

uint64_t foundation_runtime_process_live_handles(void) {
#if defined(_WIN32)
    return (uint64_t)InterlockedCompareExchange64(&fdn_live_process_count, 0, 0);
#else
    return atomic_load_explicit(&fdn_live_process_count, memory_order_relaxed);
#endif
}

uint64_t foundation_runtime_process_current_id(void) {
#if defined(_WIN32)
    return (uint64_t)GetCurrentProcessId();
#else
    return (uint64_t)getpid();
#endif
}

uint64_t foundation_runtime_process_peak_rss(void) {
#if defined(__linux__) || defined(__APPLE__)
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss <= 0) return 0;
#if defined(__APPLE__)
    return (uint64_t)usage.ru_maxrss;
#else
    return (uint64_t)usage.ru_maxrss * UINT64_C(1024);
#endif
#else
    return 0;
#endif
}

#if defined(_WIN32)
static int32_t fdn_process_wide_path(const wchar_t *wide, int length, fdn_string *result) {
    int utf8_length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide,
                                         length, NULL, 0, NULL, NULL);
    char *utf8;
    if (utf8_length <= 0) {
        return FDN_PROCESS_IO;
    }
    utf8 = fdn_alloc((size_t)utf8_length);
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, length,
                            utf8, utf8_length, NULL, NULL) != utf8_length) {
        fdn_dealloc(utf8);
        return FDN_PROCESS_IO;
    }
    result->data = utf8;
    result->length = (size_t)utf8_length;
    result->owned = 1;
    return 0;
}
#endif

int32_t foundation_runtime_process_working_directory(fdn_string *result) {
    if (result == NULL) {
        fdn_panic_cstr("process working directory output is null");
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
#if defined(_WIN32)
    {
        DWORD capacity = 256;
        while (capacity <= 32768) {
            wchar_t *wide = fdn_alloc((size_t)capacity * sizeof(*wide));
            DWORD length = GetCurrentDirectoryW(capacity, wide);
            if (length != 0 && length < capacity) {
                int32_t status = fdn_process_wide_path(wide, (int)length, result);
                fdn_dealloc(wide);
                return status;
            }
            fdn_dealloc(wide);
            if (length == 0) {
                return FDN_PROCESS_IO;
            }
            capacity = length;
        }
    }
#else
    {
        size_t capacity;
        for (capacity = 256; capacity <= 1048576; capacity *= 2) {
            char *path = fdn_alloc(capacity);
            if (getcwd(path, capacity) != NULL) {
                size_t length = strlen(path);
                if (!fdn_utf8_valid(path, length)) {
                    fdn_dealloc(path);
                    return FDN_PROCESS_IO;
                }
                result->data = path;
                result->length = length;
                result->owned = 1;
                return 0;
            }
            int error = errno;
            fdn_dealloc(path);
            if (error != ERANGE) {
                return fdn_process_posix_status(error);
            }
        }
    }
#endif
    return FDN_PROCESS_RESOURCE_LIMIT;
}

int32_t foundation_runtime_process_executable(fdn_string *result) {
    if (result == NULL) {
        fdn_panic_cstr("process executable output is null");
    }
    fdn_string_drop(result);
    *result = fdn_string_static("", 0);
#if defined(_WIN32)
    {
        DWORD capacity = 256;
        wchar_t *wide = NULL;
        DWORD length = 0;
        int32_t status;
        while (capacity <= 32768) {
            fdn_dealloc(wide);
            wide = fdn_alloc((size_t)capacity * sizeof(*wide));
            SetLastError(ERROR_SUCCESS);
            length = GetModuleFileNameW(NULL, wide, capacity);
            if (length == 0) {
                fdn_dealloc(wide);
                return FDN_PROCESS_IO;
            }
            if (length < capacity) {
                break;
            }
            if (capacity == 32768) {
                fdn_dealloc(wide);
                return FDN_PROCESS_RESOURCE_LIMIT;
            }
            capacity *= 2;
        }
        status = fdn_process_wide_path(wide, (int)length, result);
        fdn_dealloc(wide);
        return status;
    }
#elif defined(__APPLE__)
    {
        char probe = '\0';
        uint32_t capacity = 1;
        char *path;
        size_t length;
        if (_NSGetExecutablePath(&probe, &capacity) == 0) {
            return FDN_PROCESS_IO;
        }
        if (capacity == 0 || capacity > 1048576) {
            return FDN_PROCESS_RESOURCE_LIMIT;
        }
        path = fdn_alloc((size_t)capacity);
        if (_NSGetExecutablePath(path, &capacity) != 0) {
            fdn_dealloc(path);
            return FDN_PROCESS_IO;
        }
        length = strlen(path);
        if (!fdn_utf8_valid(path, length)) {
            fdn_dealloc(path);
            return FDN_PROCESS_IO;
        }
        result->data = path;
        result->length = length;
        result->owned = 1;
        return 0;
    }
#elif defined(__linux__)
    {
        size_t capacity = 256;
        char *path = NULL;
        ssize_t length;
        while (capacity <= 1048576) {
            fdn_dealloc(path);
            path = fdn_alloc(capacity);
            length = readlink("/proc/self/exe", path, capacity);
            if (length < 0) {
                fdn_dealloc(path);
                return FDN_PROCESS_IO;
            }
            if ((size_t)length < capacity) {
                if (!fdn_utf8_valid(path, (size_t)length)) {
                    fdn_dealloc(path);
                    return FDN_PROCESS_IO;
                }
                result->data = path;
                result->length = (size_t)length;
                result->owned = 1;
                return 0;
            }
            capacity *= 2;
        }
        fdn_dealloc(path);
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
#else
    return FDN_PROCESS_UNAVAILABLE;
#endif
}

const fdn_process *fdn_process_from_handle(uint64_t handle) {
    return (const fdn_process *)(uintptr_t)handle;
}

bool fdn_process_environment_block_required(const fdn_process *process) {
    return !process->inherit_environment || process->environment_count != 0;
}

static int fdn_process_text_valid(const fdn_string *value, bool allow_empty) {
    size_t offset;
    if (value == NULL || value->data == NULL ||
        (!allow_empty && value->length == 0) ||
        !fdn_utf8_valid(value->data, value->length)) {
        return 0;
    }
    for (offset = 0; offset < value->length; ++offset) {
        if (value->data[offset] == '\0') {
            return 0;
        }
    }
    return 1;
}

static int fdn_process_environment_valid(const fdn_string *value) {
    size_t offset;
    if (!fdn_process_text_valid(value, false) || value->data[0] == '=') {
        return 0;
    }
    for (offset = 0; offset < value->length; ++offset) {
        if (value->data[offset] == '=') {
            return offset != 0;
        }
    }
    return 0;
}

static size_t fdn_process_environment_name_length(const fdn_string *value) {
    size_t length = 0;
    while (value->data[length] != '=') {
        ++length;
    }
    return length;
}

static int fdn_process_environment_name_equal(const fdn_string *left,
                                              const fdn_string *right) {
    const size_t left_length = fdn_process_environment_name_length(left);
    const size_t right_length = fdn_process_environment_name_length(right);
    size_t offset;
    if (left_length != right_length) {
        return 0;
    }
    for (offset = 0; offset < left_length; ++offset) {
        uint8_t left_byte = (uint8_t)left->data[offset];
        uint8_t right_byte = (uint8_t)right->data[offset];
#if defined(_WIN32)
        if (left_byte >= (uint8_t)'a' && left_byte <= (uint8_t)'z') {
            left_byte = (uint8_t)(left_byte - ((uint8_t)'a' - (uint8_t)'A'));
        }
        if (right_byte >= (uint8_t)'a' && right_byte <= (uint8_t)'z') {
            right_byte = (uint8_t)(right_byte - ((uint8_t)'a' - (uint8_t)'A'));
        }
#endif
        if (left_byte != right_byte) {
            return 0;
        }
    }
    return 1;
}

static int fdn_process_reserve(fdn_string **values, size_t used,
                               size_t *capacity, size_t required) {
    size_t next;
    fdn_string *replacement;
    if (required <= *capacity) {
        return 1;
    }
    if (required > UINT16_MAX || required > SIZE_MAX / sizeof(**values)) {
        return 0;
    }
    next = *capacity == 0 ? 8 : *capacity;
    while (next < required) {
        if (next > UINT16_MAX / 2) {
            next = UINT16_MAX;
            break;
        }
        next *= 2;
    }
    replacement = fdn_alloc(next * sizeof(*replacement));
    if (*values != NULL) {
        (void)memcpy(replacement, *values, used * sizeof(*replacement));
        fdn_dealloc(*values);
    }
    *values = replacement;
    *capacity = next;
    return 1;
}

int32_t foundation_runtime_process_open(const fdn_string *program,
                                        uint64_t output_limit,
                                        bool inherit_environment,
                                        uint64_t *handle) {
    fdn_process *process;
    if (handle == NULL) {
        fdn_panic_cstr("process handle output is null");
    }
    *handle = 0;
    if (!fdn_process_text_valid(program, false)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
    if (output_limit > (uint64_t)SIZE_MAX) {
        return FDN_PROCESS_OUTPUT_LIMIT;
    }
    process = fdn_alloc(sizeof(*process));
    process->redirections = (fdn_process_redirections){0};
    process->timeout_ms = 0;
    process->program = foundation_runtime_string_copy(program);
    process->working_directory = fdn_string_static("", 0);
    process->arguments = NULL;
    process->argument_count = 0;
    process->argument_capacity = 0;
    process->environment = NULL;
    process->environment_count = 0;
    process->environment_capacity = 0;
    process->output_limit = (size_t)output_limit;
    process->has_working_directory = false;
    process->inherit_environment = inherit_environment;
    *handle = (uint64_t)(uintptr_t)process;
    fdn_process_count_add();
    return 0;
}

int32_t foundation_runtime_process_add_argument(uint64_t handle,
                                                const fdn_string *argument) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (!fdn_process_text_valid(argument, true)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
    if (!fdn_process_reserve(&process->arguments, process->argument_count,
                             &process->argument_capacity,
                             process->argument_count + 1)) {
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
    process->arguments[process->argument_count++] =
        foundation_runtime_string_copy(argument);
    return 0;
}

int32_t foundation_runtime_process_set_working_directory(
    uint64_t handle, const fdn_string *working_directory) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (!fdn_process_text_valid(working_directory, false)) {
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    fdn_string_drop(&process->working_directory);
    process->working_directory = foundation_runtime_string_copy(working_directory);
    process->has_working_directory = true;
    return 0;
}

int32_t foundation_runtime_process_set_redirections(
    uint64_t handle, const fdn_string *input, const fdn_string *output,
    const fdn_string *error, bool append_output, bool append_error) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (!fdn_process_text_valid(input, true) || !fdn_process_text_valid(output, true) ||
        !fdn_process_text_valid(error, true)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
    fdn_process_redirections previous = process->redirections;
    process->redirections = (fdn_process_redirections){
        .paths = {foundation_runtime_string_copy(input), foundation_runtime_string_copy(output),
                  foundation_runtime_string_copy(error)},
        .append = {false, append_output, append_error},
    };
    for (size_t index = 0; index < 3; ++index) {
        fdn_string_drop(&previous.paths[index]);
    }
    return 0;
}

static bool fdn_process_has_file_redirections(const fdn_process *process) {
    return process->redirections.paths[0].length != 0 ||
           process->redirections.paths[1].length != 0 ||
           process->redirections.paths[2].length != 0;
}

bool fdn_process_has_redirections(const fdn_process *process) {
    return process->redirections.merge_stderr || fdn_process_has_file_redirections(process);
}

int32_t foundation_runtime_shell_merge_stderr(uint64_t handle) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    if (process == NULL) return FDN_PROCESS_CLOSED;
#if defined(_WIN32)
    return FDN_PROCESS_UNAVAILABLE;
#else
    if (process->redirections.paths[2].length != 0) return FDN_PROCESS_INVALID_ARGUMENT;
    process->redirections.merge_stderr = true;
    return 0;
#endif
}

int32_t foundation_runtime_shell_set_timeout(uint64_t handle, uint64_t milliseconds) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    if (process == NULL) return FDN_PROCESS_CLOSED;
    if (milliseconds > UINT64_C(86400000)) return FDN_PROCESS_INVALID_ARGUMENT;
    process->timeout_ms = milliseconds;
    return 0;
}

int32_t foundation_runtime_process_add_environment(uint64_t handle,
                                                   const fdn_string *entry) {
    fdn_process *process = (fdn_process *)(uintptr_t)handle;
    size_t index;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (!fdn_process_environment_valid(entry)) {
        return FDN_PROCESS_INVALID_ENVIRONMENT;
    }
    for (index = 0; index < process->environment_count; ++index) {
        if (fdn_process_environment_name_equal(&process->environment[index], entry)) {
            return FDN_PROCESS_INVALID_ENVIRONMENT;
        }
    }
    if (!fdn_process_reserve(&process->environment, process->environment_count,
                             &process->environment_capacity,
                             process->environment_count + 1)) {
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
    process->environment[process->environment_count++] =
        foundation_runtime_string_copy(entry);
    return 0;
}

void foundation_runtime_process_close(uint64_t *handle) {
    fdn_process *process;
    size_t index;
    if (handle == NULL || *handle == 0) {
        return;
    }
    process = (fdn_process *)(uintptr_t)*handle;
    *handle = 0;
    for (index = 0; index < 3; ++index) {
        fdn_string_drop(&process->redirections.paths[index]);
    }
    fdn_string_drop(&process->program);
    fdn_string_drop(&process->working_directory);
    for (index = 0; index < process->argument_count; ++index) {
        fdn_string_drop(&process->arguments[index]);
    }
    for (index = 0; index < process->environment_count; ++index) {
        fdn_string_drop(&process->environment[index]);
    }
    fdn_dealloc(process->arguments);
    fdn_dealloc(process->environment);
    fdn_dealloc(process);
    fdn_process_count_remove();
}

static int fdn_process_capture_append(fdn_process_capture *capture,
                                      const uint8_t *data, size_t length) {
    size_t required;
    size_t next;
    uint8_t *replacement;
    if (capture->exceeded) {
        return 1;
    }
    if (length > capture->limit - capture->length) {
        capture->exceeded = true;
        return 1;
    }
    required = capture->length + length;
    if (required <= capture->capacity) {
        if (length != 0) {
            (void)memcpy(capture->data + capture->length, data, length);
        }
        capture->length = required;
        return 1;
    }
    next = capture->capacity == 0 ? 4096 : capture->capacity;
    if (next > capture->limit) {
        next = capture->limit;
    }
    while (next < required) {
        next = next > capture->limit / 2 ? capture->limit : next * 2;
    }
    replacement = fdn_alloc(next);
    if (capture->length != 0) {
        (void)memcpy(replacement, capture->data, capture->length);
    }
    fdn_dealloc(capture->data);
    capture->data = replacement;
    capture->capacity = next;
    if (length != 0) {
        (void)memcpy(capture->data + capture->length, data, length);
    }
    capture->length = required;
    return 1;
}

static int32_t fdn_process_finish_capture(fdn_process_capture *capture,
                                          uint64_t *handle) {
    if (fdn_bytes_adopt(capture->data, capture->length, capture->capacity,
                        handle) != 0) {
        fdn_dealloc(capture->data);
        capture->data = NULL;
        return FDN_PROCESS_IO;
    }
    capture->data = NULL;
    capture->length = 0;
    capture->capacity = 0;
    return 0;
}

#if defined(_WIN32)
int32_t fdn_process_windows_status(DWORD error) {
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
        return FDN_PROCESS_NOT_FOUND;
    }
    if (error == ERROR_ACCESS_DENIED || error == ERROR_ELEVATION_REQUIRED) {
        return FDN_PROCESS_PERMISSION;
    }
    if (error == ERROR_NOT_ENOUGH_MEMORY || error == ERROR_OUTOFMEMORY ||
        error == ERROR_NO_SYSTEM_RESOURCES || error == ERROR_TOO_MANY_OPEN_FILES) {
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
    return FDN_PROCESS_IO;
}

static wchar_t *fdn_process_windows_text(const fdn_string *value) {
    wchar_t *result;
    int length;
    if (!fdn_process_text_valid(value, true) || value->length > (size_t)INT_MAX) {
        return NULL;
    }
    if (value->length == 0) {
        result = fdn_alloc(sizeof(*result));
        result[0] = L'\0';
        return result;
    }
    length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value->data,
                                 (int)value->length, NULL, 0);
    if (length == 0) {
        return NULL;
    }
    result = fdn_alloc(((size_t)length + 1) * sizeof(*result));
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value->data,
                            (int)value->length, result, length) != length) {
        fdn_dealloc(result);
        return NULL;
    }
    result[length] = L'\0';
    return result;
}

static bool fdn_process_windows_file(const wchar_t *path) {
    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool fdn_process_windows_executable(const wchar_t *name, size_t length) {
    return length > 4 && (_wcsicmp(name + length - 4, L".exe") == 0 ||
                          _wcsicmp(name + length - 4, L".com") == 0);
}

/* Whether a directory of PATH is written from its drive or its server. The others depend on the
   current directory, where another file could take the place of the wanted program. */
static bool fdn_process_windows_absolute(const wchar_t *directory, size_t length) {
    return length >= 3 && ((directory[1] == L':' && (directory[2] == L'\\' || directory[2] == L'/')) ||
                           (directory[0] == L'\\' && directory[1] == L'\\'));
}

/* Finds a program in the directories of PATH. Batch files are left out: the shell runs them, and it
   reads their arguments with other rules. */
static wchar_t *fdn_process_windows_search(const wchar_t *name) {
    static const wchar_t *const endings[] = {L".exe", L".com"};
    const size_t name_length = wcslen(name);
    const bool complete = fdn_process_windows_executable(name, name_length);
    const DWORD capacity = GetEnvironmentVariableW(L"PATH", NULL, 0);
    if (name_length == 0 || capacity == 0) {
        return NULL;
    }
    wchar_t *search = fdn_alloc((size_t)capacity * sizeof(*search));
    const DWORD written = GetEnvironmentVariableW(L"PATH", search, capacity);
    wchar_t *found = NULL;
    const wchar_t *directory = search;
    if (written == 0 || written >= capacity) {
        fdn_dealloc(search);
        return NULL;
    }
    while (found == NULL) {
        const wchar_t *end = wcschr(directory, L';');
        const wchar_t *next = end;
        if (end == NULL) {
            end = directory + wcslen(directory);
        }
        if (end - directory >= 2 && *directory == L'"' && end[-1] == L'"') {
            ++directory;
            --end;
        }
        const size_t length = (size_t)(end - directory);
        if (fdn_process_windows_absolute(directory, length)) {
            wchar_t *candidate = fdn_alloc((length + name_length + 6) * sizeof(*candidate));
            wchar_t *ending = candidate + length + 1 + name_length;
            (void)memcpy(candidate, directory, length * sizeof(*candidate));
            candidate[length] = L'\\';
            (void)memcpy(candidate + length + 1, name, (name_length + 1) * sizeof(*candidate));
            for (size_t index = 0; index < (complete ? 1u : 2u) && found == NULL; ++index) {
                if (!complete) {
                    (void)memcpy(ending, endings[index], 5 * sizeof(*ending));
                }
                if (fdn_process_windows_file(candidate)) {
                    found = candidate;
                }
            }
            if (found == NULL) {
                fdn_dealloc(candidate);
            }
        }
        if (next == NULL) {
            break;
        }
        directory = next + 1;
    }
    fdn_dealloc(search);
    return found;
}

/* A name without a directory is a program of PATH, as on the other systems. */
wchar_t *fdn_process_windows_program(const fdn_process *process) {
    wchar_t *name = fdn_process_windows_text(&process->program);
    if (name == NULL || wcspbrk(name, L"\\/:") != NULL) {
        return name;
    }
    wchar_t *found = fdn_process_windows_search(name);
    if (found == NULL) {
        return name;
    }
    fdn_dealloc(name);
    return found;
}

typedef struct fdn_wide_builder {
    wchar_t *data;
    size_t length;
    size_t capacity;
} fdn_wide_builder;

static int fdn_wide_reserve(fdn_wide_builder *builder, size_t extra) {
    size_t required;
    size_t next;
    wchar_t *replacement;
    if (extra > SIZE_MAX - builder->length) {
        return 0;
    }
    required = builder->length + extra;
    if (required <= builder->capacity) {
        return 1;
    }
    next = builder->capacity == 0 ? 64 : builder->capacity;
    while (next < required) {
        if (next > SIZE_MAX / 2) {
            return 0;
        }
        next *= 2;
    }
    if (next > SIZE_MAX / sizeof(*replacement)) {
        return 0;
    }
    replacement = fdn_alloc(next * sizeof(*replacement));
    if (builder->length != 0) {
        (void)memcpy(replacement, builder->data,
                     builder->length * sizeof(*replacement));
    }
    fdn_dealloc(builder->data);
    builder->data = replacement;
    builder->capacity = next;
    return 1;
}

static int fdn_wide_append(fdn_wide_builder *builder, wchar_t value) {
    if (!fdn_wide_reserve(builder, 1)) {
        return 0;
    }
    builder->data[builder->length++] = value;
    return 1;
}

static int fdn_wide_argument(fdn_wide_builder *builder, const wchar_t *value) {
    const size_t length = wcslen(value);
    size_t index;
    int quote = length == 0;
    for (index = 0; index < length; ++index) {
        if (value[index] == L' ' || value[index] == L'\t' ||
            value[index] == L'"') {
            quote = 1;
            break;
        }
    }
    if (!quote) {
        if (!fdn_wide_reserve(builder, length)) {
            return 0;
        }
        (void)memcpy(builder->data + builder->length, value,
                     length * sizeof(*value));
        builder->length += length;
        return 1;
    }
    if (!fdn_wide_append(builder, L'"')) {
        return 0;
    }
    index = 0;
    while (index < length) {
        size_t slashes = 0;
        while (index < length && value[index] == L'\\') {
            ++slashes;
            ++index;
        }
        if (index == length) {
            while (slashes-- != 0) {
                if (!fdn_wide_append(builder, L'\\') ||
                    !fdn_wide_append(builder, L'\\')) {
                    return 0;
                }
            }
            break;
        }
        if (value[index] == L'"') {
            while (slashes-- != 0) {
                if (!fdn_wide_append(builder, L'\\') ||
                    !fdn_wide_append(builder, L'\\')) {
                    return 0;
                }
            }
            if (!fdn_wide_append(builder, L'\\') ||
                !fdn_wide_append(builder, L'"')) {
                return 0;
            }
        } else {
            while (slashes-- != 0) {
                if (!fdn_wide_append(builder, L'\\')) {
                    return 0;
                }
            }
            if (!fdn_wide_append(builder, value[index])) {
                return 0;
            }
        }
        ++index;
    }
    return fdn_wide_append(builder, L'"');
}

wchar_t *fdn_process_windows_command(const fdn_process *process) {
    fdn_wide_builder builder = {NULL, 0, 0};
    wchar_t *value = fdn_process_windows_text(&process->program);
    size_t index;
    if (value == NULL || !fdn_wide_argument(&builder, value)) {
        fdn_dealloc(value);
        fdn_dealloc(builder.data);
        return NULL;
    }
    fdn_dealloc(value);
    for (index = 0; index < process->argument_count; ++index) {
        value = fdn_process_windows_text(&process->arguments[index]);
        if (value == NULL || !fdn_wide_append(&builder, L' ') ||
            !fdn_wide_argument(&builder, value)) {
            fdn_dealloc(value);
            fdn_dealloc(builder.data);
            return NULL;
        }
        fdn_dealloc(value);
    }
    if (!fdn_wide_append(&builder, L'\0')) {
        fdn_dealloc(builder.data);
        return NULL;
    }
    return builder.data;
}

static int fdn_wide_compare(const void *left, const void *right) {
    const wchar_t *const *left_value = left;
    const wchar_t *const *right_value = right;
    return _wcsicmp(*left_value, *right_value);
}

static size_t fdn_wide_environment_name_length(const wchar_t *value) {
    size_t length = value[0] == L'=' ? 1 : 0;
    while (value[length] != L'\0' && value[length] != L'=') {
        ++length;
    }
    return length;
}

static int fdn_wide_environment_name_equal(const wchar_t *left,
                                           const wchar_t *right) {
    const size_t left_length = fdn_wide_environment_name_length(left);
    const size_t right_length = fdn_wide_environment_name_length(right);
    return left_length == right_length && _wcsnicmp(left, right, left_length) == 0;
}

static void fdn_wide_environment_entries_close(wchar_t **entries, size_t count) {
    size_t index;
    for (index = 0; index < count; ++index) {
        fdn_dealloc(entries[index]);
    }
    fdn_dealloc(entries);
}

wchar_t *fdn_process_windows_environment(const fdn_process *process) {
    wchar_t **entries = NULL;
    wchar_t **overrides = NULL;
    wchar_t *inherited = NULL;
    wchar_t *block;
    size_t inherited_count = 0;
    size_t entry_count = 0;
    size_t total = 1;
    size_t offset = 0;
    size_t index;
    if (process->inherit_environment && process->environment_count == 0) {
        return NULL;
    }
    if (process->environment_count != 0) {
        overrides = fdn_alloc(process->environment_count * sizeof(*overrides));
    }
    for (index = 0; index < process->environment_count; ++index) {
        overrides[index] = fdn_process_windows_text(&process->environment[index]);
        if (overrides[index] == NULL) {
            fdn_wide_environment_entries_close(overrides, index);
            return NULL;
        }
    }
    if (process->inherit_environment) {
        wchar_t *cursor;
        inherited = GetEnvironmentStringsW();
        if (inherited == NULL) {
            fdn_wide_environment_entries_close(overrides, process->environment_count);
            return NULL;
        }
        cursor = inherited;
        while (*cursor != L'\0') {
            ++inherited_count;
            cursor += wcslen(cursor) + 1;
        }
    }
    if (inherited_count > SIZE_MAX - process->environment_count) {
        if (inherited != NULL) {
            (void)FreeEnvironmentStringsW(inherited);
        }
        fdn_wide_environment_entries_close(overrides, process->environment_count);
        return NULL;
    }
    if (inherited_count + process->environment_count >
        SIZE_MAX / sizeof(*entries)) {
        if (inherited != NULL) {
            (void)FreeEnvironmentStringsW(inherited);
        }
        fdn_wide_environment_entries_close(overrides,
                                           process->environment_count);
        return NULL;
    }
    if (inherited_count + process->environment_count != 0) {
        entries = fdn_alloc((inherited_count + process->environment_count) *
                            sizeof(*entries));
    }
    if (inherited != NULL) {
        wchar_t *cursor = inherited;
        while (*cursor != L'\0') {
            bool overridden = false;
            const size_t length = wcslen(cursor);
            for (index = 0; index < process->environment_count; ++index) {
                if (fdn_wide_environment_name_equal(cursor, overrides[index])) {
                    overridden = true;
                    break;
                }
            }
            if (!overridden) {
                entries[entry_count] =
                    fdn_alloc((length + 1) * sizeof(*entries[entry_count]));
                (void)memcpy(entries[entry_count], cursor,
                             (length + 1) * sizeof(*entries[entry_count]));
                ++entry_count;
            }
            cursor += length + 1;
        }
        (void)FreeEnvironmentStringsW(inherited);
    }
    for (index = 0; index < process->environment_count; ++index) {
        entries[entry_count++] = overrides[index];
    }
    fdn_dealloc(overrides);
    for (index = 0; index < entry_count; ++index) {
        const size_t length = wcslen(entries[index]);
        if (length > SIZE_MAX - total - 1) {
            fdn_wide_environment_entries_close(entries, entry_count);
            return NULL;
        }
        total += length + 1;
    }
    if (entry_count == 0) {
        ++total;
    } else if (entry_count > 1) {
        qsort(entries, entry_count, sizeof(*entries), fdn_wide_compare);
    }
    if (total > SIZE_MAX / sizeof(*block)) {
        fdn_wide_environment_entries_close(entries, entry_count);
        return NULL;
    }
    block = fdn_alloc(total * sizeof(*block));
    for (index = 0; index < entry_count; ++index) {
        const size_t length = wcslen(entries[index]);
        (void)memcpy(block + offset, entries[index], length * sizeof(*block));
        offset += length;
        block[offset++] = L'\0';
    }
    block[offset++] = L'\0';
    if (entry_count == 0) {
        block[offset] = L'\0';
    }
    fdn_wide_environment_entries_close(entries, entry_count);
    return block;
}

int32_t fdn_process_windows_cwd(const fdn_process *process,
                                wchar_t **working_directory) {
    DWORD attributes;
    *working_directory = NULL;
    if (!process->has_working_directory) {
        return 0;
    }
    *working_directory = fdn_process_windows_text(&process->working_directory);
    if (*working_directory == NULL) {
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    attributes = GetFileAttributesW(*working_directory);
    if (attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        fdn_dealloc(*working_directory);
        *working_directory = NULL;
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    return 0;
}

typedef struct fdn_windows_capture {
    HANDLE pipe;
    fdn_process_capture *capture;
} fdn_windows_capture;

static DWORD WINAPI fdn_process_windows_reader(void *context) {
    fdn_windows_capture *reader = context;
    uint8_t buffer[4096];
    for (;;) {
        DWORD count = 0;
        if (ReadFile(reader->pipe, buffer, sizeof(buffer), &count, NULL) == 0) {
            if (GetLastError() != ERROR_BROKEN_PIPE) {
                reader->capture->failed = true;
            }
            break;
        }
        if (count == 0) {
            break;
        }
        (void)fdn_process_capture_append(reader->capture, buffer, (size_t)count);
    }
    return 0;
}

static HANDLE fdn_process_windows_standard_handle(
    DWORD stream, DWORD access, SECURITY_ATTRIBUTES *security)
{
    const HANDLE current = GetStdHandle(stream);
    HANDLE inherited = NULL;
    if (current != NULL && current != INVALID_HANDLE_VALUE) {
        (void)DuplicateHandle(GetCurrentProcess(), current,
                              GetCurrentProcess(), &inherited, 0, TRUE,
                              DUPLICATE_SAME_ACCESS);
    }
    if (inherited == NULL) {
        inherited = CreateFileW(L"NUL", access, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    return inherited == INVALID_HANDLE_VALUE ? NULL : inherited;
}

static int32_t fdn_process_run_platform(const fdn_process *process,
                                        int32_t *exit_code,
                                        uint64_t *stdout_handle,
                                        uint64_t *stderr_handle) {
    const bool foreground = stdout_handle == NULL;
    SECURITY_ATTRIBUTES security = {sizeof(security), NULL, TRUE};
    STARTUPINFOEXW startup;
    PROCESS_INFORMATION information;
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = NULL;
    SIZE_T attributes_size = 0;
    HANDLE inherited[3];
    HANDLE stdin_handle = NULL;
    HANDLE stdout_read = NULL;
    HANDLE stdout_write = NULL;
    HANDLE stderr_read = NULL;
    HANDLE stderr_write = NULL;
    HANDLE stdout_thread = NULL;
    HANDLE stderr_thread = NULL;
    HANDLE job = NULL;
    const DWORD timeout = process->timeout_ms == 0 ? INFINITE : (DWORD)process->timeout_ms;
    fdn_process_capture stdout_capture = {NULL, 0, 0, process->output_limit, false, false};
    fdn_process_capture stderr_capture = {NULL, 0, 0, process->output_limit, false, false};
    fdn_windows_capture stdout_context = {NULL, &stdout_capture};
    fdn_windows_capture stderr_context = {NULL, &stderr_capture};
    wchar_t *program = fdn_process_windows_program(process);
    wchar_t *command = fdn_process_windows_command(process);
    wchar_t *environment = fdn_process_windows_environment(process);
    wchar_t *working_directory = NULL;
    DWORD child_status = 0;
    int32_t status = fdn_process_windows_cwd(process, &working_directory);
    BOOL created = FALSE;
    BOOL attributes_initialized = FALSE;
    (void)memset(&startup, 0, sizeof(startup));
    (void)memset(&information, 0, sizeof(information));
    startup.StartupInfo.cb = sizeof(startup);
    if (status != 0) {
        goto cleanup;
    }
    if (program == NULL || command == NULL ||
        (fdn_process_environment_block_required(process) && environment == NULL)) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    if (foreground) {
        stdout_write = fdn_process_windows_standard_handle(STD_OUTPUT_HANDLE, GENERIC_WRITE, &security);
        stderr_write = fdn_process_windows_standard_handle(STD_ERROR_HANDLE, GENERIC_WRITE, &security);
        if (stdout_write == NULL || stderr_write == NULL) {
            status = FDN_PROCESS_IO;
            goto cleanup;
        }
    } else if (CreatePipe(&stdout_read, &stdout_write, &security, 0) == 0 ||
               SetHandleInformation(stdout_read, HANDLE_FLAG_INHERIT, 0) == 0 ||
               CreatePipe(&stderr_read, &stderr_write, &security, 0) == 0 ||
               SetHandleInformation(stderr_read, HANDLE_FLAG_INHERIT, 0) == 0) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    stdin_handle = fdn_process_windows_standard_handle(STD_INPUT_HANDLE, GENERIC_READ, &security);
    if (stdin_handle == NULL) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    inherited[0] = stdin_handle;
    inherited[1] = stdout_write;
    inherited[2] = stderr_write;
    (void)InitializeProcThreadAttributeList(NULL, 1, 0, &attributes_size);
    if (attributes_size == 0) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    attributes = fdn_alloc(attributes_size);
    if (InitializeProcThreadAttributeList(attributes, 1, 0,
                                          &attributes_size) == 0) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    attributes_initialized = TRUE;
    if (UpdateProcThreadAttribute(
            attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            inherited, sizeof(inherited), NULL, NULL) == 0) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    startup.lpAttributeList = attributes;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = stdin_handle;
    startup.StartupInfo.hStdOutput = stdout_write;
    startup.StartupInfo.hStdError = stderr_write;
    if (timeout != INFINITE) {
        job = CreateJobObjectW(NULL, NULL);
        if (job == NULL) {
            status = fdn_process_windows_status(GetLastError());
            goto cleanup;
        }
    }
    if (foreground) {
        fdn_flush_output();
    }
    created = CreateProcessW(program, command, NULL, NULL, TRUE,
                             CREATE_UNICODE_ENVIRONMENT | (foreground ? 0 : CREATE_NO_WINDOW) |
                                 EXTENDED_STARTUPINFO_PRESENT |
                                 (job == NULL ? 0 : CREATE_SUSPENDED),
                             fdn_process_environment_block_required(process) ? environment : NULL,
                             working_directory, &startup.StartupInfo,
                             &information);
    if (!created) {
        status = fdn_process_windows_status(GetLastError());
        goto cleanup;
    }
    if (job != NULL &&
        (!AssignProcessToJobObject(job, information.hProcess) ||
         ResumeThread(information.hThread) == (DWORD)-1)) {
        status = fdn_process_windows_status(GetLastError());
        (void)TerminateProcess(information.hProcess, 1);
        goto cleanup;
    }
    (void)CloseHandle(stdout_write);
    stdout_write = NULL;
    (void)CloseHandle(stderr_write);
    stderr_write = NULL;
    if (!foreground) {
        stdout_context.pipe = stdout_read;
        stderr_context.pipe = stderr_read;
        stdout_thread = CreateThread(NULL, 0, fdn_process_windows_reader,
                                     &stdout_context, 0, NULL);
        stderr_thread = CreateThread(NULL, 0, fdn_process_windows_reader,
                                     &stderr_context, 0, NULL);
        if (stdout_thread == NULL || stderr_thread == NULL) {
            (void)TerminateProcess(information.hProcess, 1);
            status = FDN_PROCESS_RESOURCE_LIMIT;
            goto cleanup;
        }
    }
    const HANDLE handles[] = {information.hProcess, stdout_thread, stderr_thread};
    const DWORD handle_count = foreground ? 1 : 3;
    const DWORD waited = WaitForMultipleObjects(handle_count, handles, TRUE, timeout);
    if (waited == WAIT_TIMEOUT) {
        if (!TerminateJobObject(job, 124) ||
            WaitForMultipleObjects(handle_count, handles, TRUE, INFINITE) != WAIT_OBJECT_0) {
            status = FDN_PROCESS_IO;
            goto cleanup;
        }
        child_status = 124;
    } else if (waited != WAIT_OBJECT_0 ||
               !GetExitCodeProcess(information.hProcess, &child_status)) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    if (foreground) {
        *exit_code = (int32_t)child_status;
        goto cleanup;
    }
    if (stdout_capture.failed || stderr_capture.failed) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    if (stdout_capture.exceeded || stderr_capture.exceeded) {
        status = FDN_PROCESS_OUTPUT_LIMIT;
        goto cleanup;
    }
    *exit_code = (int32_t)child_status;
    status = fdn_process_finish_capture(&stdout_capture, stdout_handle);
    if (status == 0) {
        status = fdn_process_finish_capture(&stderr_capture, stderr_handle);
        if (status != 0) {
            foundation_runtime_bytes_close(stdout_handle);
        }
    }

cleanup:
    if (job != NULL) {
        if (created && status != 0) (void)TerminateJobObject(job, 1);
        (void)CloseHandle(job);
    }
    if (created && information.hProcess != NULL && status != 0) {
        (void)WaitForSingleObject(information.hProcess, INFINITE);
    }
    if (stdout_thread != NULL) {
        (void)WaitForSingleObject(stdout_thread, INFINITE);
        (void)CloseHandle(stdout_thread);
    }
    if (stderr_thread != NULL) {
        (void)WaitForSingleObject(stderr_thread, INFINITE);
        (void)CloseHandle(stderr_thread);
    }
    if (stdout_read != NULL) {
        (void)CloseHandle(stdout_read);
    }
    if (stdout_write != NULL) {
        (void)CloseHandle(stdout_write);
    }
    if (stderr_read != NULL) {
        (void)CloseHandle(stderr_read);
    }
    if (stderr_write != NULL) {
        (void)CloseHandle(stderr_write);
    }
    if (stdin_handle != NULL) {
        (void)CloseHandle(stdin_handle);
    }
    if (information.hThread != NULL) {
        (void)CloseHandle(information.hThread);
    }
    if (information.hProcess != NULL) {
        (void)CloseHandle(information.hProcess);
    }
    if (attributes_initialized) {
        DeleteProcThreadAttributeList(attributes);
    }
    if (attributes != NULL) {
        fdn_dealloc(attributes);
    }
    fdn_dealloc(program);
    fdn_dealloc(command);
    fdn_dealloc(environment);
    fdn_dealloc(working_directory);
    if (status != 0) {
        fdn_dealloc(stdout_capture.data);
        fdn_dealloc(stderr_capture.data);
    }
    return status;
}
#else
int32_t fdn_process_posix_status(int error) {
    if (error == ENOENT) {
        return FDN_PROCESS_NOT_FOUND;
    }
    if (error == EACCES || error == EPERM || error == ENOEXEC) {
        return FDN_PROCESS_PERMISSION;
    }
    if (error == E2BIG || error == EMFILE || error == ENFILE || error == ENOMEM ||
        error == EAGAIN) {
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
    return FDN_PROCESS_IO;
}

static char *fdn_process_posix_text(const fdn_string *value) {
    char *result;
    if (!fdn_process_text_valid(value, true) || value->length == SIZE_MAX) {
        return NULL;
    }
    result = fdn_alloc(value->length + 1);
    if (value->length != 0) {
        (void)memcpy(result, value->data, value->length);
    }
    result[value->length] = '\0';
    return result;
}

static void fdn_process_posix_strings_close(char **values, size_t count) {
    size_t index;
    if (values == NULL) {
        return;
    }
    for (index = 0; index < count; ++index) {
        fdn_dealloc(values[index]);
    }
    fdn_dealloc(values);
}

char **fdn_process_posix_argv(const fdn_process *process) {
    char **values = fdn_alloc((process->argument_count + 2) * sizeof(*values));
    size_t index;
    values[0] = fdn_process_posix_text(&process->program);
    if (values[0] == NULL) {
        fdn_dealloc(values);
        return NULL;
    }
    for (index = 0; index < process->argument_count; ++index) {
        values[index + 1] = fdn_process_posix_text(&process->arguments[index]);
        if (values[index + 1] == NULL) {
            fdn_process_posix_strings_close(values, index + 1);
            return NULL;
        }
    }
    values[process->argument_count + 1] = NULL;
    return values;
}

char **fdn_process_posix_environment(const fdn_process *process) {
    size_t inherited_count = 0;
    size_t count = 0;
    char **values;
    size_t index;
    if (process->inherit_environment) {
        while (environ[inherited_count] != NULL) {
            ++inherited_count;
        }
    }
    if (process->environment_count == SIZE_MAX ||
        inherited_count > SIZE_MAX - process->environment_count - 1) {
        return NULL;
    }
    values = fdn_alloc((inherited_count + process->environment_count + 1) *
                       sizeof(*values));
    for (index = 0; index < inherited_count; ++index) {
        const char *entry = environ[index];
        const char *separator = strchr(entry, '=');
        bool overridden = false;
        size_t override_index;
        if (separator != NULL) {
            const size_t name_length = (size_t)(separator - entry);
            for (override_index = 0; override_index < process->environment_count;
                 ++override_index) {
                const fdn_string *override =
                    &process->environment[override_index];
                if (fdn_process_environment_name_length(override) == name_length &&
                    memcmp(entry, override->data, name_length) == 0) {
                    overridden = true;
                    break;
                }
            }
        }
        if (!overridden) {
            const size_t length = strlen(entry);
            values[count] = fdn_alloc(length + 1);
            (void)memcpy(values[count], entry, length + 1);
            ++count;
        }
    }
    for (index = 0; index < process->environment_count; ++index) {
        values[count] = fdn_process_posix_text(&process->environment[index]);
        if (values[count] == NULL) {
            fdn_process_posix_strings_close(values, count);
            return NULL;
        }
        ++count;
    }
    values[count] = NULL;
    return values;
}

int32_t fdn_process_posix_cwd(const fdn_process *process,
                              char **working_directory) {
    struct stat info;
    *working_directory = NULL;
    if (!process->has_working_directory) {
        return 0;
    }
    *working_directory = fdn_process_posix_text(&process->working_directory);
    if (*working_directory == NULL || stat(*working_directory, &info) != 0 ||
        !S_ISDIR(info.st_mode)) {
        fdn_dealloc(*working_directory);
        *working_directory = NULL;
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    return 0;
}

void fdn_process_posix_argv_close(const fdn_process *process, char **values) {
    fdn_process_posix_strings_close(values, process->argument_count + 1);
}

void fdn_process_posix_environment_close(const fdn_process *process,
                                         char **values) {
    size_t count = 0;
    (void)process;
    if (values == NULL) {
        return;
    }
    while (values[count] != NULL) {
        ++count;
    }
    fdn_process_posix_strings_close(values, count);
}

static int fdn_process_pipe(int descriptors[2]) {
    if (pipe(descriptors) != 0) {
        return 0;
    }
    if (fcntl(descriptors[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(descriptors[1], F_SETFD, FD_CLOEXEC) != 0) {
        (void)close(descriptors[0]);
        (void)close(descriptors[1]);
        descriptors[0] = -1;
        descriptors[1] = -1;
        return 0;
    }
    return 1;
}

static uint64_t fdn_process_deadline(uint64_t milliseconds) {
    const uint64_t request = atomic_load(&fdn_shell_request_deadline);
    if (milliseconds == 0) return request;
    const uint64_t limit = foundation_runtime_time_monotonic_nanoseconds() +
        milliseconds * UINT64_C(1000000);
    return request != 0 && request < limit ? request : limit;
}

static int fdn_process_remaining_ms(uint64_t deadline) {
    if (deadline == 0) return -1;
    if (atomic_load(&fdn_shell_request_deadline) != 0 &&
        atomic_load(&fdn_shell_request_cancelled)) return 0;
    const uint64_t now = foundation_runtime_time_monotonic_nanoseconds();
    if (now >= deadline) return 0;
    return (int)((deadline - now + UINT64_C(999999)) / UINT64_C(1000000));
}

static bool fdn_process_timed_group(uint64_t deadline) {
    return deadline != 0 && !isatty(STDIN_FILENO);
}

static void fdn_process_kill_child(pid_t child, bool grouped) {
    (void)kill(grouped ? -child : child, SIGKILL);
}

static pid_t fdn_process_wait_until(pid_t child, int *status, uint64_t deadline) {
    for (;;) {
        const pid_t result = waitpid(child, status, deadline == 0 ? 0 : WNOHANG);
        if (result > 0) return result;
        if (result < 0 && errno != EINTR) return result;
        if (deadline == 0) continue;
        const int remaining = fdn_process_remaining_ms(deadline);
        if (remaining == 0) return 0;
        (void)poll(NULL, 0, remaining < 10 ? remaining : 10);
    }
}

static int fdn_process_posix_read(int descriptor, fdn_process_capture *capture, uint64_t deadline) {
    uint8_t buffer[4096];
    for (;;) {
        const ssize_t count = read(descriptor, buffer, sizeof(buffer));
        if (count > 0) {
            (void)fdn_process_capture_append(capture, buffer, (size_t)count);
            if (fdn_process_remaining_ms(deadline) == 0) return 1;
            continue;
        }
        if (count == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 1;
        }
        capture->failed = true;
        return 0;
    }
}

static int32_t fdn_process_run_platform(const fdn_process *process,
                                        int32_t *exit_code,
                                        uint64_t *stdout_handle,
                                        uint64_t *stderr_handle) {
    int stdout_pipe[2] = {-1, -1};
    int stderr_pipe[2] = {-1, -1};
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    int actions_ready = 0;
    bool attributes_ready = false;
    char **arguments = NULL;
    char **environment = NULL;
    char *working_directory = NULL;
    pid_t child = 0;
    int child_status = 0;
    fdn_process_capture stdout_capture = {NULL, 0, 0, process->output_limit, false, false};
    fdn_process_capture stderr_capture = {NULL, 0, 0, process->output_limit, false, false};
    int32_t status = fdn_process_posix_cwd(process, &working_directory);
    int spawned = 0;
    const uint64_t deadline = fdn_process_deadline(process->timeout_ms);
    const bool grouped = fdn_process_timed_group(deadline);
    bool timed_out = false;
    if (status != 0) {
        goto cleanup;
    }
    arguments = fdn_process_posix_argv(process);
    environment = fdn_process_posix_environment(process);
    if (arguments == NULL || environment == NULL) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    if (!fdn_process_pipe(stdout_pipe) || !fdn_process_pipe(stderr_pipe)) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    if (posix_spawn_file_actions_init(&actions) != 0) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    actions_ready = 1;
    if (posix_spawn_file_actions_adddup2(&actions, stdout_pipe[1], STDOUT_FILENO) != 0 ||
        posix_spawn_file_actions_adddup2(&actions,
            process->redirections.merge_stderr ? stdout_pipe[1] : stderr_pipe[1], STDERR_FILENO) != 0 ||
        posix_spawn_file_actions_addclose(&actions, stdout_pipe[0]) != 0 ||
        posix_spawn_file_actions_addclose(&actions, stderr_pipe[0]) != 0 ||
        (working_directory != NULL &&
         posix_spawn_file_actions_addchdir_np(&actions, working_directory) != 0)) {
        status = FDN_PROCESS_RESOURCE_LIMIT;
        goto cleanup;
    }
    if (grouped) {
        status = posix_spawnattr_init(&attributes);
        if (status == 0) {
            attributes_ready = true;
            status = posix_spawnattr_setpgroup(&attributes, 0);
        }
        if (status == 0) status = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
        if (status != 0) {
            status = fdn_process_posix_status(status);
            goto cleanup;
        }
    }
    status = posix_spawnp(&child, arguments[0], &actions, attributes_ready ? &attributes : NULL, arguments,
                          environment);
    if (status != 0) {
        status = fdn_process_posix_status(status);
        goto cleanup;
    }
    spawned = 1;
    (void)close(stdout_pipe[1]);
    stdout_pipe[1] = -1;
    (void)close(stderr_pipe[1]);
    stderr_pipe[1] = -1;
    if (fcntl(stdout_pipe[0], F_SETFL,
              fcntl(stdout_pipe[0], F_GETFL, 0) | O_NONBLOCK) < 0 ||
        fcntl(stderr_pipe[0], F_SETFL,
              fcntl(stderr_pipe[0], F_GETFL, 0) | O_NONBLOCK) < 0) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    while (stdout_pipe[0] >= 0 || stderr_pipe[0] >= 0) {
        struct pollfd descriptors[2];
        nfds_t count = 0;
        int polled;
        if (stdout_pipe[0] >= 0) {
            descriptors[count].fd = stdout_pipe[0];
            descriptors[count].events = POLLIN | POLLHUP;
            descriptors[count].revents = 0;
            ++count;
        }
        if (stderr_pipe[0] >= 0) {
            descriptors[count].fd = stderr_pipe[0];
            descriptors[count].events = POLLIN | POLLHUP;
            descriptors[count].revents = 0;
            ++count;
        }
        const int remaining = fdn_process_remaining_ms(deadline);
        const int interval = atomic_load(&fdn_shell_request_deadline) != 0 && remaining > 25
            ? 25 : remaining;
        polled = poll(descriptors, count, interval);
        if (fdn_process_remaining_ms(deadline) == 0) {
            timed_out = true;
            break;
        }
        if (polled == 0) continue;
        if (polled < 0) {
            if (errno == EINTR) {
                continue;
            }
            status = FDN_PROCESS_IO;
            goto cleanup;
        }
        for (count = 0; count < 2; ++count) {
            const int descriptor = count == 0 ? stdout_pipe[0] : stderr_pipe[0];
            fdn_process_capture *capture = count == 0 ? &stdout_capture
                                                       : &stderr_capture;
            size_t poll_index;
            if (descriptor < 0) {
                continue;
            }
            poll_index = descriptors[0].fd == descriptor ? 0 : 1;
            if ((descriptors[poll_index].revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
                continue;
            }
            if (!fdn_process_posix_read(descriptor, capture, deadline)) {
                (void)close(descriptor);
                if (count == 0) {
                    stdout_pipe[0] = -1;
                } else {
                    stderr_pipe[0] = -1;
                }
            }
        }
    }
    if (!timed_out) {
        const pid_t waited = fdn_process_wait_until(child, &child_status, deadline);
        if (waited < 0) {
            status = FDN_PROCESS_IO;
            goto cleanup;
        }
        timed_out = waited == 0;
    }
    if (timed_out) {
        fdn_process_kill_child(child, grouped);
        (void)fdn_process_wait_until(child, &child_status, 0);
    }
    spawned = 0;
    if (stdout_capture.failed || stderr_capture.failed) {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    if (stdout_capture.exceeded || stderr_capture.exceeded) {
        status = FDN_PROCESS_OUTPUT_LIMIT;
        goto cleanup;
    }
    if (timed_out) {
        *exit_code = 124;
    } else if (WIFEXITED(child_status)) {
        *exit_code = WEXITSTATUS(child_status);
    } else if (WIFSIGNALED(child_status)) {
        *exit_code = 128 + WTERMSIG(child_status);
    } else {
        status = FDN_PROCESS_IO;
        goto cleanup;
    }
    status = fdn_process_finish_capture(&stdout_capture, stdout_handle);
    if (status == 0) {
        status = fdn_process_finish_capture(&stderr_capture, stderr_handle);
        if (status != 0) {
            foundation_runtime_bytes_close(stdout_handle);
        }
    }

cleanup:
    if (stdout_pipe[0] >= 0) {
        (void)close(stdout_pipe[0]);
    }
    if (stdout_pipe[1] >= 0) {
        (void)close(stdout_pipe[1]);
    }
    if (stderr_pipe[0] >= 0) {
        (void)close(stderr_pipe[0]);
    }
    if (stderr_pipe[1] >= 0) {
        (void)close(stderr_pipe[1]);
    }
    if (spawned) {
        fdn_process_kill_child(child, grouped);
        (void)fdn_process_wait_until(child, &child_status, 0);
    }
    if (actions_ready) {
        (void)posix_spawn_file_actions_destroy(&actions);
    }
    if (attributes_ready) (void)posix_spawnattr_destroy(&attributes);
    fdn_process_posix_argv_close(process, arguments);
    fdn_process_posix_environment_close(process, environment);
    fdn_dealloc(working_directory);
    if (status != 0) {
        fdn_dealloc(stdout_capture.data);
        fdn_dealloc(stderr_capture.data);
    }
    return status;
}
#endif

#if !defined(_WIN32)
static int fdn_process_spawn_inherited(pid_t *child, char **args, char **environment,
                                       const char *working_directory, int input, int output, int error,
                                       bool grouped) {
    posix_spawnattr_t attributes;
    posix_spawn_file_actions_t actions;
    sigset_t signals;
    int status = posix_spawnattr_init(&attributes);
    if (status != 0) {
        return status;
    }
    status = posix_spawn_file_actions_init(&actions);
    if (status != 0) {
        (void)posix_spawnattr_destroy(&attributes);
        return status;
    }
    (void)sigemptyset(&signals);
    (void)sigaddset(&signals, SIGINT);
    (void)sigaddset(&signals, SIGQUIT);
    status = posix_spawnattr_setsigdefault(&attributes, &signals);
    if (status == 0) {
        status = posix_spawnattr_setflags(&attributes,
            POSIX_SPAWN_SETSIGDEF | (grouped ? POSIX_SPAWN_SETPGROUP : 0));
    }
    if (status == 0 && grouped) {
        status = posix_spawnattr_setpgroup(&attributes, 0);
    }
    if (status == 0 && working_directory != NULL) {
        status = posix_spawn_file_actions_addchdir_np(&actions, working_directory);
    }
    if (status == 0 && input >= 0) {
        status = posix_spawn_file_actions_adddup2(&actions, input, STDIN_FILENO);
    }
    if (status == 0 && output >= 0) {
        status = posix_spawn_file_actions_adddup2(&actions, output, STDOUT_FILENO);
    }
    if (status == 0 && error >= 0) {
        status = posix_spawn_file_actions_adddup2(&actions, error, STDERR_FILENO);
    }
    if (status == 0) {
        status = posix_spawnp(child, args[0], &actions, &attributes, args, environment);
    }
    (void)posix_spawn_file_actions_destroy(&actions);
    (void)posix_spawnattr_destroy(&attributes);
    return status;
}
#endif

#if !defined(_WIN32)
static int32_t fdn_process_open_redirections(
    const fdn_process_redirections *redirections, int streams[3], int opened[3]) {
    int32_t status = 0;
    for (size_t index = 0; index < 3; ++index) {
        const fdn_string *path = &redirections->paths[index];
        if (path->length == 0) {
            continue;
        }
        if (index == 2 && redirections->append[1] == redirections->append[2] &&
            fdn_string_equal(redirections->paths[1], *path)) {
            streams[index] = opened[1];
            continue;
        }
        char *file = fdn_process_posix_text(path);
        if (file == NULL) {
            status = FDN_PROCESS_INVALID_ARGUMENT;
            break;
        }
        const int writing = O_WRONLY | O_CREAT | (redirections->append[index] ? O_APPEND : O_TRUNC);
        int descriptor = open(file, (index == 0 ? O_RDONLY : writing) | O_CLOEXEC, 0666);
        const int reason = errno;
        fdn_dealloc(file);
        if (descriptor < 0) {
            status = fdn_process_posix_status(reason);
            break;
        }
        if (descriptor < 3) {
            const int replacement = fcntl(descriptor, F_DUPFD_CLOEXEC, 3);
            const int duplicate_error = errno;
            (void)close(descriptor);
            if (replacement < 0) {
                status = fdn_process_posix_status(duplicate_error);
                break;
            }
            descriptor = replacement;
        }
        opened[index] = descriptor;
        streams[index] = descriptor;
    }
    if (status == 0 && redirections->merge_stderr) {
        streams[2] = streams[1] >= 0 ? streams[1] : STDOUT_FILENO;
    }
    return status;
}

static void fdn_process_close_redirections(const int opened[3]) {
    for (size_t index = 0; index < 3; ++index) {
        if (opened[index] >= 0) {
            (void)close(opened[index]);
        }
    }
}

static int fdn_process_exec_search(char **arguments) {
    const char *program = arguments[0];
    if (strchr(program, '/') != NULL) {
        (void)execv(program, arguments);
        return errno;
    }

    char *default_path = NULL;
    const char *search = getenv("PATH");
    if (search == NULL) {
        const size_t length = confstr(_CS_PATH, NULL, 0);
        if (length == 0) {
            return ENOENT;
        }
        default_path = fdn_alloc(length);
        const size_t written = confstr(_CS_PATH, default_path, length);
        if (written == 0 || written > length) {
            fdn_dealloc(default_path);
            return ENOENT;
        }
        search = default_path;
    }

    const size_t program_length = strlen(program);
    int status = ENOENT;
    while (true) {
        const char *delimiter = strchr(search, ':');
        const size_t length = delimiter != NULL ? (size_t)(delimiter - search) : strlen(search);
        if (length > SIZE_MAX - program_length - 2) {
            status = ENOMEM;
            break;
        }
        char *candidate = fdn_alloc(length + program_length + 2);
        size_t offset = 0;
        if (length != 0) {
            (void)memcpy(candidate, search, length);
            candidate[length] = '/';
            offset = length + 1;
        }
        (void)memcpy(candidate + offset, program, program_length + 1);
        (void)execv(candidate, arguments);
        const int error = errno;
        fdn_dealloc(candidate);
        if (error == EACCES) {
            status = EACCES;
        } else if (error != ENOENT && error != ENOTDIR) {
            status = error;
            break;
        }
        if (delimiter == NULL) {
            break;
        }
        search = delimiter + 1;
    }
    fdn_dealloc(default_path);
    return status;
}

static int fdn_process_dup_to(int source, int target) {
    int result;
    do {
        result = dup2(source, target);
    } while (result < 0 && errno == EINTR);
    return result;
}

static int32_t fdn_process_exec_redirected(
    const fdn_process_redirections *redirections, char **arguments) {
    int streams[3] = {-1, -1, -1};
    int opened[3] = {-1, -1, -1};
    int saved[3] = {-1, -1, -1};
    int flags[3] = {0, 0, 0};
    bool changed[3] = {false, false, false};
    int32_t status = fdn_process_open_redirections(redirections, streams, opened);
    for (int index = 0; status == 0 && index < 3; ++index) {
        if (streams[index] < 0) {
            continue;
        }
        flags[index] = fcntl(index, F_GETFD);
        if (flags[index] < 0) {
            if (errno != EBADF) {
                status = fdn_process_posix_status(errno);
            }
            continue;
        }
        saved[index] = fcntl(index, F_DUPFD_CLOEXEC, 3);
        if (saved[index] < 0) {
            status = fdn_process_posix_status(errno);
        }
    }
    for (int index = 0; status == 0 && index < 3; ++index) {
        if (streams[index] < 0) {
            continue;
        }
        if (fdn_process_dup_to(streams[index], index) < 0) {
            status = fdn_process_posix_status(errno);
            break;
        }
        changed[index] = true;
    }
    if (status == 0) {
        status = fdn_process_posix_status(fdn_process_exec_search(arguments));
    }
    for (int index = 0; index < 3; ++index) {
        if (changed[index]) {
            if (saved[index] >= 0) {
                (void)fdn_process_dup_to(saved[index], index);
                (void)fcntl(index, F_SETFD, flags[index]);
            } else {
                (void)close(index);
            }
        }
        if (saved[index] >= 0) {
            (void)close(saved[index]);
        }
    }
    fdn_process_close_redirections(opened);
    return status;
}
#endif

int32_t foundation_runtime_process_replace(uint64_t handle) {
    const fdn_process *process = fdn_process_from_handle(handle);
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (process->has_working_directory || fdn_process_environment_block_required(process)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
#if defined(_WIN32)
    return FDN_PROCESS_UNAVAILABLE;
#else
    char **arguments = fdn_process_posix_argv(process);
    if (arguments == NULL) {
        return FDN_PROCESS_RESOURCE_LIMIT;
    }
    fdn_flush_output();
    const int32_t status = fdn_process_has_redirections(process)
        ? fdn_process_exec_redirected(&process->redirections, arguments)
        : fdn_process_posix_status(fdn_process_exec_search(arguments));
    fdn_process_posix_argv_close(process, arguments);
    return status;
#endif
}

#if !defined(_WIN32)
static int32_t fdn_process_start_foreground(const fdn_process *process, int input, int output,
                                            int error, bool grouped, pid_t *child) {
    char *working_directory = NULL;
    int32_t status = fdn_process_posix_cwd(process, &working_directory);
    if (status != 0) {
        return status;
    }
    char **arguments = fdn_process_posix_argv(process);
    char **environment = environ;
    const bool own_environment = fdn_process_environment_block_required(process);
    if (own_environment) {
        environment = fdn_process_posix_environment(process);
    }
    int spawned = ENOMEM;
    if (arguments != NULL && environment != NULL) {
        if (output < 0) {
            fdn_flush_output();
        }
        spawned = fdn_process_spawn_inherited(
            child, arguments, environment, working_directory, input, output, error, grouped);
    }
    fdn_process_posix_argv_close(process, arguments);
    if (own_environment) {
        fdn_process_posix_environment_close(process, environment);
    }
    fdn_dealloc(working_directory);
    return spawned == 0 ? 0 : fdn_process_posix_status(spawned);
}

static int32_t fdn_process_start_configured(
    const fdn_process *process, const fdn_process_redirections *redirections,
    int input, int output, int error, bool grouped, pid_t *child) {
    int streams[3] = {input, output, error};
    int opened[3] = {-1, -1, -1};
    int32_t status = fdn_process_open_redirections(redirections, streams, opened);
    if (status == 0) {
        status = fdn_process_start_foreground(
            process, streams[0], streams[1], streams[2], grouped, child);
    }
    fdn_process_close_redirections(opened);
    return status;
}

static int32_t fdn_process_wait_foreground(pid_t child, int32_t *exit_code, uint64_t deadline,
                                           bool grouped, bool *timed_out) {
    int child_status;
    pid_t waited = fdn_process_wait_until(child, &child_status, deadline);
    if (waited == 0) {
        fdn_process_kill_child(child, grouped);
        (void)fdn_process_wait_until(child, &child_status, 0);
        *exit_code = 124;
        if (timed_out != NULL) *timed_out = true;
        return 0;
    }
    if (waited == -1) {
        return fdn_process_posix_status(errno);
    }
    if (WIFEXITED(child_status)) {
        *exit_code = WEXITSTATUS(child_status);
        return 0;
    }
    if (WIFSIGNALED(child_status)) {
        *exit_code = 128 + WTERMSIG(child_status);
        return 0;
    }
    return FDN_PROCESS_IO;
}
#endif

int32_t foundation_runtime_process_run_foreground(uint64_t handle, int32_t *exit_code) {
    const fdn_process *process = fdn_process_from_handle(handle);
    if (exit_code == NULL) {
        fdn_panic_cstr("process exit code output is null");
    }
    *exit_code = 0;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
#if defined(_WIN32)
    if (fdn_process_has_redirections(process)) return FDN_PROCESS_UNAVAILABLE;
    return fdn_process_run_platform(process, exit_code, NULL, NULL);
#else
    pid_t child;
    const uint64_t deadline = fdn_process_deadline(process->timeout_ms);
    const bool grouped = fdn_process_timed_group(deadline);
    const int32_t status = fdn_process_start_configured(
        process, &process->redirections, -1, -1, -1, grouped, &child);
    return status == 0 ? fdn_process_wait_foreground(child, exit_code, deadline, grouped, NULL) : status;
#endif
}

int32_t foundation_runtime_process_run_redirected(
    uint64_t handle, const fdn_string *input, const fdn_string *output,
    const fdn_string *error, bool append, int32_t *exit_code) {
    const fdn_process *process = fdn_process_from_handle(handle);
    if (exit_code == NULL) {
        fdn_panic_cstr("process exit code output is null");
    }
    *exit_code = 0;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (!fdn_process_text_valid(input, true) || !fdn_process_text_valid(output, true) ||
        !fdn_process_text_valid(error, true)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
#if defined(_WIN32)
    (void)append;
    return FDN_PROCESS_UNAVAILABLE;
#else
    const fdn_process_redirections redirections = {
        .paths = {*input, *output, *error},
        .append = {false, append, append},
    };
    pid_t child;
    const uint64_t deadline = fdn_process_deadline(process->timeout_ms);
    const bool grouped = fdn_process_timed_group(deadline);
    const int32_t status = fdn_process_start_configured(
        process, &redirections, -1, -1, -1, grouped, &child);
    return status == 0 ? fdn_process_wait_foreground(child, exit_code, deadline, grouped, NULL) : status;
#endif
}

typedef struct fdn_pipeline_stage {
    const fdn_process *process;
    int32_t exit_code;
#if !defined(_WIN32)
    pid_t child;
#endif
} fdn_pipeline_stage;

typedef struct fdn_pipeline {
    size_t count;
    fdn_pipeline_stage stages[];
} fdn_pipeline;

static int32_t fdn_process_pipeline_run(fdn_pipeline_stage *stages, size_t count,
                                        int capture_output, int capture_error) {
    uint64_t timeout_ms = 0;
    for (size_t index = 0; index < count; ++index) {
        if (stages[index].process == NULL) {
            return FDN_PROCESS_CLOSED;
        }
        const uint64_t stage_timeout = stages[index].process->timeout_ms;
        if (stage_timeout != 0 && (timeout_ms == 0 || stage_timeout < timeout_ms)) {
            timeout_ms = stage_timeout;
        }
        stages[index].exit_code = 0;
    }
#if defined(_WIN32)
    (void)capture_output;
    (void)capture_error;
    return FDN_PROCESS_UNAVAILABLE;
#else
    uint64_t deadline = fdn_process_deadline(timeout_ms);
    const bool grouped = fdn_process_timed_group(deadline);
    int inbound = -1;
    int32_t status = 0;
    size_t started = 0;
    while (started < count) {
        int outgoing[2] = {-1, -1};
        if (started + 1 < count && !fdn_process_pipe(outgoing)) {
            status = FDN_PROCESS_RESOURCE_LIMIT;
            break;
        }
        const fdn_process *process = stages[started].process;
        const int output = started + 1 == count ? capture_output : outgoing[1];
        status = fdn_process_start_configured(process, &process->redirections,
                                              inbound, output, capture_error, grouped, &stages[started].child);
        if (inbound >= 0) {
            (void)close(inbound);
        }
        if (outgoing[1] >= 0) {
            (void)close(outgoing[1]);
        }
        inbound = outgoing[0];
        if (status != 0) {
            break;
        }
        ++started;
    }
    if (inbound >= 0) {
        (void)close(inbound);
    }
    if (status != 0) {
        for (size_t index = 0; index < started; ++index) {
            fdn_process_kill_child(stages[index].child, grouped);
        }
    }
    bool timed_out = false;
    for (size_t index = 0; index < started; ++index) {
        bool expired = false;
        const int32_t waited = fdn_process_wait_foreground(stages[index].child,
            &stages[index].exit_code, deadline, grouped, &expired);
        if (expired) {
            timed_out = true;
            deadline = 0;
            for (size_t rest = index + 1; rest < started; ++rest) {
                fdn_process_kill_child(stages[rest].child, grouped);
            }
        }
        if (timed_out && stages[index].exit_code == 128 + SIGKILL) stages[index].exit_code = 124;
        if (status == 0) {
            status = waited;
        }
    }
    return status;
#endif
}

uint64_t foundation_runtime_process_pipeline_open(uint64_t count) {
    if (count == 0 || count > (SIZE_MAX - sizeof(fdn_pipeline)) / sizeof(fdn_pipeline_stage)) {
        return 0;
    }
    const size_t size = (size_t)count * sizeof(fdn_pipeline_stage);
    fdn_pipeline *pipeline = fdn_alloc(sizeof(*pipeline) + size);
    pipeline->count = (size_t)count;
    (void)memset(pipeline->stages, 0, size);
    return (uint64_t)(uintptr_t)pipeline;
}

void foundation_runtime_process_pipeline_set(uint64_t handle, uint64_t index, uint64_t process) {
    fdn_pipeline *pipeline = (fdn_pipeline *)(uintptr_t)handle;
    if (pipeline == NULL || index >= pipeline->count) {
        fdn_panic_cstr("process pipeline stage is out of bounds");
    }
    pipeline->stages[index].process = fdn_process_from_handle(process);
}

int32_t foundation_runtime_process_pipeline_run(uint64_t handle) {
    fdn_pipeline *pipeline = (fdn_pipeline *)(uintptr_t)handle;
    if (pipeline == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    return fdn_process_pipeline_run(pipeline->stages, pipeline->count, -1, -1);
}

int32_t foundation_runtime_shell_pipeline_capture(uint64_t handle, const fdn_string *output,
                                                   const fdn_string *error) {
#if defined(_WIN32)
    (void)handle;
    (void)output;
    (void)error;
    return FDN_PROCESS_UNAVAILABLE;
#else
    fdn_pipeline *pipeline = (fdn_pipeline *)(uintptr_t)handle;
    if (pipeline == NULL) return FDN_PROCESS_CLOSED;
    if (!fdn_process_text_valid(output, false) || !fdn_process_text_valid(error, false)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
    const fdn_process_redirections redirections = {.paths = {fdn_string_static("", 0), *output, *error}};
    int streams[3] = {-1, -1, -1};
    int opened[3] = {-1, -1, -1};
    int32_t status = fdn_process_open_redirections(&redirections, streams, opened);
    if (status == 0) {
        status = fdn_process_pipeline_run(pipeline->stages, pipeline->count, streams[1], streams[2]);
    }
    fdn_process_close_redirections(opened);
    return status;
#endif
}

int32_t foundation_runtime_process_pipeline_exit(uint64_t handle, uint64_t index) {
    const fdn_pipeline *pipeline = (const fdn_pipeline *)(uintptr_t)handle;
    if (pipeline == NULL || index >= pipeline->count) {
        fdn_panic_cstr("process pipeline exit code is out of bounds");
    }
    return pipeline->stages[index].exit_code;
}

void foundation_runtime_process_pipeline_close(uint64_t handle) {
    fdn_dealloc((void *)(uintptr_t)handle);
}

int32_t foundation_runtime_process_run_pipe(uint64_t producer_handle, uint64_t consumer_handle,
                                            int32_t *producer_exit, int32_t *consumer_exit) {
    if (producer_exit == NULL || consumer_exit == NULL) {
        fdn_panic_cstr("process pipeline exit code output is null");
    }
    fdn_pipeline_stage stages[2] = {
        {.process = fdn_process_from_handle(producer_handle)},
        {.process = fdn_process_from_handle(consumer_handle)},
    };
    const int32_t status = fdn_process_pipeline_run(stages, 2, -1, -1);
    *producer_exit = stages[0].exit_code;
    *consumer_exit = stages[1].exit_code;
    return status;
}

int32_t foundation_runtime_process_change_working_directory(const fdn_string *directory) {
    int32_t status = 0;
    if (!fdn_process_text_valid(directory, false)) {
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
#if defined(_WIN32)
    wchar_t *path = fdn_process_windows_text(directory);
    if (path == NULL) {
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    if (!SetCurrentDirectoryW(path)) {
        DWORD error = GetLastError();
        status = error == ERROR_DIRECTORY ? FDN_PROCESS_INVALID_WORKING_DIRECTORY
                                          : fdn_process_windows_status(error);
    }
#else
    char *path = fdn_process_posix_text(directory);
    if (path == NULL) {
        return FDN_PROCESS_INVALID_WORKING_DIRECTORY;
    }
    if (chdir(path) != 0) {
        int error = errno;
        status = error == ENOTDIR ? FDN_PROCESS_INVALID_WORKING_DIRECTORY
                                 : fdn_process_posix_status(error);
    }
#endif
    fdn_dealloc(path);
    return status;
}

int32_t foundation_runtime_process_run(uint64_t handle, int32_t *exit_code,
                                       uint64_t *stdout_handle,
                                       uint64_t *stderr_handle) {
    const fdn_process *process = (const fdn_process *)(uintptr_t)handle;
    if (exit_code == NULL || stdout_handle == NULL || stderr_handle == NULL) {
        fdn_panic_cstr("process result output is null");
    }
    *exit_code = 0;
    *stdout_handle = 0;
    *stderr_handle = 0;
    if (process == NULL) {
        return FDN_PROCESS_CLOSED;
    }
    if (fdn_process_has_file_redirections(process)) {
        return FDN_PROCESS_INVALID_ARGUMENT;
    }
    return fdn_process_run_platform(process, exit_code, stdout_handle,
                                    stderr_handle);
}
