#define _POSIX_C_SOURCE 200809L
#include "foundation/runtime.h"
#include "foundation/runtime_core.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pwd.h>
#include <time.h>
#include <unistd.h>
#endif

static void set_string(fdn_string *out, const char *data, size_t length) {
    fdn_string_drop(out);
    *out = fdn_string_concat(fdn_string_static(data, length), fdn_string_static("", 0));
}

#ifdef _WIN32
static bool set_wide_string(fdn_string *out, const wchar_t *data, DWORD length) {
    char utf8[4 * 257];
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data, (int)length,
                                   utf8, sizeof(utf8), NULL, NULL);
    if (size <= 0) return false;
    set_string(out, utf8, (size_t)size);
    return true;
}

void foundation_shell_identity(fdn_string *user) {
    wchar_t account[257];
    DWORD length = sizeof(account) / sizeof(*account);
    if (!GetUserNameW(account, &length) || length <= 1 ||
        !set_wide_string(user, account, length - 1)) {
        set_string(user, "", 0);
    }
}

bool foundation_shell_hostname(fdn_string *hostname) {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD length = sizeof(name) / sizeof(*name);
    return GetComputerNameW(name, &length) && set_wide_string(hostname, name, length);
}
#else
void foundation_shell_identity(fdn_string *user) {
    static _Thread_local uid_t cached_uid;
    static _Thread_local struct timespec refresh;
    static _Thread_local char name[4096];
    struct timespec now = {0};
    uid_t uid = geteuid();
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0 || !name[0] || uid != cached_uid ||
        now.tv_sec > refresh.tv_sec ||
        (now.tv_sec == refresh.tv_sec && now.tv_nsec >= refresh.tv_nsec)) {
        struct passwd account;
        struct passwd *found = NULL;
        char buffer[4096];
        if (getpwuid_r(uid, &account, buffer, sizeof(buffer), &found) == 0 &&
            found && found->pw_name && found->pw_name[0] &&
            fdn_utf8_valid(found->pw_name, strlen(found->pw_name))) {
            snprintf(name, sizeof(name), "%s", found->pw_name);
        } else {
            snprintf(name, sizeof(name), "%llu", (unsigned long long)uid);
        }
        cached_uid = uid;
        refresh = now;
        ++refresh.tv_sec;
    }
    set_string(user, name, strlen(name));
}

bool foundation_shell_hostname(fdn_string *hostname) {
    char name[256] = {0};
    if (gethostname(name, sizeof(name) - 1) != 0) return false;
    size_t length = strlen(name);
    if (!fdn_utf8_valid(name, length)) return false;
    set_string(hostname, name, length);
    return true;
}
#endif

int foundation_llvm_column_width(const char *data, size_t length);

struct shell_position {
    uint64_t row;
    uint64_t column;
};

static void append(uint64_t output, const char *data, size_t length) {
    fdn_string value = fdn_string_static(data, length);
    foundation_runtime_string_builder_append(output, &value);
}

static struct shell_position wrap(const fdn_string *line, uint64_t columns, uint64_t output) {
    struct shell_position position = {0};
    const char *text = line->data;
    size_t offset = 0;
    while (offset < line->length) {
        unsigned char first = (unsigned char)text[offset];
        size_t end = offset + 1;
        if (first == 27 && end < line->length && text[end] == '[') {
            ++end;
            while (end < line->length &&
                   ((text[end] >= '0' && text[end] <= '9') || text[end] == ';')) {
                ++end;
            }
            if (end < line->length && text[end] == 'm') {
                ++end;
                if (output) append(output, text + offset, end - offset);
                offset = end;
                continue;
            }
            end = offset + 1;
        }
        while (end < line->length && ((unsigned char)text[end] & 0xc0) == 0x80) ++end;
        int measured = first < 128 ? 1 : foundation_llvm_column_width(text + offset, end - offset);
        uint64_t width = measured < 0 ? 1 : (uint64_t)measured;
        if (width && position.column && position.column + width > columns) {
            if (output) append(output, "\r\n", 2);
            ++position.row;
            position.column = 0;
        }
        if (output) append(output, text + offset, end - offset);
        position.column += width > columns ? columns : width;
        offset = end;
    }
    return position;
}

static void move_cursor(uint64_t output, uint64_t count, char direction) {
    if (!count) return;
    char sequence[32];
    int size = snprintf(sequence, sizeof(sequence), "\x1b[%llu%c",
                        (unsigned long long)count, direction);
    if (size > 0) append(output, sequence, (size_t)size);
}

void foundation_shell_draw_editor(const fdn_string *full, const fdn_string *prefix,
                                  uint64_t columns, bool first_render, uint64_t *cursor_row,
                                  uint64_t *last_row, fdn_string *display) {
    uint64_t width = columns ? columns : 80;
    uint64_t output = foundation_runtime_string_builder_open();
    // Deferred wrapping preserves a partial line while leaving a fresh line in place.
    if (first_render) {
        for (uint64_t i = 0; i < width; ++i) append(output, " ", 1);
    }
    append(output, "\r", 1);
    move_cursor(output, *cursor_row, 'A');
    append(output, "\x1b[J", 3);
    struct shell_position end = wrap(full, width, output);
    struct shell_position cursor = full->length == prefix->length &&
        (!full->length || !memcmp(full->data, prefix->data, full->length))
        ? end : wrap(prefix, width, 0);
    if (cursor.column >= width) {
        ++cursor.row;
        cursor.column = 0;
    }
    if (cursor.row > end.row) {
        append(output, "\r\n", 2);
        end = cursor;
    } else if (cursor.row != end.row || cursor.column != end.column) {
        append(output, "\r", 1);
        move_cursor(output, end.row - cursor.row, 'A');
        move_cursor(output, cursor.column, 'C');
    }
    *cursor_row = cursor.row;
    *last_row = end.row;
    fdn_string_drop(display);
    *display = foundation_runtime_string_builder_finish(output);
}

void foundation_shell_invalid_arithmetic(const char *message) {
    foundation_runtime_shell_record_status(1);
    fprintf(stderr, "%s\n", message);
    fflush(stderr);
}

void foundation_shell_show_value(int32_t kind, uint64_t bits,
                                             const fdn_text *text, int32_t failed) {
    FILE *stream = failed != 0 ? stderr : stdout;
    if (failed != 0) {
        fputs("error: ", stream);
    }
    switch (kind) {
    case 0: {
        const fdn_string shown = fdn_text_lend(text);
        fwrite(shown.data, 1, shown.length, stream);
        break;
    }
    case 1: {
        int64_t value;
        memcpy(&value, &bits, sizeof(value));
        fprintf(stream, "%lld", (long long)value);
        break;
    }
    case 2:
        fprintf(stream, "%llu", (unsigned long long)bits);
        break;
    case 3:
        fputs(bits != 0 ? "true" : "false", stream);
        break;
    case 4: {
        double value;
        memcpy(&value, &bits, sizeof(value));
        fprintf(stream, "%.17g", value);
        break;
    }
    }
    fputc('\n', stream);
    fflush(stream);
}
