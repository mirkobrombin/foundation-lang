enum fdn_json_doc_kind { fdn_json_doc_tag_null, fdn_json_doc_tag_false, fdn_json_doc_tag_true, fdn_json_doc_tag_number, fdn_json_doc_tag_text, fdn_json_doc_tag_key, fdn_json_doc_tag_array, fdn_json_doc_tag_object };
enum { fdn_json_doc_value_bits = 29, fdn_json_doc_depth_limit = 128 };
static const uint32_t fdn_json_doc_value_mask = (UINT32_C(1) << fdn_json_doc_value_bits) - 1;

struct fdn_json_doc_token {
    uint32_t start;
    uint32_t extent;
    uint32_t kind_and_value;
};

struct fdn_json_doc_scan {
    const char *input;
    size_t length;
    size_t position;
    struct fdn_json_doc_token *tokens;
    uint32_t used;
    uint32_t capacity;
};

static unsigned fdn_json_doc_peek(const struct fdn_json_doc_scan *document) {
    if (document->position == document->length) return 256;
    return (unsigned char)document->input[document->position];
}

static void fdn_json_doc_whitespace(struct fdn_json_doc_scan *document) {
    unsigned byte;
    while ((byte = fdn_json_doc_peek(document)) == ' ' || byte == '\n' || byte == '\r' || byte == '\t') {
        document->position++;
    }
}

static bool fdn_json_doc_take(struct fdn_json_doc_scan *document, unsigned byte) {
    if (fdn_json_doc_peek(document) != byte) return false;
    document->position++;
    return true;
}

static bool fdn_json_doc_word(struct fdn_json_doc_scan *document, const char *value, size_t length) {
    if (length > document->length - document->position ||
        memcmp(document->input + document->position, value, length) != 0) return false;
    document->position += length;
    return true;
}

static bool fdn_json_doc_reserve(struct fdn_json_doc_scan *document, uint32_t needed) {
    if (needed > fdn_json_doc_value_mask) return false;
    if (needed > document->capacity) {
        uint32_t capacity = document->capacity == 0 ? 64 : document->capacity * 2;
        if (capacity < needed) capacity = needed;
        if (capacity > fdn_json_doc_value_mask) capacity = fdn_json_doc_value_mask;
#if SIZE_MAX <= UINT32_MAX
        if (capacity > SIZE_MAX / sizeof(*document->tokens)) return false;
#endif
        struct fdn_json_doc_token *tokens = fdn_alloc((size_t)capacity * sizeof(*tokens));
        if (document->used != 0) {
            memcpy(tokens, document->tokens, (size_t)document->used * sizeof(*tokens));
            fdn_dealloc(document->tokens);
        }
        document->tokens = tokens;
        document->capacity = capacity;
    }
    return true;
}

static bool fdn_json_doc_append(struct fdn_json_doc_scan *document, enum fdn_json_doc_kind kind, size_t start, size_t extent,
                   uint32_t value) {
    if (document->used == fdn_json_doc_value_mask || value > fdn_json_doc_value_mask) return false;
    if (document->used == document->capacity &&
        !fdn_json_doc_reserve(document, document->used + 1)) return false;
    document->tokens[document->used++] = (struct fdn_json_doc_token){
        (uint32_t)start, (uint32_t)extent, ((uint32_t)kind << fdn_json_doc_value_bits) | value
    };
    return true;
}

static bool fdn_json_doc_number(struct fdn_json_doc_scan *document, size_t start) {
    const fdn_string input = fdn_string_static(document->input, document->length);
    uint64_t end = document->position;
    if (!foundation_runtime_json_scan_number(&input, &end)) return false;
    document->position = (size_t)end;
    return fdn_json_doc_append(document, fdn_json_doc_tag_number, start, document->position - start, 0);
}

static bool fdn_json_doc_hex_unit(struct fdn_json_doc_scan *document, unsigned *unit) {
    *unit = 0;
    for (unsigned index = 0; index < 4; index++) {
        unsigned byte = fdn_json_doc_peek(document);
        unsigned digit_value;
        if (byte >= '0' && byte <= '9') digit_value = byte - '0';
        else if (byte >= 'a' && byte <= 'f') digit_value = byte - 'a' + 10;
        else if (byte >= 'A' && byte <= 'F') digit_value = byte - 'A' + 10;
        else return false;
        document->position++;
        *unit = *unit * 16 + digit_value;
    }
    return true;
}

static bool fdn_json_doc_escape_codepoint(struct fdn_json_doc_scan *document, uint32_t *codepoint) {
    const unsigned byte = fdn_json_doc_peek(document);
    if (byte == 256) return false;
    document->position++;
    switch (byte) {
    case '"': case '\\': case '/': *codepoint = byte; return true;
    case 'b': *codepoint = 8; return true;
    case 'f': *codepoint = 12; return true;
    case 'n': *codepoint = 10; return true;
    case 'r': *codepoint = 13; return true;
    case 't': *codepoint = 9; return true;
    case 'u': {
        unsigned first;
        if (!fdn_json_doc_hex_unit(document, &first)) return false;
        if (first >= 0xd800 && first <= 0xdbff) {
            unsigned second;
            if (!fdn_json_doc_word(document, "\\u", 2) || !fdn_json_doc_hex_unit(document, &second) ||
                second < 0xdc00 || second > 0xdfff) return false;
            *codepoint = 0x10000 + ((first - 0xd800) << 10) + second - 0xdc00;
            return true;
        }
        if (first >= 0xdc00 && first <= 0xdfff) return false;
        *codepoint = first;
        return true;
    }
    default:
        return false;
    }
}

static bool fdn_json_doc_string(struct fdn_json_doc_scan *document, enum fdn_json_doc_kind kind) {
    if (!fdn_json_doc_take(document, '"')) return false;
    const size_t start = document->position;
    uint32_t decoded = 0;
    unsigned byte;
    while ((byte = fdn_json_doc_peek(document)) != '"') {
        if (byte < 32 || byte == 256) return false;
        document->position++;
        if (byte != '\\') {
            decoded++;
            continue;
        }
        uint32_t codepoint;
        if (!fdn_json_doc_escape_codepoint(document, &codepoint)) return false;
        decoded += codepoint < 0x80 ? 1 : codepoint < 0x800 ? 2 : codepoint < 0x10000 ? 3 : 4;
    }
    const size_t extent = document->position - start;
    document->position++;
    return fdn_json_doc_append(document, kind, start, extent, decoded);
}

static bool fdn_json_doc_read_scalar(struct fdn_json_doc_scan *document) {
    const size_t start = document->position;
    switch (fdn_json_doc_peek(document)) {
    case '"': return fdn_json_doc_string(document, fdn_json_doc_tag_text);
    case 'n': return fdn_json_doc_word(document, "null", 4) && fdn_json_doc_append(document, fdn_json_doc_tag_null, start, 4, 0);
    case 'f': return fdn_json_doc_word(document, "false", 5) && fdn_json_doc_append(document, fdn_json_doc_tag_false, start, 5, 0);
    case 't': return fdn_json_doc_word(document, "true", 4) && fdn_json_doc_append(document, fdn_json_doc_tag_true, start, 4, 0);
    default: return fdn_json_doc_number(document, start);
    }
}

static bool fdn_json_doc_read_key(struct fdn_json_doc_scan *document) {
    if (!fdn_json_doc_string(document, fdn_json_doc_tag_key)) return false;
    fdn_json_doc_whitespace(document);
    return fdn_json_doc_take(document, ':');
}

static void fdn_json_doc_end_container(struct fdn_json_doc_scan *document, uint32_t index) {
    struct fdn_json_doc_token *container = &document->tokens[index];
    container->extent = (uint32_t)(document->position - container->start);
    container->kind_and_value |= document->used;
}

#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
static bool fdn_json_compact_integers(const fdn_string *value, uint64_t start,
                                      uint64_t starts[8], uint64_t ends[8]) {
    const __m128i below = _mm_set1_epi8('0' - 1);
    const __m128i above = _mm_set1_epi8('9' + 1);
    const __m128i comma = _mm_set1_epi8(',');
    const __m128i minus = _mm_set1_epi8('-');
    uint64_t position = start;
    uint64_t token = start;
    unsigned slots = 0;
    unsigned token_start = 1;
    while (value->length - position >= 16) {
        const __m128i bytes = _mm_loadu_si128((const __m128i_u *)(value->data + position));
        const __m128i digits = _mm_and_si128(_mm_cmpgt_epi8(bytes, below),
                                             _mm_cmpgt_epi8(above, bytes));
        const unsigned digit_bits = (unsigned)_mm_movemask_epi8(digits);
        const unsigned comma_bits = (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(bytes, comma));
        const unsigned minus_bits = (unsigned)_mm_movemask_epi8(_mm_cmpeq_epi8(bytes, minus));
        const unsigned valid_minus = minus_bits & ((comma_bits << 1) | token_start);
        const unsigned invalid = (~(digit_bits | comma_bits | valid_minus)) & 0xffffU;
        const unsigned limit = invalid == 0 ? 16 : (unsigned)__builtin_ctz(invalid);
        unsigned separators = comma_bits & ((1U << limit) - 1U);
        while (separators != 0) {
            const uint64_t end = position + (unsigned)__builtin_ctz(separators);
            separators &= separators - 1;
            if (end == token) return false;
            const uint64_t first_digit = token + (value->data[token] == '-');
            if (first_digit == end || (end - first_digit > 1 && value->data[first_digit] == '0')) {
                return false;
            }
            starts[slots] = token;
            ends[slots] = end;
            if (++slots == 8) return true;
            token = end + 1;
        }
        if (invalid != 0) return false;
        token_start = comma_bits >> 15;
        position += 16;
    }
    return false;
}
#endif

#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
static bool fdn_json_doc_read_number_block(struct fdn_json_doc_scan *document) {
    if (document->length - document->position < 32) return false;
    const fdn_string input = fdn_string_static(document->input, document->length);
    uint64_t start[8];
    uint64_t end[8];
    if (!fdn_json_compact_integers(&input, document->position, start, end)) return false;
    uint32_t needed = document->used + 8;
    if (document->used <= 8 && document->length >= 32768) {
        const size_t span = (size_t)(end[7] - start[0]) + 1;
        const size_t approximate = document->length / ((span + 7) / 8);
        const uint32_t estimated = (uint32_t)(approximate < 16384 ? approximate : 16384);
        if (estimated > needed) needed = estimated;
    }
    if (fdn_json_doc_value_mask - document->used < 8 ||
        !fdn_json_doc_reserve(document, needed)) return false;
    const uint32_t tag = (uint32_t)fdn_json_doc_tag_number << fdn_json_doc_value_bits;
    struct fdn_json_doc_token *tokens = document->tokens + document->used;
#if defined(__clang__)
#pragma clang loop unroll(full)
#elif defined(__GNUC__)
#pragma GCC unroll 8
#endif
    for (size_t slot = 0; slot < 8; ++slot) {
        tokens[slot] = (struct fdn_json_doc_token) {
            (uint32_t)start[slot], (uint32_t)(end[slot] - start[slot]), tag
        };
    }
    document->used += 8;
    document->position = (size_t)end[7];
    return true;
}
#endif


#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
static void fdn_json_doc_read_number_prefix(struct fdn_json_doc_scan *document) {
    for (;;) {
        const unsigned byte = fdn_json_doc_peek(document);
        if ((byte != '-' && (byte < '0' || byte > '9')) ||
            !fdn_json_doc_read_number_block(document)) return;
        // A successful block ends at a comma before the next value.
        ++document->position;
    }
}
#elif defined(FDN_NEON)
/* Whether the next eight bytes may be numbers of a longer list. None of the bytes that numbers and
   commas are made of has the bit of 0x40, or the bit of 0x02 without that of 0x10. A bracket, a
   quote, a letter and a point do. */
static FDN_ALWAYS_INLINE bool fdn_json_doc_at_numbers(const struct fdn_json_doc_scan *document) {
    if (document->length - document->position < 16) return false;
    uint64_t word;
    memcpy(&word, document->input + document->position, sizeof(word));
    return ((word & UINT64_C(0x4040404040404040)) |
            (word & ~(word >> 3U) & UINT64_C(0x0202020202020202))) == 0;
}

/* Read integers as long as each has a comma right behind it. The rest is left to the caller. */
__attribute__((noinline))
static void fdn_json_doc_read_number_prefix(struct fdn_json_doc_scan *document) {
    const uint32_t tag = (uint32_t)fdn_json_doc_tag_number << fdn_json_doc_value_bits;
    const char *input = document->input;
    size_t position = document->position;
    uint8x16_t before = vdupq_n_u8(0xff);
    while (document->length - position >= 16) {
        const uint8x16_t bytes = vld1q_u8((const uint8_t *)input + position);
        const uint8x16_t digits = vcleq_u8(vsubq_u8(bytes, vdupq_n_u8('0')), vdupq_n_u8(9));
        const uint8x16_t commas = vceqq_u8(bytes, vdupq_n_u8(','));
        const uint8x16_t signs = vandq_u8(vceqq_u8(bytes, vdupq_n_u8('-')),
                                          vextq_u8(before, commas, 15));
        const uint64_t invalid = ~fdn_neon_mask(vorrq_u8(vorrq_u8(digits, commas), signs));
        /* One bit for each comma in front of the first byte that does not belong here. */
        uint64_t separators = fdn_neon_mask(commas) & UINT64_C(0x8888888888888888) &
                              ~invalid & (invalid - 1U);
        if (separators != 0 && !fdn_json_doc_reserve(document, document->used + 16)) return;
        while (separators != 0) {
            const size_t start = document->position;
            const size_t end = position + (unsigned)__builtin_ctzll(separators) / 4U;
            const size_t first = start + (input[start] == '-');
            if (first >= end || (end - first > 1 && input[first] == '0')) return;
            document->tokens[document->used++] =
                (struct fdn_json_doc_token){(uint32_t)start, (uint32_t)(end - start), tag};
            document->position = end + 1;
            separators &= separators - 1U;
        }
        if (invalid != 0) return;
        before = commas;
        position += 16;
    }
}
#endif

static bool fdn_json_doc_read_value(struct fdn_json_doc_scan *document) {
    uint32_t frames[fdn_json_doc_depth_limit];
    unsigned depth = 0;
    for (;;) {
        fdn_json_doc_whitespace(document);
        const unsigned byte = fdn_json_doc_peek(document);
        if (byte == '[' || byte == '{') {
            if (depth == fdn_json_doc_depth_limit) return false;
            const size_t start = document->position++;
            const bool object = byte == '{';
            const uint32_t index = document->used;
            if (!fdn_json_doc_append(document, object ? fdn_json_doc_tag_object : fdn_json_doc_tag_array, start, 0, 0)) return false;
            fdn_json_doc_whitespace(document);
            if (fdn_json_doc_take(document, object ? '}' : ']')) {
                fdn_json_doc_end_container(document, index);
            } else {
                frames[depth++] = index;
                if (object) {
                    if (!fdn_json_doc_read_key(document)) return false;
                }
#if !defined(FOUNDATION_FREESTANDING) && defined(__SSE2__) && (defined(__GNUC__) || defined(__clang__))
                else {
                    fdn_json_doc_read_number_prefix(document);
                }
#elif defined(FDN_NEON)
                else if (fdn_json_doc_at_numbers(document)) {
                    fdn_json_doc_read_number_prefix(document);
                }
#endif
                continue;
            }
        } else if (!fdn_json_doc_read_scalar(document)) {
            return false;
        }
        while (depth != 0) {
            fdn_json_doc_whitespace(document);
            const uint32_t index = frames[depth - 1];
            const bool object = document->tokens[index].kind_and_value >> fdn_json_doc_value_bits == fdn_json_doc_tag_object;
            if (fdn_json_doc_take(document, object ? '}' : ']')) {
                fdn_json_doc_end_container(document, index);
                --depth;
                continue;
            }
            if (!fdn_json_doc_take(document, ',')) return false;
            if (object) {
                fdn_json_doc_whitespace(document);
                if (!fdn_json_doc_read_key(document)) return false;
            }
            break;
        }
        if (depth == 0) return true;
    }
}

static uint32_t fdn_json_doc_key_codepoint(struct fdn_json_doc_scan *key) {
    const unsigned byte = (unsigned char)key->input[key->position++];
    if (byte == '\\') {
        uint32_t codepoint;
        if (!fdn_json_doc_escape_codepoint(key, &codepoint)) fdn_panic_cstr("invalid JSON document token");
        return codepoint;
    }
    if (byte < 0x80) return byte;
    unsigned remaining = byte < 0xe0 ? 1 : byte < 0xf0 ? 2 : 3;
    uint32_t codepoint = byte & (0x3fU >> remaining);
    while (remaining-- != 0) {
        codepoint = (codepoint << 6) | ((unsigned char)key->input[key->position++] & 0x3f);
    }
    return codepoint;
}

static struct fdn_json_doc_scan fdn_json_doc_key_text(const struct fdn_json_doc_scan *document, struct fdn_json_doc_token token) {
    return (struct fdn_json_doc_scan){.input = document->input + token.start, .length = token.extent};
}

static bool fdn_json_doc_same_key(const struct fdn_json_doc_scan *document, struct fdn_json_doc_token left, struct fdn_json_doc_token right) {
    const uint32_t length = left.kind_and_value & fdn_json_doc_value_mask;
    if (length != (right.kind_and_value & fdn_json_doc_value_mask)) return false;
    struct fdn_json_doc_scan a = fdn_json_doc_key_text(document, left);
    struct fdn_json_doc_scan b = fdn_json_doc_key_text(document, right);
    if (a.length == length && b.length == length) return memcmp(a.input, b.input, length) == 0;
    while (a.position < a.length && b.position < b.length) {
        if (fdn_json_doc_key_codepoint(&a) != fdn_json_doc_key_codepoint(&b)) return false;
    }
    return a.position == a.length && b.position == b.length;
}

static uint32_t fdn_json_doc_next_key(const struct fdn_json_doc_scan *document, uint32_t key) {
    const uint32_t value = key + 1;
    const uint32_t kind_and_value = document->tokens[value].kind_and_value;
    return kind_and_value >> fdn_json_doc_value_bits >= fdn_json_doc_tag_array ? kind_and_value & fdn_json_doc_value_mask : value + 1;
}

struct fdn_json_doc_key_entry {
    uint64_t hash;
    uint32_t index;
};

static int fdn_json_doc_compare_entry(const struct fdn_json_doc_scan *document,
                         struct fdn_json_doc_key_entry left, struct fdn_json_doc_key_entry right) {
    if (left.hash != right.hash) return left.hash < right.hash ? -1 : 1;
    struct fdn_json_doc_scan a = fdn_json_doc_key_text(document, document->tokens[left.index]);
    struct fdn_json_doc_scan b = fdn_json_doc_key_text(document, document->tokens[right.index]);
    while (a.position < a.length && b.position < b.length) {
        const uint32_t first = fdn_json_doc_key_codepoint(&a);
        const uint32_t second = fdn_json_doc_key_codepoint(&b);
        if (first != second) return first < second ? -1 : 1;
    }
    return (a.position != a.length) - (b.position != b.length);
}

static void fdn_json_doc_sift_entries(const struct fdn_json_doc_scan *document, struct fdn_json_doc_key_entry *entries,
                         size_t position, size_t count) {
    const struct fdn_json_doc_key_entry root = entries[position];
    while (position < count / 2) {
        size_t child = position * 2 + 1;
        if (child + 1 < count && fdn_json_doc_compare_entry(document, entries[child], entries[child + 1]) < 0) {
            ++child;
        }
        if (fdn_json_doc_compare_entry(document, root, entries[child]) >= 0) break;
        entries[position] = entries[child];
        position = child;
    }
    entries[position] = root;
}

static void fdn_json_doc_sort_entries(const struct fdn_json_doc_scan *document, struct fdn_json_doc_key_entry *entries, size_t count) {
    for (size_t position = count / 2; position != 0; --position) {
        fdn_json_doc_sift_entries(document, entries, position - 1, count);
    }
    while (count > 1) {
        const struct fdn_json_doc_key_entry first = entries[0];
        entries[0] = entries[--count];
        entries[count] = first;
        fdn_json_doc_sift_entries(document, entries, 0, count);
    }
}

static bool fdn_json_doc_unique_keys(const struct fdn_json_doc_scan *document) {
    struct fdn_json_doc_key_entry *entries = NULL;
    size_t capacity = 0;
    bool unique = true;
    for (uint32_t index = 0; index < document->used && unique; index++) {
        const uint32_t kind_and_value = document->tokens[index].kind_and_value;
        if (kind_and_value >> fdn_json_doc_value_bits != fdn_json_doc_tag_object) continue;
        const uint32_t end = kind_and_value & fdn_json_doc_value_mask;
        uint32_t small[8];
        uint32_t count = 0;
        uint32_t key = index + 1;
        while (key < end && count < sizeof(small) / sizeof(*small)) {
            for (uint32_t prior = 0; prior < count; prior++) {
                if (fdn_json_doc_same_key(document, document->tokens[key], document->tokens[small[prior]])) {
                    unique = false;
                    break;
                }
            }
            if (!unique) break;
            small[count++] = key;
            key = fdn_json_doc_next_key(document, key);
        }
        if (!unique || key == end) continue;
        for (; key < end; key = fdn_json_doc_next_key(document, key)) count++;
        if (count > capacity) {
#if SIZE_MAX <= UINT32_MAX
            if (count > SIZE_MAX / sizeof(*entries)) {
                unique = false;
                break;
            }
#endif
            if (entries != NULL) fdn_dealloc(entries);
            entries = fdn_alloc((size_t)count * sizeof(*entries));
            capacity = count;
        }
        key = index + 1;
        for (uint32_t field = 0; field < count; field++) {
            struct fdn_json_doc_scan text = fdn_json_doc_key_text(document, document->tokens[key]);
            uint64_t hash = UINT64_C(14695981039346656037);
            while (text.position < text.length) {
                hash = (hash ^ fdn_json_doc_key_codepoint(&text)) * UINT64_C(1099511628211);
            }
            entries[field] = (struct fdn_json_doc_key_entry){hash, key};
            key = fdn_json_doc_next_key(document, key);
        }
        fdn_json_doc_sort_entries(document, entries, count);
        for (uint32_t field = 1; field < count && unique; field++) {
            unique = fdn_json_doc_compare_entry(document, entries[field - 1], entries[field]) != 0;
        }
    }
    if (entries != NULL) fdn_dealloc(entries);
    return unique;
}

static bool fdn_json_doc_json_view_read(struct fdn_json_doc_scan *document, const char *input, size_t length) {
    document->input = input;
    document->length = length;
    document->position = 0;
    document->used = 0;
    if (length > fdn_json_doc_value_mask || !fdn_utf8_valid(input, length) || !fdn_json_doc_read_value(document)) return false;
    fdn_json_doc_whitespace(document);
    return document->position == document->length && fdn_json_doc_unique_keys(document);
}

static size_t fdn_json_doc_encode_utf8(char *target, uint32_t codepoint) {
    if (codepoint < 0x80) {
        target[0] = (char)codepoint;
        return 1;
    }
    const size_t width = codepoint < 0x800 ? 2 : codepoint < 0x10000 ? 3 : 4;
    for (size_t byte = width - 1; byte != 0; byte--) {
        target[byte] = (char)(0x80 | (codepoint & 0x3f));
        codepoint >>= 6;
    }
    target[0] = (char)(((0xff << (8 - width)) & 0xff) | codepoint);
    return width;
}

/* Write a text whose escapes are resolved. */
static void fdn_json_doc_decode(struct fdn_json_doc_scan *text, char *decoded, size_t length) {
    size_t written = 0;
    while (text->position < text->length) {
        char bytes[4];
        const size_t width = fdn_json_doc_encode_utf8(bytes, fdn_json_doc_key_codepoint(text));
        if (width > length - written) fdn_panic_cstr("invalid JSON document token");
        memcpy(decoded + written, bytes, width);
        written += width;
    }
    if (written != length) fdn_panic_cstr("invalid JSON document token");
}

static fdn_string fdn_json_doc_copy_token(const struct fdn_json_doc_scan *document, struct fdn_json_doc_token token) {
    const enum fdn_json_doc_kind kind = token.kind_and_value >> fdn_json_doc_value_bits;
    const size_t length = kind == fdn_json_doc_tag_number ? token.extent : token.kind_and_value & fdn_json_doc_value_mask;
    struct fdn_json_doc_scan text = fdn_json_doc_key_text(document, token);
    if (text.length == length) {
        const fdn_string source = fdn_string_static(text.input, length);
        return foundation_runtime_string_copy(&source);
    }
    char *decoded = fdn_alloc(length);
    fdn_json_doc_decode(&text, decoded, length);
    return (fdn_string){decoded, length, 1};
}

static fdn_text fdn_json_doc_token_text(const struct fdn_json_doc_scan *document, struct fdn_json_doc_token token) {
    const enum fdn_json_doc_kind kind = token.kind_and_value >> fdn_json_doc_value_bits;
    const size_t length = kind == fdn_json_doc_tag_number ? token.extent : token.kind_and_value & fdn_json_doc_value_mask;
    struct fdn_json_doc_scan text = fdn_json_doc_key_text(document, token);
    if (text.length == length) return fdn_text_copy(text.input, length);
    char *bytes;
    fdn_text result = fdn_text_open(&bytes, length);
    fdn_json_doc_decode(&text, bytes == NULL ? (char *)&result : bytes, length);
    return result;
}



struct fdn_json_doc_owned {
    struct fdn_json_doc_scan tape;
    char *source;
};

uint64_t foundation_runtime_json_document_open(const fdn_string *input) {
    if (input == NULL || input->length > fdn_json_doc_value_mask ||
        (input->data == NULL && input->length != 0)) return 0;
    struct fdn_json_doc_owned *view = fdn_alloc(sizeof(*view));
    view->tape = (struct fdn_json_doc_scan){0};
    view->source = fdn_alloc(input->length);
    if (input->length != 0) memcpy(view->source, input->data, input->length);
    if (fdn_json_doc_json_view_read(&view->tape, view->source, input->length)) {
        return (uint64_t)(uintptr_t)view;
    }
    if (view->tape.tokens != NULL) fdn_dealloc(view->tape.tokens);
    fdn_dealloc(view->source);
    fdn_dealloc(view);
    return 0;
}

uint64_t foundation_runtime_json_document_entry(uint64_t handle, uint64_t index) {
    const struct fdn_json_doc_owned *view = (const struct fdn_json_doc_owned *)(uintptr_t)handle;
    if (view == NULL || index >= view->tape.used) return UINT64_MAX;
    const struct fdn_json_doc_token token = view->tape.tokens[index];
    const enum fdn_json_doc_kind kind = token.kind_and_value >> fdn_json_doc_value_bits;
    const uint64_t length = kind == fdn_json_doc_tag_number ? token.extent : token.kind_and_value & fdn_json_doc_value_mask;
    return ((uint64_t)kind << 32) | length;
}

bool foundation_runtime_json_document_text(uint64_t handle, uint64_t index, fdn_string *output) {
    const struct fdn_json_doc_owned *view = (const struct fdn_json_doc_owned *)(uintptr_t)handle;
    if (view == NULL || output == NULL || index >= view->tape.used) return false;
    const struct fdn_json_doc_token token = view->tape.tokens[index];
    const enum fdn_json_doc_kind kind = token.kind_and_value >> fdn_json_doc_value_bits;
    if (kind != fdn_json_doc_tag_number && kind != fdn_json_doc_tag_text && kind != fdn_json_doc_tag_key) return false;
    const fdn_string copy = fdn_json_doc_copy_token(&view->tape, token);
    fdn_string_drop(output);
    *output = copy;
    return true;
}

bool foundation_text_json(uint64_t handle, uint64_t index, fdn_text *output) {
    const struct fdn_json_doc_owned *view = (const struct fdn_json_doc_owned *)(uintptr_t)handle;
    if (view == NULL || output == NULL || index >= view->tape.used) return false;
    const struct fdn_json_doc_token token = view->tape.tokens[index];
    const enum fdn_json_doc_kind kind = token.kind_and_value >> fdn_json_doc_value_bits;
    if (kind != fdn_json_doc_tag_number && kind != fdn_json_doc_tag_text && kind != fdn_json_doc_tag_key) return false;
    const fdn_text copy = fdn_json_doc_token_text(&view->tape, token);
    fdn_text_drop(output);
    *output = copy;
    return true;
}

void foundation_runtime_json_document_close(uint64_t handle) {
    struct fdn_json_doc_owned *view = (struct fdn_json_doc_owned *)(uintptr_t)handle;
    if (view == NULL) return;
    if (view->tape.tokens != NULL) fdn_dealloc(view->tape.tokens);
    fdn_dealloc(view->source);
    fdn_dealloc(view);
}
