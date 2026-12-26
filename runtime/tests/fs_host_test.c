#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "foundation/runtime.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

static fdn_string text(const char *value) {
    return fdn_string_static(value, strlen(value));
}

static int string_is(const fdn_string *value, const char *expected) {
    const size_t length = strlen(expected);
    return value->length == length &&
           (length == 0 || memcmp(value->data, expected, length) == 0);
}

static int join_path(char *result, size_t capacity, const fdn_string *root,
                     const char *suffix) {
    const int length = snprintf(result, capacity, "%.*s/%s", (int)root->length,
                                root->data, suffix);
    return length >= 0 && (size_t)length < capacity;
}

typedef struct {
    fdn_string target;
    char staging[4096];
    int failed;
} replace_worker;

#if defined(_WIN32)
static DWORD WINAPI replace_worker_main(LPVOID argument) {
#else
static void *replace_worker_main(void *argument) {
#endif
    replace_worker *worker = argument;
    fdn_string staging = text(worker->staging);
    fdn_string payload = fdn_string_static("writer\n", 7);
    for (int round = 0; round < 32 && !worker->failed; ++round) {
        fdn_string contents = fdn_string_static("", 0);
        uint32_t kind = 0;
        if (foundation_runtime_fs_write_text_atomic(&staging, &payload, 7) != 0 ||
            foundation_runtime_fs_replace(&staging, &worker->target) != 0 ||
            foundation_runtime_fs_kind(&worker->target, &kind) != 0 || kind != 1 ||
            foundation_runtime_fs_read_text_sync_limited(&worker->target, 16, &contents) != 0 ||
            contents.length == 0) {
            worker->failed = 1;
        }
        fdn_string_drop(&contents);
    }
#if defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static int concurrent_replacements_succeed(const fdn_string *root, fdn_string target) {
    replace_worker workers[8];
#if defined(_WIN32)
    HANDLE threads[8];
#else
    pthread_t threads[8];
#endif
    int started = 0;
    int failed = 0;
    for (int index = 0; index < 8; ++index) {
        char name[64];
        (void)snprintf(name, sizeof(name), "nested/inner/writer-%d.txt", index);
        workers[index].target = target;
        workers[index].failed = 0;
        if (!join_path(workers[index].staging, sizeof(workers[index].staging), root, name)) {
            return 0;
        }
    }
    for (; started < 8; ++started) {
#if defined(_WIN32)
        threads[started] =
            CreateThread(NULL, 0, replace_worker_main, &workers[started], 0, NULL);
        if (threads[started] == NULL) {
            failed = 1;
            break;
        }
#else
        if (pthread_create(&threads[started], NULL, replace_worker_main,
                           &workers[started]) != 0) {
            failed = 1;
            break;
        }
#endif
    }
    for (int index = 0; index < started; ++index) {
#if defined(_WIN32)
        failed |= WaitForSingleObject(threads[index], INFINITE) != WAIT_OBJECT_0;
        (void)CloseHandle(threads[index]);
#else
        failed |= pthread_join(threads[index], NULL) != 0;
#endif
        failed |= workers[index].failed;
    }
    return !failed;
}

static int run_test(int argc, char **argv) {
    fdn_string parent;
    fdn_string prefix = fdn_string_static("fdn-h\xc3\xb6st", 9);
    fdn_string root = fdn_string_static("", 0);
    fdn_string canonical = fdn_string_static("", 0);
    fdn_string temporary_file = fdn_string_static("", 0);
    fdn_string contents = fdn_string_static("", 0);
    fdn_string payload = fdn_string_static("h\xc3\xa9llo\n", 7);
    fdn_string replacement = fdn_string_static("replacement\n", 12);
    fdn_string invalid = fdn_string_static("\xff", 1);
    char nested[4096];
    char inner[4096];
    char source[4096];
    char copied[4096];
    char moved[4096];
    char replacement_path[4096];
#if !defined(_WIN32)
    char link_path[4096];
    char private_path[4096];
#endif
    fdn_string nested_value;
    fdn_string inner_value;
    fdn_string source_value;
    fdn_string copied_value;
    fdn_string moved_value;
    fdn_string replacement_value;
#if !defined(_WIN32)
    fdn_string private_value;
    mode_t previous_mask;
    struct stat public_info;
    struct stat private_info;
#endif
    bool exists = false;
    bool executable = false;
    uint32_t kind = 0;

    if (argc != 2) {
        return 1;
    }
    parent = text(argv[1]);
    if (foundation_runtime_fs_create_temp_directory(&parent, &prefix, &root) != 0 ||
        root.length == 0 ||
        !join_path(nested, sizeof(nested), &root, "nested") ||
        !join_path(inner, sizeof(inner), &root, "nested/inner") ||
        !join_path(source, sizeof(source), &root, "nested/inner/h\xc3\xa9llo.txt") ||
        !join_path(copied, sizeof(copied), &root, "nested/inner/copied.txt") ||
        !join_path(moved, sizeof(moved), &root, "nested/inner/moved.txt") ||
        !join_path(replacement_path, sizeof(replacement_path), &root,
                   "nested/inner/replacement.txt")
#if !defined(_WIN32)
        || !join_path(private_path, sizeof(private_path), &root,
                      "nested/inner/private.txt")
#endif
    ) {
        fdn_string_drop(&root);
        return 2;
    }
    nested_value = text(nested);
    inner_value = text(inner);
    source_value = text(source);
    copied_value = text(copied);
    moved_value = text(moved);
    replacement_value = text(replacement_path);
#if !defined(_WIN32)
    private_value = text(private_path);
    previous_mask = umask(0022);
#endif
    if (foundation_runtime_fs_create_directory_tree(&inner_value) != 0 ||
        foundation_runtime_fs_kind(&nested_value, &kind) != 0 || kind != 2 ||
        foundation_runtime_fs_write_text_atomic(&source_value, &payload, 6) != 5 ||
        foundation_runtime_fs_write_text_atomic(&source_value, &invalid, 1) != 6 ||
        foundation_runtime_fs_write_text_atomic(&source_value, &payload, 7) != 0 ||
#if !defined(_WIN32)
        foundation_runtime_fs_write_private_text_atomic(&private_value, &payload, 7) != 0 ||
        stat(source, &public_info) != 0 || (public_info.st_mode & 0777) != 0644 ||
        stat(private_path, &private_info) != 0 ||
        (private_info.st_mode & 0777) != 0600 ||
        chmod(source, 0754) != 0 ||
        foundation_runtime_fs_write_text_atomic(&source_value, &payload, 7) != 0 ||
        stat(source, &public_info) != 0 || (public_info.st_mode & 0777) != 0754 ||
#endif
        foundation_runtime_fs_exists(&source_value, &exists) != 0 || !exists ||
        foundation_runtime_fs_kind(&source_value, &kind) != 0 || kind != 1 ||
        foundation_runtime_fs_read_text_sync_limited(&source_value, 7, &contents) != 0 ||
        !string_is(&contents, "h\xc3\xa9llo\n")) {
        fdn_string_drop(&contents);
        fdn_string_drop(&root);
#if !defined(_WIN32)
        (void)umask(previous_mask);
#endif
        return 3;
    }
#if !defined(_WIN32)
    (void)umask(previous_mask);
#endif
    fdn_string_drop(&contents);
    {
        char beneath[4096];
        char deep[4096];
        fdn_string beneath_value;
        fdn_string deep_value;
        if (!join_path(beneath, sizeof(beneath), &source_value, "beneath") ||
            !join_path(deep, sizeof(deep), &inner_value, "deep//er/")) {
            fdn_string_drop(&root);
            return 11;
        }
        beneath_value = text(beneath);
        deep_value = text(deep);
        if (foundation_runtime_fs_create_directory_tree(&inner_value) != 0 ||
            foundation_runtime_fs_create_directory_tree(&source_value) != 8 ||
            foundation_runtime_fs_create_directory_tree(&beneath_value) != 8 ||
            foundation_runtime_fs_create_directory_tree(&deep_value) != 0 ||
            foundation_runtime_fs_create_directory_tree(&deep_value) != 0 ||
            foundation_runtime_fs_remove_empty_directory(&deep_value) != 0 ||
            !join_path(deep, sizeof(deep), &inner_value, "deep")) {
            fdn_string_drop(&root);
            return 11;
        }
        deep_value = text(deep);
        if (foundation_runtime_fs_remove_empty_directory(&deep_value) != 0) {
            fdn_string_drop(&root);
            return 11;
        }
    }
    if (foundation_runtime_fs_canonicalize(&source_value, &canonical) != 0 ||
        canonical.length == 0 ||
        foundation_runtime_fs_copy_file(&source_value, &copied_value) != 0 ||
        foundation_runtime_fs_copy_file(&source_value, &copied_value) != 7 ||
        foundation_runtime_fs_rename(&copied_value, &moved_value) != 0 ||
        foundation_runtime_fs_exists(&copied_value, &exists) != 0 || exists ||
        foundation_runtime_fs_write_text_atomic(&replacement_value, &replacement, 12) != 0 ||
        foundation_runtime_fs_rename(&replacement_value, &moved_value) != 7 ||
        foundation_runtime_fs_read_text_sync_limited(&replacement_value, 12, &contents) != 0 ||
        !string_is(&contents, "replacement\n") ||
        foundation_runtime_fs_replace(&replacement_value, &moved_value) != 0 ||
        foundation_runtime_fs_read_text_sync_limited(&moved_value, 12, &contents) != 0 ||
        !string_is(&contents, "replacement\n")) {
        fdn_string_drop(&contents);
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 4;
    }
    fdn_string_drop(&contents);
    if (!concurrent_replacements_succeed(&root, moved_value)) {
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 10;
    }
#if defined(_WIN32)
    if (foundation_runtime_fs_is_executable(&moved_value, &executable) != 0 ||
        executable || foundation_runtime_fs_set_executable(&moved_value, true) != 10) {
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 5;
    }
#else
    if (foundation_runtime_fs_set_executable(&moved_value, true) != 0 ||
        foundation_runtime_fs_is_executable(&moved_value, &executable) != 0 ||
        !executable || foundation_runtime_fs_set_executable(&moved_value, false) != 0 ||
        foundation_runtime_fs_is_executable(&moved_value, &executable) != 0 || executable) {
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 5;
    }
    if (!join_path(link_path, sizeof(link_path), &root, "nested/inner/link") ||
        symlink(moved, link_path) != 0) {
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 6;
    }
    {
        fdn_string link_value = text(link_path);
        if (foundation_runtime_fs_kind(&link_value, &kind) != 0 || kind != 3 ||
            foundation_runtime_fs_canonicalize(&link_value, &contents) != 3 ||
            foundation_runtime_fs_read_link(&link_value, 2, &contents) != 5 ||
            foundation_runtime_fs_read_link(&link_value, 1048576, &contents) != 0 ||
            !fdn_string_equal(contents, moved_value) ||
            foundation_runtime_fs_remove_file(&link_value) != 0) {
            fdn_string_drop(&contents);
            fdn_string_drop(&canonical);
            fdn_string_drop(&root);
            return 7;
        }
        fdn_string_drop(&contents);
    }
#endif
    if (foundation_runtime_fs_create_temp_file(&root, &prefix, &temporary_file) != 0 ||
        temporary_file.length == 0 ||
        foundation_runtime_fs_exists(&temporary_file, &exists) != 0 || !exists ||
        foundation_runtime_fs_remove_file(&temporary_file) != 0 ||
        foundation_runtime_fs_remove_file(&source_value) != 0 ||
#if !defined(_WIN32)
        foundation_runtime_fs_remove_file(&private_value) != 0 ||
#endif
        foundation_runtime_fs_remove_file(&moved_value) != 0 ||
        foundation_runtime_fs_remove_empty_directory(&inner_value) != 0 ||
        foundation_runtime_fs_remove_empty_directory(&nested_value) != 0 ||
        foundation_runtime_fs_remove_empty_directory(&root) != 0) {
        fdn_string_drop(&temporary_file);
        fdn_string_drop(&canonical);
        fdn_string_drop(&root);
        return 8;
    }
    fdn_string_drop(&temporary_file);
    fdn_string_drop(&canonical);
    fdn_string_drop(&root);
    if (fdn_live_allocations() != 0) {
        return 9;
    }
    return 0;
}

int main(int argc, char **argv) {
    const int status = run_test(argc, argv);
    if (status != 0) {
        (void)fprintf(stderr, "runtime.fs-host failed at check %d\n", status);
    }
    return status;
}
