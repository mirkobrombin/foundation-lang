#include "foundation/runtime_core.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

#ifdef __linux__
#include <fcntl.h>
#include <linux/magic.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>
#endif

namespace {

#ifdef __linux__
bool privateDirectory(int descriptor) {
    struct stat status {};
    struct statfs filesystem {};
    return fstat(descriptor, &status) == 0 && S_ISDIR(status.st_mode) &&
           status.st_uid == geteuid() && (status.st_mode & 0777) == 0700 &&
           fstatfs(descriptor, &filesystem) == 0 && filesystem.f_type == TMPFS_MAGIC;
}

void setString(fdn_string &output, std::string_view path) {
    fdn_string_drop(&output);
    output = fdn_string_concat(fdn_string_static(path.data(), path.size()),
                               fdn_string_static("", 0));
}

struct ShellCacheLock {
    int directory;
    int lock;
    std::string key;

    ~ShellCacheLock() {
        close(lock);
        close(directory);
    }
};

bool fileIdentity(const struct stat &status, fdn_string &identity) {
    if (!S_ISREG(status.st_mode)) return false;
    char stamp[192];
    const int size = std::snprintf(
        stamp, sizeof(stamp), "%ju:%ju:%jd:%jd:%jd:%jd:%jd",
        static_cast<std::uintmax_t>(status.st_dev), static_cast<std::uintmax_t>(status.st_ino),
        static_cast<std::intmax_t>(status.st_size), static_cast<std::intmax_t>(status.st_mtim.tv_sec),
        static_cast<std::intmax_t>(status.st_mtim.tv_nsec),
        static_cast<std::intmax_t>(status.st_ctim.tv_sec),
        static_cast<std::intmax_t>(status.st_ctim.tv_nsec));
    if (size <= 0 || static_cast<std::size_t>(size) >= sizeof(stamp)) {
        return false;
    }
    setString(identity, std::string_view(stamp, static_cast<std::size_t>(size)));
    return true;
}
#endif

}

extern "C" bool foundation_shell_cache_compiler_identity(fdn_string *identity) {
#ifdef __linux__
    struct stat status {};
    return stat("/proc/self/exe", &status) == 0 && fileIdentity(status, *identity);
#else
    (void)identity;
    return false;
#endif
}

extern "C" bool foundation_shell_cache_file_identity(
    const fdn_string *path, fdn_string *identity) {
#ifdef __linux__
    const std::string file(path->data, path->length);
    struct stat status {};
    return lstat(file.c_str(), &status) == 0 && fileIdentity(status, *identity);
#else
    (void)path;
    (void)identity;
    return false;
#endif
}

extern "C" std::uint64_t foundation_shell_cache_open(
    const fdn_string *key, fdn_string *temporary, fdn_string *executable, bool *ready) {
#ifdef __linux__
    const std::string_view name(key->data, key->length);
    if (name.size() != 64 || !std::all_of(name.begin(), name.end(), [](char value) {
            return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f');
        })) {
        return 0;
    }
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    if (runtime == nullptr || runtime[0] != '/') {
        return 0;
    }
    const int root = open(runtime, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (root < 0) {
        return 0;
    }
    if (!privateDirectory(root) ||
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
    if (!privateDirectory(directory)) {
        close(directory);
        return 0;
    }

    const std::string file(name);
    const int lock = openat(directory, (file + ".lock").c_str(),
                            O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
    struct stat status {};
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

    const auto pending = file + ".pending";
    *ready = fstatat(directory, file.c_str(), &status, AT_SYMLINK_NOFOLLOW) == 0 &&
             S_ISREG(status.st_mode) && status.st_uid == geteuid() &&
             (status.st_mode & 0777) == 0700;
    if (!*ready) {
        (void)unlinkat(directory, pending.c_str(), 0);
    }
    const auto prefix = std::string(runtime) + "/foundation-fnsh/";
    setString(*temporary, prefix + pending);
    setString(*executable, prefix + file);
    return reinterpret_cast<std::uintptr_t>(new ShellCacheLock{directory, lock, file});
#else
    (void)key;
    (void)temporary;
    (void)executable;
    (void)ready;
    return 0;
#endif
}

extern "C" bool foundation_shell_cache_publish(std::uint64_t handle) {
#ifdef __linux__
    const auto *cache = reinterpret_cast<ShellCacheLock *>(static_cast<std::uintptr_t>(handle));
    const auto pending = cache->key + ".pending";
    const int file = openat(cache->directory, pending.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (file < 0) {
        return false;
    }
    struct stat status {};
    const bool ready = fstat(file, &status) == 0 && S_ISREG(status.st_mode) &&
                       status.st_uid == geteuid() && fchmod(file, 0700) == 0;
    close(file);
    return ready && renameat(cache->directory, pending.c_str(), cache->directory,
                             cache->key.c_str()) == 0;
#else
    (void)handle;
    return false;
#endif
}

extern "C" void foundation_shell_cache_close(std::uint64_t handle) {
#ifdef __linux__
    auto *cache = reinterpret_cast<ShellCacheLock *>(static_cast<std::uintptr_t>(handle));
    if (cache != nullptr) {
        (void)unlinkat(cache->directory, (cache->key + ".pending").c_str(), 0);
        delete cache;
    }
#else
    (void)handle;
#endif
}
