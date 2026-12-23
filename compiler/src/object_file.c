#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static char *file_path(const fdn_string *path) {
    if (!path->length || path->length == SIZE_MAX || memchr(path->data, 0, path->length)) return NULL;
    char *file = malloc(path->length + 1);
    if (!file) return NULL;
    memcpy(file, path->data, path->length);
    file[path->length] = 0;
    return file;
}
#endif

/* Maps a regular file for reading. Returns its address, or zero. */
uint64_t foundation_object_map(const fdn_string *path, uint64_t *size) {
    *size = 0;
#ifdef __linux__
    char *file = file_path(path);
    if (!file) return 0;
    const int descriptor = open(file, O_RDONLY | O_CLOEXEC);
    free(file);
    if (descriptor < 0) return 0;
    struct stat status;
    void *data = MAP_FAILED;
    if (fstat(descriptor, &status) == 0 && S_ISREG(status.st_mode) && status.st_size > 0) {
        data = mmap(NULL, (size_t)status.st_size, PROT_READ, MAP_PRIVATE, descriptor, 0);
    }
    close(descriptor);
    if (data == MAP_FAILED) return 0;
    *size = (uint64_t)status.st_size;
    return (uintptr_t)data;
#else
    (void)path;
    return 0;
#endif
}

void foundation_object_unmap(uint64_t address, uint64_t size) {
#ifdef __linux__
    munmap((void *)(uintptr_t)address, (size_t)size);
#else
    (void)address;
    (void)size;
#endif
}

/* Replaces a file with an executable one, as a linker does. */
bool foundation_object_write(const fdn_string *path, uint64_t address, uint64_t size) {
#ifdef __linux__
    char *file = file_path(path);
    if (!file) return false;
    int descriptor = -1;
    struct stat status;
    const int found = lstat(file, &status);
    if (found != 0 ? errno == ENOENT : S_ISREG(status.st_mode) && unlink(file) == 0) {
        descriptor = open(file, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0777);
    }
    if (descriptor < 0) {
        free(file);
        return false;
    }
    const char *data = (const char *)(uintptr_t)address;
    uint64_t done = 0;
    while (done < size) {
        const ssize_t count = write(descriptor, data + done, (size_t)(size - done));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        done += (uint64_t)count;
    }
    const bool closed = close(descriptor) == 0;
    const bool written = done == size && closed;
    if (!written) unlink(file);
    free(file);
    return written;
#else
    (void)path;
    (void)address;
    (void)size;
    return false;
#endif
}
