#define _GNU_SOURCE
#include "foundation/runtime_core.h"

#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <linux/magic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>

static bool private_directory(int descriptor) {
    struct stat status;
    struct statfs filesystem;
    return fstat(descriptor, &status) == 0 && S_ISDIR(status.st_mode) &&
           status.st_uid == geteuid() && (status.st_mode & 0777) == 0700 &&
           fstatfs(descriptor, &filesystem) == 0 && filesystem.f_type == TMPFS_MAGIC;
}

static void set_string(fdn_string *output, const char *path, size_t length) {
    fdn_string_drop(output);
    *output = fdn_string_concat(fdn_string_static(path, length), fdn_string_static("", 0));
}

struct shell_cache_lock {
    int directory;
    int lock;
    char key[65];
    char pending[73];
};

static bool file_identity(const struct stat *status, fdn_string *identity) {
    if (!S_ISREG(status->st_mode)) return false;
    char stamp[192];
    const int size = snprintf(
        stamp, sizeof(stamp), "%ju:%ju:%jd:%jd:%jd:%jd:%jd",
        (uintmax_t)status->st_dev, (uintmax_t)status->st_ino,
        (intmax_t)status->st_size, (intmax_t)status->st_mtim.tv_sec,
        (intmax_t)status->st_mtim.tv_nsec,
        (intmax_t)status->st_ctim.tv_sec,
        (intmax_t)status->st_ctim.tv_nsec);
    if (size <= 0 || (size_t)size >= sizeof(stamp)) {
        return false;
    }
    set_string(identity, stamp, (size_t)size);
    return true;
}
#endif

bool foundation_shell_cache_compiler_identity(fdn_string *identity) {
#ifdef __linux__
    struct stat status;
    return stat("/proc/self/exe", &status) == 0 && file_identity(&status, identity);
#else
    (void)identity;
    return false;
#endif
}

bool foundation_shell_cache_file_identity(
    const fdn_string *path, fdn_string *identity) {
#ifdef __linux__
    if (!path->length || path->length == SIZE_MAX || memchr(path->data, 0, path->length)) return false;
    char *file = malloc(path->length + 1);
    if (!file) return false;
    memcpy(file, path->data, path->length);
    file[path->length] = 0;
    struct stat status;
    const bool found = lstat(file, &status) == 0 && file_identity(&status, identity);
    free(file);
    return found;
#else
    (void)path;
    (void)identity;
    return false;
#endif
}

/* Follows symbolic links, and names the absence of the path too. The change
   time is in nanoseconds since the epoch, and zero when nothing is there. */
bool foundation_shell_cache_path_identity(
    const fdn_string *path, fdn_string *identity, uint64_t *changed) {
#ifdef __linux__
    if (!path->length || path->length == SIZE_MAX || memchr(path->data, 0, path->length)) return false;
    char *file = malloc(path->length + 1);
    if (!file) return false;
    memcpy(file, path->data, path->length);
    file[path->length] = 0;
    struct stat status;
    const int found = stat(file, &status);
    const int error = errno;
    free(file);
    *changed = 0;
    if (found != 0) {
        if (error != ENOENT && error != ENOTDIR) return false;
        set_string(identity, "absent", 6);
        return true;
    }
    if (status.st_ctim.tv_sec < 0) return false;
    *changed = (uint64_t)status.st_ctim.tv_sec * 1000000000u + (uint64_t)status.st_ctim.tv_nsec;
    char stamp[224];
    const int size = snprintf(
        stamp, sizeof(stamp), "%jo:%ju:%ju:%jd:%jd:%ld:%jd:%ld",
        (uintmax_t)status.st_mode, (uintmax_t)status.st_dev, (uintmax_t)status.st_ino,
        (intmax_t)status.st_size,
        (intmax_t)status.st_mtim.tv_sec, status.st_mtim.tv_nsec,
        (intmax_t)status.st_ctim.tv_sec, status.st_ctim.tv_nsec);
    if (size <= 0 || (size_t)size >= sizeof(stamp)) return false;
    set_string(identity, stamp, (size_t)size);
    return true;
#else
    (void)path;
    (void)identity;
    (void)changed;
    return false;
#endif
}

bool foundation_shell_cache_program_file(const fdn_string *path) {
#ifdef __linux__
    if (!path->length || path->length == SIZE_MAX || memchr(path->data, 0, path->length)) return false;
    char *file = malloc(path->length + 1);
    if (!file) return false;
    memcpy(file, path->data, path->length);
    file[path->length] = 0;
    struct stat status;
    const bool found = stat(file, &status) == 0 && S_ISREG(status.st_mode) && access(file, X_OK) == 0;
    free(file);
    return found;
#else
    (void)path;
    return false;
#endif
}

uint64_t foundation_shell_cache_clock(void) {
#ifdef __linux__
    struct timespec now;
    if (clock_gettime(CLOCK_REALTIME_COARSE, &now) != 0 || now.tv_sec < 0) return 0;
    return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
#else
    return 0;
#endif
}

uint64_t foundation_shell_cache_open(
    const fdn_string *key, fdn_string *temporary, fdn_string *executable, bool *ready) {
#ifdef __linux__
    if (key->length != 64) return 0;
    for (size_t i = 0; i < key->length; ++i) {
        char c = key->data[i];
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return 0;
    }
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (runtime == NULL || runtime[0] != '/') {
        return 0;
    }
    const int root = open(runtime, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (root < 0) {
        return 0;
    }
    if (!private_directory(root) ||
        (mkdirat(root, "foundation-fnsh", 0700) != 0 && errno != EEXIST)) {
        close(root);
        return 0;
    }
    const int directory = openat(root, "foundation-fnsh",
                                 O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    close(root);
    if (directory < 0) {
        return 0;
    }
    if (!private_directory(directory)) {
        close(directory);
        return 0;
    }

    char name[70];
    snprintf(name, sizeof(name), "%.64s.lock", key->data);
    const int lock = openat(directory, name,
                            O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    struct stat status;
    if (lock < 0 || fstat(lock, &status) != 0 || !S_ISREG(status.st_mode) ||
        status.st_uid != geteuid()) {
        if (lock >= 0) close(lock);
        close(directory);
        return 0;
    }

    int locked;
    do {
        locked = flock(lock, LOCK_EX);
    } while (locked != 0 && errno == EINTR);
    if (locked != 0) {
        close(lock);
        close(directory);
        return 0;
    }

    struct shell_cache_lock *cache = malloc(sizeof(*cache));
    const size_t capacity = strlen(runtime) + sizeof("/foundation-fnsh/") + 72;
    char *path = malloc(capacity);
    if (!cache || !path) {
        free(cache);
        free(path);
        close(lock);
        close(directory);
        return 0;
    }
    cache->lock = lock;
    cache->directory = directory;
    memcpy(cache->key, key->data, 64);
    cache->key[64] = 0;
    snprintf(cache->pending, sizeof(cache->pending), "%s.pending", cache->key);
    *ready = fstatat(directory, cache->key, &status, AT_SYMLINK_NOFOLLOW) == 0 &&
             S_ISREG(status.st_mode) && status.st_uid == geteuid() &&
             (status.st_mode & 0777) == 0700;
    if (!*ready) {
        (void)unlinkat(directory, cache->pending, 0);
    }
    snprintf(path, capacity, "%s/foundation-fnsh/%s", runtime, cache->pending);
    set_string(temporary, path, strlen(path));
    set_string(executable, path, strlen(path) - 8);
    free(path);
    return (uintptr_t)cache;
#else
    (void)key;
    (void)temporary;
    (void)executable;
    (void)ready;
    return 0;
#endif
}

bool foundation_shell_cache_publish(uint64_t handle) {
#ifdef __linux__
    const struct shell_cache_lock *cache = (const struct shell_cache_lock *)(uintptr_t)handle;
    if (!cache) return false;
    const int file = openat(cache->directory, cache->pending, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (file < 0) {
        return false;
    }
    struct stat status;
    const bool ready = fstat(file, &status) == 0 && S_ISREG(status.st_mode) &&
                       status.st_uid == geteuid() && fchmod(file, 0700) == 0;
    close(file);
    return ready && renameat(cache->directory, cache->pending, cache->directory,
                             cache->key) == 0;
#else
    (void)handle;
    return false;
#endif
}

void foundation_shell_cache_close(uint64_t handle) {
#ifdef __linux__
    struct shell_cache_lock *cache = (struct shell_cache_lock *)(uintptr_t)handle;
    if (cache) {
        (void)unlinkat(cache->directory, cache->pending, 0);
        close(cache->lock);
        close(cache->directory);
        free(cache);
    }
#else
    (void)handle;
#endif
}
