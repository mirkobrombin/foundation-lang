int memcmp(const void *left, const void *right, size_t size) {
    const unsigned char *a = left;
    const unsigned char *b = right;
    for (size_t i = 0; i < size; i++) {
        if (a[i] != b[i]) return a[i] - b[i];
    }
    return 0;
}

static fdn_string output;

__attribute__((export_name("input"))) char *input(void) {
    return name;
}

__attribute__((export_name("render"))) const char *render(unsigned int length) {
    if (length > sizeof(name)) return NULL;
    used = 0;
    const fdn_string line = fdn_string_static(name, length);
    output = render_note(&line);
    return output.data;
}

__attribute__((export_name("length"))) unsigned int length(void) {
    return output.length;
}
