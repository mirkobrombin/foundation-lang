#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "foundation/runtime.h"

#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#endif

static int check_arguments(void) {
    char *args[] = {"program", "", "two words", NULL};
    size_t count = 42;
    if (fdn_program_arguments(0, NULL, &count) != NULL || count != 0 ||
        fdn_program_arguments(1, args, &count) != NULL || count != 0) {
        return 0;
    }
    fdn_string *values = fdn_program_arguments(3, args, &count);
    const int valid = count == 2 && values != NULL &&
        values[0].data == args[1] && values[0].length == 0 && !values[0].owned &&
        values[1].data == args[2] && values[1].length == 9 && !values[1].owned;
    fdn_dealloc(values);
    return valid;
}

/* Every length around the most bytes that a value holds, with what C sees of it. */
static int check_texts(void) {
    const char *letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const size_t before = fdn_total_allocations() - fdn_total_deallocations();
    for (size_t length = 0; length <= 52U; ++length) {
        const fdn_string source = {letters, length, 0};
        fdn_text text = fdn_text_copy(letters, length);
        fdn_string room;
        const fdn_string *seen = fdn_text_view(&room, &text);
        if (fdn_text_inside(&text) != (length <= FDN_TEXT_INSIDE) ||
            fdn_text_length(&text) != length || !fdn_string_equal(*seen, source)) {
            return 0;
        }
        fdn_text moved = fdn_text_move(&text);
        fdn_text same = foundation_text_copy(&source);
        fdn_text twice = fdn_text_concat(&moved, &same);
        if (!fdn_text_equal(&moved, &same) || fdn_text_length(&text) != 0 ||
            fdn_text_length(&twice) != 2U * length ||
            (length != 0 && fdn_text_equal(&moved, &twice))) {
            return 0;
        }
        fdn_text part = fdn_text_static("old", 3);
        if (foundation_text_slice(&source, length / 3U, length, &part) != 0 ||
            fdn_text_length(&part) != length - length / 3U ||
            foundation_text_slice(&source, 0, length + 1U, &part) != 1 ||
            fdn_text_length(&part) != 0) {
            return 0;
        }
        fdn_abi_text_give(&moved);
        fdn_string *given = (fdn_string *)(void *)&moved;
        if (!fdn_string_equal(*given, source) || given->owned > 1) return 0;
        fdn_abi_text_take(&moved);
        if (!fdn_text_equal(&moved, &same)) return 0;
        fdn_text_drop(&moved);
        fdn_text_drop(&same);
        fdn_text_drop(&twice);
        fdn_text_drop(&part);
    }
    return fdn_total_allocations() - fdn_total_deallocations() == before;
}

/* Adding at the end gives what a new text would give, for a text of any origin. */
static int check_append(void) {
    static char letters[5000];
    for (size_t at = 0; at < sizeof(letters); ++at) letters[at] = (char)('a' + at % 23U);
    static const size_t lengths[] = {0, 1, 11, 12, 22, 23, 24, 25, 39, 40, 41, 100, 4095, 4500};
    const size_t count = sizeof(lengths) / sizeof(lengths[0]);
    const size_t before = fdn_total_allocations() - fdn_total_deallocations();
    for (size_t at = 0; at < count * count * 3U; ++at) {
        const size_t first = lengths[at / 3U / count];
        const size_t second = lengths[at / 3U % count];
        const fdn_text more = fdn_text_static(letters + 7, second);
        fdn_text text = fdn_text_copy(letters, first);
        if (at % 3U == 1U) {
            fdn_text_drop(&text);
            text = fdn_text_static(letters, first);
        } else if (at % 3U == 2U) {
            fdn_text_drop(&text);
            text = fdn_text_take(fdn_string_concat(
                fdn_string_static(letters, first), fdn_string_static("", 0)));
        }
        fdn_text expected = fdn_text_concat(&text, &more);
        fdn_text_append(&text, &more);
        if (!fdn_text_equal(&text, &expected)) return 0;
        /* The whole text once more, and then a part of it. */
        fdn_text twice = fdn_text_concat(&expected, &expected);
        fdn_text_append(&text, &text);
        if (!fdn_text_equal(&text, &twice)) return 0;
        const size_t length = fdn_text_length(&twice);
        if (!fdn_text_inside(&text) && length != 0) {
            const fdn_text part = fdn_text_static(text.data + length / 3U, length - length / 3U);
            fdn_text longer = fdn_text_concat(&text, &part);
            fdn_text_append(&text, &part);
            if (!fdn_text_equal(&text, &longer)) return 0;
            fdn_text_drop(&longer);
        }
        fdn_text_drop(&text);
        fdn_text_drop(&expected);
        fdn_text_drop(&twice);
    }
    fdn_text text = fdn_text_static("", 0);
    for (size_t at = 0; at < sizeof(letters); ++at) {
        const fdn_text more = fdn_text_static(letters + at, 1);
        fdn_text_append(&text, &more);
    }
    const fdn_text whole = fdn_text_static(letters, sizeof(letters));
    const int same = fdn_text_equal(&text, &whole);
    fdn_text_drop(&text);
    return same && fdn_total_allocations() - fdn_total_deallocations() == before;
}

static int number_is(fdn_text text, const char *expected) {
    fdn_string room;
    const fdn_string *seen = fdn_text_view(&room, &text);
    const int same = fdn_string_equal(*seen, fdn_string_static(expected, strlen(expected)));
    fdn_text_drop(&text);
    return same;
}

static int check_numbers(void) {
    return number_is(foundation_text_u64(0), "0") && number_is(foundation_text_u8(255), "255") &&
        number_is(foundation_text_u64(10000000), "10000000") &&
        number_is(foundation_text_u64(99999999), "99999999") &&
        number_is(foundation_text_u64(100000000), "100000000") &&
        number_is(foundation_text_u64(UINT64_MAX), "18446744073709551615") &&
        number_is(foundation_text_i64(INT64_MIN), "-9223372036854775808") &&
        number_is(foundation_text_i32(-10000000), "-10000000") &&
        number_is(foundation_text_i8(-1), "-1") && number_is(foundation_text_bool(true), "true") &&
        number_is(foundation_text_bool(false), "false");
}

/* The rules for one character after the other. */
static bool plain_utf8(const unsigned char *text, size_t length) {
    size_t at = 0;
    while (at < length) {
        const unsigned char lead = text[at];
        const size_t more = lead < 0x80 ? 0U : lead < 0xe0 ? 1U : lead < 0xf0 ? 2U : 3U;
        if ((lead >= 0x80 && lead < 0xc2) || lead > 0xf4 || length - at <= more) return false;
        for (size_t next = 1; next <= more; ++next) {
            if ((text[at + next] & 0xc0) != 0x80) return false;
        }
        const unsigned char second = more == 0 ? 0 : text[at + 1];
        if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second > 0x9f) ||
            (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second > 0x8f)) return false;
        at += more + 1U;
    }
    return true;
}

/* Text of one page that ends where no more reads are allowed, as far as the system can do that. */
static unsigned char *open_page(size_t *size) {
#if defined(_WIN32)
    *size = 4096;
    return malloc(*size);
#else
    *size = (size_t)sysconf(_SC_PAGESIZE);
    void *pages = mmap(NULL, 2U * *size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (pages == MAP_FAILED) return NULL;
    return mprotect((char *)pages + *size, *size, PROT_NONE) == 0 ? pages : NULL;
#endif
}

static void close_page(unsigned char *page, size_t size) {
#if defined(_WIN32)
    (void)size;
    free(page);
#else
    (void)munmap(page, 2U * size);
#endif
}

/* Texts of every length up to some blocks, either one run of characters or runs of several
   lengths with a space behind each. */
static bool check_utf8_lengths(void) {
    static const char *const runs[] = {"a", "\xe6\xbc\xa2", "\xed\x9f\xbf"};
    size_t size;
    unsigned char *page = open_page(&size);
    if (page == NULL) return false;
    bool same = true;
    for (size_t kind = 0; kind < 3U * 30U && same; ++kind) {
        const char *run = runs[kind % 3U];
        const size_t width = strlen(run);
        for (size_t length = 0; length <= 400 && same; ++length) {
            unsigned char *text = page + size - length;
            size_t characters = kind / 3U;
            size_t place = 0;
            for (size_t at = 0; at < length; ++at) {
                if (characters != 0 && place == characters * width) {
                    text[at] = ' ';
                    characters = (characters + 11U) % 30U + 1U;
                    place = 0;
                } else {
                    text[at] = (unsigned char)run[place % width];
                    ++place;
                }
            }
            same = fdn_utf8_valid((const char *)text, length) == plain_utf8(text, length);
            if (length != 0 && same) {
                text[length - 1U] = 0xff;
                same = !fdn_utf8_valid((const char *)text, length);
            }
        }
    }
    close_page(page, size);
    return same;
}

/* Runs of one kind of character with a foreign one at every place, each in a block of its size. */
static bool check_utf8_places(void) {
    static const char *const runs[] = {"", "a", "\xc3\xa9", "\xe6\xbc\xa2", "\xe0\xa0\x80",
                                       "\xed\x9f\xbf", "\xef\xbf\xbf", "\xe6\xbc\xa2z"};
    static const char *const others[] = {"", "\x80", "\xff", "\xc3", "a", "\xe0\x9f\xbf",
                                         "\xed\xa0\x80", "\xe6\xbc", "\xe6\xc0\x80",
                                         "\xe6\x80\xc0", "\xf0\x9f\x99\x82"};
    for (size_t run = 0; run < sizeof(runs) / sizeof(*runs); ++run) {
        /* The first run is of zero bytes, which leave only the highest bit of a wrong one. */
        const size_t width = run == 0 ? 1U : strlen(runs[run]);
        for (size_t length = 0; length <= 300; length += length < 70 ? 1U : 23U) {
            for (size_t other = 0; other < sizeof(others) / sizeof(*others); ++other) {
                const size_t extra = strlen(others[other]);
                for (size_t place = 0; place + extra <= length; ++place) {
                    const size_t shift = place % 16U;
                    unsigned char *block = malloc(shift + length + (length == 0));
                    if (block == NULL) return false;
                    unsigned char *text = block + shift;
                    for (size_t at = 0; at < length; ++at) {
                        text[at] = (unsigned char)runs[run][at % width];
                    }
                    if (extra != 0) memcpy(text + place, others[other], extra);
                    const bool same = fdn_utf8_valid((const char *)text, length) ==
                                      plain_utf8(text, length);
                    free(block);
                    if (!same) return false;
                    if (extra == 0) break;
                }
            }
        }
    }
    return true;
}

/* Every byte at every place of a text, found from every start in front of it. */
static bool check_json_string_places(void) {
    for (size_t length = 1; length <= 90; ++length) {
        char *data = malloc(length);
        if (data == NULL) return false;
        memset(data, 0xc3, length);
        const fdn_string text = fdn_string_static(data, length);
        bool same = true;
        for (size_t place = 0; place < length && same; ++place) {
            for (unsigned byte = 0; byte < 256 && same; ++byte) {
                const bool stops = byte < 32 || byte == '"' || byte == '\\';
                data[place] = (char)(unsigned char)byte;
                uint64_t offset = byte % (place + 1U);
                same = foundation_runtime_string_next_json_string_byte(&text, &offset) ==
                           (stops ? byte : 0U) &&
                       offset == (stops ? place : length);
            }
            data[place] = 'x';
        }
        free(data);
        if (!same) return false;
    }
    return true;
}

/* The numbers of an array as a text with a space behind each of them. */
static bool json_numbers_are(const char *data, size_t length, const char *expected) {
    char *block = malloc(length);
    if (block == NULL) return false;
    memcpy(block, data, length);
    const fdn_string text = fdn_string_static(block, length);
    uint64_t document = foundation_runtime_json_document_open(&text);
    free(block);
    if (document == 0 || expected == NULL) {
        foundation_runtime_json_document_close(document);
        return document == 0 && expected == NULL;
    }
    bool same = true;
    uint64_t index = 1;
    while (same && foundation_runtime_json_document_entry(document, index) != UINT64_MAX) {
        fdn_string number = fdn_string_static("", 0);
        same = foundation_runtime_json_document_text(document, index, &number) &&
               strlen(expected) > number.length &&
               memcmp(number.data, expected, number.length) == 0 &&
               expected[number.length] == ' ';
        if (same) expected += number.length + 1U;
        fdn_string_drop(&number);
        ++index;
    }
    foundation_runtime_json_document_close(document);
    return same && *expected == '\0';
}

static size_t add_text(char *data, size_t length, const char *part) {
    const size_t size = strlen(part);
    memcpy(data + length, part, size + 1U);
    return length + size;
}

/* Lists of one kind of number or of several, with something else that moves over all places. */
static bool check_json_integers(void) {
    static const char *const kinds[] = {"7", "-7", "0", "-0", "42", "-1234567", "123456789012345678",
                                        "1.5", "1e9"};
    static const char *const wrong[] = {"", "-", "01", "-01", "--1", "1-", "1-2", "+1", "/", ":"};
    /* So many short numbers that the list of tokens has to grow between two of them. */
    for (size_t count = 50; count <= 300; ++count) {
        char data[1024];
        char expected[1024];
        size_t length = add_text(data, 0, "[");
        size_t size = 0;
        for (size_t at = 0; at < count; ++at) {
            length = add_text(data, length, at + 1U == count ? "7]" : "7,");
            size = add_text(expected, size, "7 ");
        }
        if (!json_numbers_are(data, length, expected)) return false;
    }
    for (size_t count = 2; count <= 40; ++count) {
        for (size_t mixed = 0; mixed < 12; ++mixed) {
            for (size_t place = 0; place < 2U * count; ++place) {
                const bool fails = place >= count;
                const char *odd = fails ? wrong[(place + mixed) % 10U] : kinds[(place + 7U) % 9U];
                char data[1024];
                char expected[1024];
                size_t length = add_text(data, 0, "[");
                size_t size = 0;
                for (size_t at = 0; at < count; ++at) {
                    const bool here = at == place % count;
                    const char *number = here ? odd : kinds[mixed < 7U ? mixed : at * mixed % 7U];
                    length = add_text(data, length, number);
                    length = add_text(data, length, at + 1U == count ? "]"
                                                    : here && mixed % 2U != 0 ? ", " : ",");
                    size = add_text(expected, size, number);
                    size = add_text(expected, size, " ");
                }
                if (!json_numbers_are(data, length, fails ? NULL : expected) ||
                    !json_numbers_are(data, length - 1U, NULL)) {
                    return false;
                }
            }
        }
    }
    return true;
}

static bool check_same_bytes(void) {
    unsigned char room[31];
    unsigned char *bytes = room + (16U - (uintptr_t)room % 16U) % 16U;
    for (unsigned byte = 0; byte < 256; ++byte) {
        for (unsigned mask = 0; mask < 65536; mask += byte % 16U == 0 ? 1U : 251U) {
            for (unsigned at = 0; at < 16; ++at) {
                bytes[at] = (unsigned char)((mask >> at & 1U) != 0 ? byte : byte ^ (1U << at % 8U));
            }
            /* Only the lowest byte of the word counts. */
            if (foundation_runtime_same_bytes(bytes, byte | UINT64_C(0xa500)) != mask) return false;
        }
    }
    return true;
}

/* The slow way to search: every place, every byte. */
static size_t plain_find(const char *text, size_t length, const char *part, size_t width) {
    for (size_t at = 0; at + width <= length; ++at) {
        size_t same = 0;
        while (same < width && text[at + same] == part[same]) ++same;
        if (same == width) return at;
    }
    return SIZE_MAX;
}

static size_t plain_replace(char *result, const char *text, size_t length, const char *part,
                            size_t width, const char *fresh, size_t added) {
    size_t size = 0;
    size_t at = 0;
    while (at < length) {
        if (plain_find(text + at, length - at < width ? length - at : width, part, width) == 0) {
            memcpy(result + size, fresh, added);
            size += added;
            at += width;
        } else {
            result[size++] = text[at++];
        }
    }
    return size;
}

/* Search, replace and change the case of texts of two letters, of all short lengths. */
static bool check_parts(void) {
    static const char fresh[] = "-new-";
    uint32_t seed = 7;
    for (size_t length = 1; length <= 70; ++length) {
        for (size_t round = 0; round < 24; ++round) {
            const size_t width = 1 + round % 4;
            const size_t added = round % 6;
            char *text = malloc(length);
            char part[4];
            char expected[70 * 5];
            if (text == NULL) return false;
            for (size_t at = 0; at < length; ++at) {
                seed = seed * 1103515245U + 12345U;
                text[at] = (seed >> 16U) % 3U == 0 ? 'b' : 'a';
            }
            for (size_t at = 0; at < width; ++at) {
                seed = seed * 1103515245U + 12345U;
                part[at] = (seed >> 16U) % 3U == 0 ? 'b' : 'a';
            }
            const fdn_string value = fdn_string_static(text, length);
            const fdn_string wanted = fdn_string_static(part, width);
            const fdn_string other = fdn_string_static(fresh, added);
            const size_t place = plain_find(text, length, part, width);
            uint64_t found = 0;
            bool same = foundation_runtime_string_contains(&value, &wanted) == (place != SIZE_MAX);
            same = same && foundation_runtime_string_find(&value, &wanted, &found) ==
                               (place != SIZE_MAX) &&
                   (place == SIZE_MAX || found == place);
            const size_t size =
                plain_replace(expected, text, length, part, width, fresh, added);
            fdn_string replaced = foundation_runtime_string_replace(&value, &wanted, &other);
            same = same && fdn_string_equal(replaced, fdn_string_static(expected, size));
            fdn_string_drop(&replaced);
            free(text);
            if (!same) return false;
        }
    }
    const fdn_string none = fdn_string_static("", 0);
    const fdn_string word = fdn_string_static("word", 4);
    fdn_string kept = foundation_runtime_string_replace(&word, &none, &word);
    fdn_string gone = foundation_runtime_string_replace(&word, &word, &none);
    const bool right = fdn_string_equal(kept, word) && gone.length == 0;
    fdn_string_drop(&kept);
    fdn_string_drop(&gone);
    return right;
}

/* Every byte at every place of the words that change_case works on. */
static bool check_cases(void) {
    for (size_t length = 1; length <= 25; ++length) {
        for (unsigned int byte = 0; byte < 256U; ++byte) {
            for (unsigned int upper = 0; upper < 2U; ++upper) {
                const unsigned char first = upper != 0 ? 'a' : 'A';
                char *text = malloc(length);
                if (text == NULL) return false;
                for (size_t at = 0; at < length; ++at) text[at] = (char)(byte + at * 37U);
                const fdn_string value = fdn_string_static(text, length);
                fdn_string turned = foundation_runtime_string_change_case(&value, upper != 0);
                bool same = turned.length == length;
                for (size_t at = 0; at < length && same; ++at) {
                    const unsigned char old = (unsigned char)text[at];
                    const bool letter = old >= first && old < first + 26U;
                    same = (unsigned char)turned.data[at] == (letter ? (old ^ 0x20U) : old);
                }
                fdn_string_drop(&turned);
                free(text);
                if (!same) return false;
            }
        }
    }
    return true;
}

/* Texts of every short length, plain and with a sign that JSON escapes at each place, against the
   same text put together byte by byte. */
static bool check_json_texts(void) {
    static const char marks[] = {'"', '\\', '\n', '\x01', '\x1f'};
    static const char *const escaped[] = {"\\\"", "\\\\", "\\n", "\\u0001", "\\u001f"};
    for (size_t length = 0; length <= 40; ++length) {
        for (size_t place = 0; place <= length; ++place) {
            for (size_t mark = 0; mark < sizeof(marks); ++mark) {
                char text[40];
                char wanted[64];
                size_t size = 0;
                wanted[size++] = ',';
                wanted[size++] = '"';
                for (size_t at = 0; at < length; ++at) {
                    text[at] = (char)(at % 3 == 0 ? ' ' : at % 3 == 1 ? 0x7f : '#');
                    if (at == place) {
                        text[at] = marks[mark];
                        (void)memcpy(wanted + size, escaped[mark], strlen(escaped[mark]));
                        size += strlen(escaped[mark]);
                    } else {
                        wanted[size++] = text[at];
                    }
                }
                wanted[size++] = '"';
                wanted[size++] = ':';
                /* The block ends with the text, so a read behind it is found. */
                char *own = malloc(length == 0 ? 1 : length);
                if (own == NULL) return false;
                (void)memcpy(own, text, length);
                const fdn_string value = {own, length, 0};
                const uint64_t builder = foundation_runtime_string_builder_open();
                foundation_runtime_json_write_text(builder, ',', &value, ':');
                fdn_string written = foundation_runtime_string_builder_finish(builder);
                const bool same =
                    written.length == size && memcmp(written.data, wanted, size) == 0;
                fdn_string_drop(&written);
                free(own);
                if (!same) return false;
            }
        }
    }
    return true;
}

int main(void) {
    static const char left_data[] = {'A', '\0'};
    static const char expected_data[] = {'A', '\0', 'B'};
    const size_t allocations_before = fdn_total_allocations();
    const size_t deallocations_before = fdn_total_deallocations();
    fdn_string left = fdn_string_static(left_data, sizeof(left_data));
    fdn_string right = fdn_string_static("B", 1);
    fdn_string joined = fdn_string_concat(left, right);
    fdn_string abi_joined;
    fdn_string source = fdn_string_static("h\xc3\xa9llo session", 14);
    fdn_string prefix = fdn_string_static("h", 1);
    fdn_string part = fdn_string_static("session", 7);
    fdn_string copied;
    fdn_string sliced = fdn_string_static("", 0);
    uint64_t index = 99;
    uint64_t byte = 0;
    uint64_t builder;
    fdn_string built;
    fdn_string formatted_i32;
    fdn_string formatted_u64;

    if (!check_texts()) return 60;
    if (!check_append()) return 80;
    if (!check_parts()) return 81;
    if (!check_cases()) return 82;
    if (!check_numbers()) return 61;
    if (!check_json_texts()) return 62;
    if (joined.length != sizeof(expected_data) || joined.owned == 0 ||
        memcmp(joined.data, expected_data, sizeof(expected_data)) != 0) {
        return 1;
    }
    if (!fdn_string_equal(joined, fdn_string_static(expected_data, sizeof(expected_data)))) {
        return 2;
    }
    fdn_abi_string_concat(&abi_joined, &left, &right);
    if (!fdn_abi_string_equal(
            &abi_joined,
            &(fdn_string){expected_data, sizeof(expected_data), 0})) {
        fdn_string_drop(&abi_joined);
        return 16;
    }
    fdn_string_drop(&abi_joined);
    copied = foundation_runtime_string_copy(&source);
    if (!fdn_string_equal(copied, source) || copied.owned == 0 ||
        foundation_runtime_string_byte_length(&copied) != 14 ||
        !foundation_runtime_string_contains(&copied, &part) ||
        !foundation_runtime_string_starts_with(&copied, &prefix) ||
        !foundation_runtime_string_ends_with(&copied, &part) ||
        foundation_runtime_string_compare(&prefix, &part) >= 0 ||
        foundation_runtime_string_compare(&part, &prefix) <= 0 ||
        foundation_runtime_string_compare(&part, &part) != 0) {
        return 6;
    }
    if (!foundation_runtime_string_find(&copied, &part, &index) || index != 7 ||
        foundation_runtime_string_byte_at(&copied, 1, &byte) != 0 || byte != 0xc3 ||
        foundation_runtime_string_byte_at(&copied, 14, &byte) != 1) {
        return 7;
    }
    {
        /* The bytes 200, 237, 18, ... with a zero key, for every way of loading the last word. */
        static const uint64_t expected[] = {
            UINT64_C(0xd1fba762150c532c),
            UINT64_C(0xacc5b14672913377),
            UINT64_C(0xff7ea7a54ba84fd5),
            UINT64_C(0xc2cb16f592a34ac5),
            UINT64_C(0x71a4a3db1e14b96e),
            UINT64_C(0x2c17aa3163677eb0),
            UINT64_C(0x9a394b0813c724fd),
            UINT64_C(0xad6467c423dffd50),
            UINT64_C(0x338500592f5c8f3e),
            UINT64_C(0xb2ebbe9fcffdd5cd),
            UINT64_C(0xaf4e884163414e02),
            UINT64_C(0x2432042041b77e99),
            UINT64_C(0xddeea182645fba28),
            UINT64_C(0x2ca6b4f8a2f16f05),
            UINT64_C(0x47d386660fb2f01c),
            UINT64_C(0x04826bd4919e4793),
            UINT64_C(0x389a5c475bceabb7),
            UINT64_C(0xd34e675f43ff367e),
        };
        char bytes[17];
        for (size_t at = 0; at < sizeof(bytes); at += 1U) {
            bytes[at] = (char)(unsigned char)(at * 37U + 200U);
        }
        for (size_t length = 0; length <= sizeof(bytes); length += 1U) {
            const fdn_string keyed = fdn_string_static(bytes, length);
            if (foundation_runtime_hash_text(&keyed, 0, 0) != expected[length]) return 37;
        }
        for (size_t length = 0; length <= sizeof(bytes); length += 1U) {
            const fdn_string keyed = fdn_string_static(bytes, length);
            uint64_t word = (uint64_t)length << 56U;
            for (size_t at = 0; at < length && at < 7U; at += 1U) {
                word |= (uint64_t)(unsigned char)bytes[at] << (8U * at);
            }
            if (length > 7U) word = UINT64_MAX;
            if (foundation_runtime_text_word(&keyed) != word) return 39;
        }
        uint64_t first[2];
        uint64_t second[2];
        foundation_runtime_hash_seed(&first[0], &first[1]);
        foundation_runtime_hash_seed(&second[0], &second[1]);
        if (first[0] != second[0] || first[1] != second[1]) return 38;
    }
    const fdn_string hash_input = fdn_string_static("hello", 5);
    if (foundation_runtime_string_hash_fnv1a(&hash_input) !=
        UINT64_C(0xa430d84680aabd0b)) {
        return 14;
    }
    const fdn_string json_input = fdn_string_static(" \t\n\rtrue\v", 9);
    const fdn_string json_true = fdn_string_static("true", 4);
    index = 0;
    if (foundation_runtime_string_next_json_byte(&json_input, &index) != 't' || index != 4 ||
        !foundation_runtime_string_matches_at(&json_input, index, &json_true) ||
        foundation_runtime_string_matches_at(&json_input, 6, &json_true) ||
        foundation_runtime_string_matches_at(&json_input, UINT64_MAX, &json_true)) {
        return 17;
    }
    index = 8;
    if (foundation_runtime_string_next_json_byte(&json_input, &index) != '\v' || index != 8) {
        return 18;
    }
    index = json_input.length;
    if (foundation_runtime_string_next_json_byte(&json_input, &index) != 256 ||
        index != json_input.length) {
        return 19;
    }
    const fdn_string empty_hash_input = fdn_string_static("", 0);
    const fdn_string zero_input = fdn_string_static("\0", 1);
    index = 0;
    if (foundation_runtime_string_next_json_byte(&zero_input, &index) != 0 || index != 0 ||
        !foundation_runtime_string_matches_at(&zero_input, 1, &empty_hash_input)) {
        return 20;
    }
    char json_string_data[35];
    memset(json_string_data, 'a', sizeof(json_string_data));
    memcpy(json_string_data + 12, "\xc3\xa9", 2);
    json_string_data[16] = '\\';
    json_string_data[32] = '"';
    json_string_data[33] = '\0';
    const fdn_string json_string = fdn_string_static(json_string_data, sizeof(json_string_data));
    index = 0;
    if (foundation_runtime_string_next_json_string_byte(&json_string, &index) != '\\' ||
        index != 16) {
        return 28;
    }
    index = 17;
    if (foundation_runtime_string_next_json_string_byte(&json_string, &index) != '"' ||
        index != 32) {
        return 28;
    }
    index = 33;
    if (foundation_runtime_string_next_json_string_byte(&json_string, &index) != 0 ||
        index != 33) {
        return 28;
    }
    index = 34;
    if (foundation_runtime_string_next_json_string_byte(&json_string, &index) != 0 ||
        index != json_string.length) {
        return 29;
    }
    fdn_string plain_result = fdn_string_static("", 0);
    index = 17;
    if (foundation_runtime_json_read_plain_string(&json_string, &index, &plain_result) != '"' ||
        index != 33 || plain_result.length != 15 ||
        memcmp(plain_result.data, json_string_data + 17, 15) != 0) {
        fdn_string_drop(&plain_result);
        return 30;
    }
    const char *plain_data = plain_result.data;
    const bool preserves_plain =
        foundation_runtime_json_read_plain_string(&json_string, &index, &plain_result) == 0 &&
        index == 33 && plain_result.data == plain_data;
    index = json_string.length;
    const bool at_end =
        foundation_runtime_json_read_plain_string(&json_string, &index, &plain_result) == 256 &&
        index == json_string.length && plain_result.data == plain_data;
    fdn_string_drop(&plain_result);
    if (!preserves_plain || !at_end) {
        return 31;
    }
    /* Short numbers, long ones, those at the end of the text and bytes that are no number. */
    static const struct {
        const char *text;
        uint64_t end;
        bool found;
    } numbers[] = {
        {"0,               ", 1, true},         {"-12.5]             ", 5, true},
        {"123456789012345  ", 15, true},        {"1234567890123456 ", 16, true},
        {"1234567.1234567, ", 15, true},        {"1.5e+10            ", 7, true},
        {"-0.25", 5, true},                     {"42", 2, true},
        {"01               ", 1, false},        {"-                ", 1, false},
        {"1.               ", 2, false},        {"1e               ", 2, false},
        {"x                ", 0, false},
    };
    for (size_t at = 0; at < sizeof(numbers) / sizeof(numbers[0]); ++at) {
        const fdn_string source = fdn_string_static(numbers[at].text, strlen(numbers[at].text));
        fdn_string copy = fdn_string_static("", 0);
        fdn_text text = fdn_text_static("", 0);
        uint64_t copy_end = 0;
        uint64_t text_end = 0;
        const bool copied = foundation_runtime_json_read_number(&source, &copy_end, &copy);
        const bool found = foundation_text_json_number(&source, &text_end, &text);
        const fdn_string lent = fdn_text_lend(&text);
        const size_t length = numbers[at].found ? (size_t)numbers[at].end : 0;
        const bool equal = copied == numbers[at].found && found == copied &&
                           copy_end == numbers[at].end && text_end == copy_end &&
                           copy.length == length && lent.length == length &&
                           memcmp(copy.data, source.data, length) == 0 &&
                           memcmp(lent.data, source.data, length) == 0;
        fdn_string_drop(&copy);
        fdn_text_drop(&text);
        if (!equal) return 32;
    }
    const fdn_string digits = fdn_string_static("x0123456789\xc2\xb2", 13);
    const fdn_string digits_only = fdn_string_static("01234567890123456789", 20);
    if (foundation_runtime_string_skip_ascii_digits(&digits, 0) != 0 ||
        foundation_runtime_string_skip_ascii_digits(&digits, 1) != 11 ||
        foundation_runtime_string_skip_ascii_digits(&digits_only, 0) != digits_only.length ||
        foundation_runtime_string_skip_ascii_digits(&digits, UINT64_MAX) != UINT64_MAX) {
        return 21;
    }
    static const char literal_data[] = "null, true,false,\r\nnull,false,true,null,false \t]";
    const fdn_string literal_run = fdn_string_static(literal_data, sizeof(literal_data) - 1);
    uint16_t literal_tags = 0;
    uint64_t literal_end = 0;
    if (!foundation_runtime_json_literal_block(&literal_run, &literal_end, &literal_tags) ||
        literal_tags != UINT16_C(0x9e6d) || literal_end != literal_run.length - 1) {
        return 22;
    }
    const fdn_string literal_prefix = fdn_string_static(literal_data, literal_run.length - 1);
    literal_end = 0;
    if (foundation_runtime_json_literal_block(&literal_prefix, &literal_end, &literal_tags) ||
        literal_tags != UINT16_C(0x9e6d) || literal_end != 0) {
        return 23;
    }
    literal_end = UINT64_MAX;
    if (foundation_runtime_json_literal_block(&literal_run, &literal_end, &literal_tags) ||
        literal_tags != UINT16_C(0x9e6d) || literal_end != UINT64_MAX) {
        return 24;
    }
    if (foundation_runtime_string_hash_fnv1a(&empty_hash_input) !=
        UINT64_C(0xcbf29ce484222325)) {
        return 15;
    }
    if (foundation_runtime_string_slice(&copied, 1, 3, &sliced) != 0 ||
        !fdn_string_equal(sliced, fdn_string_static("\xc3\xa9", 2))) {
        return 8;
    }
    fdn_string_drop(&sliced);
    if (foundation_runtime_string_slice(&copied, 2, 3, &sliced) != 2 ||
        sliced.length != 0 || sliced.owned != 0) {
        return 9;
    }
    fdn_string_drop(&copied);

    fdn_string moved = fdn_string_move(&joined);
    if (joined.data != NULL || joined.length != 0 || joined.owned != 0 ||
        moved.owned == 0 || moved.length != sizeof(expected_data) ||
        memcmp(moved.data, expected_data, sizeof(expected_data)) != 0) {
        return 3;
    }
    fdn_string_drop(&moved);
    if (moved.data != NULL || moved.length != 0 || moved.owned != 0) {
        return 4;
    }
    builder = foundation_runtime_string_builder_open();
    foundation_runtime_string_builder_append(
        builder, &(fdn_string){"foundation ", 11, 0});
    if (!foundation_runtime_string_builder_append_code_point(builder, 0x1f642) ||
        foundation_runtime_string_builder_append_code_point(builder, 0xd800)) {
        return 5;
    }
    built = foundation_runtime_string_builder_finish(builder);
    if (!fdn_string_equal(built, fdn_string_static("foundation \xf0\x9f\x99\x82", 15)) ||
        foundation_runtime_string_builder_live_handles() != 0) {
        fdn_string_drop(&built);
        return 10;
    }
    fdn_string_drop(&built);
    builder = foundation_runtime_string_builder_open();
    foundation_runtime_string_builder_close(builder);
    if (foundation_runtime_string_builder_live_handles() != 0) {
        return 11;
    }
    formatted_i32 = foundation_runtime_format_i32(INT32_MIN);
    formatted_u64 = foundation_runtime_format_u64(UINT64_MAX);
    if (!fdn_string_equal(formatted_i32, fdn_string_static("-2147483648", 11)) ||
        !fdn_string_equal(formatted_u64, fdn_string_static("18446744073709551615", 20))) {
        fdn_string_drop(&formatted_i32);
        fdn_string_drop(&formatted_u64);
        return 12;
    }
    fdn_string_drop(&formatted_i32);
    fdn_string_drop(&formatted_u64);
    if (fdn_total_allocations() - allocations_before !=
            fdn_total_deallocations() - deallocations_before ||
        fdn_live_allocations() != 0) {
        return 13;
    }
    char text[261];
    memset(text, 'a', sizeof(text));
    if (!fdn_utf8_valid(text, sizeof(text))) {
        return 25;
    }
    memcpy(text + 127, "\xe2\x82\xac", 3);
    if (!fdn_utf8_valid(text, sizeof(text)) || fdn_utf8_valid(text, 129)) {
        return 26;
    }
    text[127] = 'a';
    text[128] = 'a';
    text[129] = 'a';
    memcpy(text + 256, "\x80", 1);
    if (fdn_utf8_valid(text, sizeof(text))) {
        return 27;
    }
    if (!check_utf8_places() || !check_utf8_lengths()) {
        return 41;
    }
    if (!check_json_string_places()) {
        return 42;
    }
    if (!check_json_integers()) {
        return 43;
    }
    if (!check_same_bytes()) {
        return 44;
    }
    if (!check_arguments() || fdn_live_allocations() != 0) {
        return 40;
    }
    return 0;
}
