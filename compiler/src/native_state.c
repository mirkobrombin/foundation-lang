#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <time.h>
#endif

static char *copy_text(const fdn_string *text) {
    if (!text->length || text->length == SIZE_MAX || memchr(text->data, 0, text->length)) return NULL;
    char *copy = malloc(text->length + 1);
    if (!copy) return NULL;
    memcpy(copy, text->data, text->length);
    copy[text->length] = 0;
    return copy;
}

static void set_string(fdn_string *output, const char *text, size_t length) {
    fdn_string_drop(output);
    *output = fdn_string_concat(fdn_string_static(text, length), fdn_string_static("", 0));
}

#ifdef _WIN32
static wchar_t *wide_path(const char *path) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = size > 0 ? malloc((size_t)size * sizeof(*wide)) : NULL;
    if (wide && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, size) != size) {
        free(wide);
        return NULL;
    }
    return wide;
}

/* File times count units of 100 nanoseconds from 1601. */
static uint64_t unix_nanoseconds(uint64_t ticks) {
    const uint64_t epoch = 116444736000000000u;
    return ticks < epoch ? 0 : (ticks - epoch) * 100u;
}
#endif

/* The state of one file, through symbolic links, and the moment of its last
 * change in nanoseconds since the epoch. Fails when it is not a file. */
bool foundation_native_state_file(const fdn_string *path, fdn_string *identity, uint64_t *changed) {
    char stamp[192];
    int size = 0;
    char *file = copy_text(path);
    *changed = 0;
    if (!file) return false;
#ifdef _WIN32
    wchar_t *wide = wide_path(file);
    free(file);
    if (!wide) return false;
    HANDLE handle = CreateFileW(wide, FILE_READ_ATTRIBUTES,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(wide);
    if (handle == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION information;
    FILE_BASIC_INFO times;
    const bool found = GetFileInformationByHandle(handle, &information) &&
        GetFileInformationByHandleEx(handle, FileBasicInfo, &times, sizeof(times));
    CloseHandle(handle);
    if (!found || (information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;
    /* Some file systems keep no change time. */
    const uint64_t ticks = (uint64_t)(times.ChangeTime.QuadPart > times.LastWriteTime.QuadPart
        ? times.ChangeTime.QuadPart : times.LastWriteTime.QuadPart);
    *changed = unix_nanoseconds(ticks);
    size = snprintf(stamp, sizeof(stamp), "%lx:%lx:%lx:%lx:%lx:%llx:%llx",
                    information.dwVolumeSerialNumber, information.nFileIndexHigh,
                    information.nFileIndexLow, information.nFileSizeHigh, information.nFileSizeLow,
                    (unsigned long long)times.LastWriteTime.QuadPart,
                    (unsigned long long)times.ChangeTime.QuadPart);
#else
    struct stat status;
    const int found = stat(file, &status);
    free(file);
    if (found != 0 || !S_ISREG(status.st_mode)) return false;
#ifdef __APPLE__
    const struct timespec modified = status.st_mtimespec;
    const struct timespec change = status.st_ctimespec;
#else
    const struct timespec modified = status.st_mtim;
    const struct timespec change = status.st_ctim;
#endif
    if (change.tv_sec < 0) return false;
    *changed = (uint64_t)change.tv_sec * 1000000000u + (uint64_t)change.tv_nsec;
    size = snprintf(stamp, sizeof(stamp), "%jx:%jx:%jx:%jx:%lx:%jx:%lx", (uintmax_t)status.st_dev,
                    (uintmax_t)status.st_ino, (uintmax_t)status.st_size, (uintmax_t)modified.tv_sec,
                    (unsigned long)modified.tv_nsec, (uintmax_t)change.tv_sec,
                    (unsigned long)change.tv_nsec);
#endif
    if (*changed == 0 || size <= 0 || (size_t)size >= sizeof(stamp)) return false;
    set_string(identity, stamp, (size_t)size);
    return true;
}

/* Nanoseconds of the clock that stamps files, or zero without one. */
uint64_t foundation_native_state_clock(void) {
#ifdef _WIN32
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return unix_nanoseconds((uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime);
#else
    struct timespec now;
#ifdef CLOCK_REALTIME_COARSE
    if (clock_gettime(CLOCK_REALTIME_COARSE, &now) != 0 || now.tv_sec < 0) return 0;
#else
    if (clock_gettime(CLOCK_REALTIME, &now) != 0 || now.tv_sec < 0) return 0;
#endif
    return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
#endif
}

static bool names_clock(const char *source, size_t length) {
    static const char *const names[] = {"__DATE__", "__TIME__", "__TIMESTAMP__"};
    const char *at = source;
    const char *const end = source + length;
    while (at < end && (at = memchr(at, '_', (size_t)(end - at))) != NULL) {
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
            const size_t size = strlen(names[i]);
            if ((size_t)(end - at) >= size && memcmp(at, names[i], size) == 0) return true;
        }
        ++at;
    }
    return false;
}

/* Whether a C file names the date or the time of its compilation, which would
 * make a kept object differ from a new one. True when it cannot be read. */
bool foundation_native_state_dated(const fdn_string *path) {
    char *file = copy_text(path);
    if (!file) return true;
#ifdef _WIN32
    wchar_t *wide = wide_path(file);
    FILE *stream = NULL;
    if (wide && _wfopen_s(&stream, wide, L"rb") != 0) stream = NULL;
    free(wide);
#else
    FILE *stream = fopen(file, "rb");
#endif
    free(file);
    if (!stream) return true;
    /* The end of each part comes again before the next one, for a name between two. */
    char part[16384];
    size_t kept = 0;
    bool dated = false;
    while (!dated) {
        const size_t size = fread(part + kept, 1, sizeof(part) - kept, stream);
        if (size == 0) break;
        const size_t length = kept + size;
        dated = names_clock(part, length);
        kept = length < 12 ? length : 12;
        memmove(part, part + length - kept, kept);
    }
    dated = dated || ferror(stream) != 0;
    fclose(stream);
    return dated;
}
