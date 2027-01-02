#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifdef __linux__
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/magic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>

#define MEMORY_PLACE "/dev/shm"
#define MEMORY_PREFIX "foundationc-test-"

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

#ifdef __linux__
/* Whether a directory lies in memory, and how much fits there in files that can run. */
static bool memory_directory(const char *directory, uint64_t *space) {
    struct statfs kind;
    struct statvfs status;
    if (statfs(directory, &kind) != 0 || kind.f_type != TMPFS_MAGIC) return false;
    *space = 0;
    if (statvfs(directory, &status) == 0 && (status.f_flag & (ST_NOEXEC | ST_RDONLY)) == 0) {
        *space = (uint64_t)status.f_bavail * status.f_frsize;
    }
    return true;
}

/* Removes the directories whose build was stopped before it could, which hold no lock. A new one
 * has a minute to take its lock. */
static void memory_sweep(void) {
    DIR *const entries = opendir(MEMORY_PLACE);
    if (!entries) return;
    const struct dirent *entry;
    while ((entry = readdir(entries)) != NULL) {
        if (strncmp(entry->d_name, MEMORY_PREFIX, sizeof MEMORY_PREFIX - 1) != 0) continue;
        const int directory = openat(dirfd(entries), entry->d_name,
                                     O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (directory < 0) continue;
        struct stat status;
        if (fstat(directory, &status) == 0 && status.st_uid == geteuid() &&
            time(NULL) - status.st_mtime > 60 && flock(directory, LOCK_EX | LOCK_NB) == 0) {
            unlinkat(directory, "tests", 0);
            unlinkat(dirfd(entries), entry->d_name, AT_REMOVEDIR);
        }
        close(directory);
    }
    closedir(entries);
}
#endif

/* Whether a program of this size that is removed again soon should go to memory, because the usual
 * place is a disk and memory has room. */
bool foundation_object_in_memory(const fdn_string *usual, uint64_t size) {
#ifdef __linux__
    char *file = file_path(usual);
    if (!file) return false;
    uint64_t space = 0;
    const bool already = memory_directory(file, &space);
    free(file);
    if (already) return false;
    memory_sweep();
    return memory_directory(MEMORY_PLACE, &space) && space / 2 > size;
#else
    (void)usual;
    (void)size;
    return false;
#endif
}

/* Whether a program is there and the system lets this user run it. */
bool foundation_object_runs(const fdn_string *path) {
#ifdef __linux__
    char *file = file_path(path);
    if (!file) return false;
    const bool runs = access(file, X_OK) == 0;
    free(file);
    return runs;
#else
    (void)path;
    return false;
#endif
}

/* Locks a directory in memory until the build ends, so that no other build removes it. */
bool foundation_object_hold(const fdn_string *path) {
#ifdef __linux__
    char *file = file_path(path);
    if (!file) return false;
    const int directory = open(file, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    free(file);
    if (directory < 0) return false;
    if (flock(directory, LOCK_EX | LOCK_NB) == 0) return true;
    close(directory);
    return false;
#else
    (void)path;
    return false;
#endif
}
