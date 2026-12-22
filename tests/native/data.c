#include <stdint.h>
#include <pthread.h>

struct flags {
    uint8_t kind;
    unsigned int mode : 3;
    int level : 5;
    uint16_t tail;
};

union value {
    int64_t integer;
    uint8_t bytes[12];
};

extern const struct flags sample_header_flags;
extern union value sample_header_value;
extern _Thread_local int32_t sample_header_thread;
extern const uint16_t sample_header_table[4];
extern int32_t sample_read_flags(const struct flags *);

static void *worker(void *opaque) {
    if (sample_header_thread != 6) return opaque;
    sample_header_thread = 99;
    return 0;
}

int __wrap_main(void) {
    if (sample_header_flags.kind != 1 || sample_header_flags.mode != 2 ||
        sample_header_flags.level != -3 || sample_header_flags.tail != 4) return 1;
    if (sample_header_value.integer != 5 || sample_header_thread != 6) return 2;
    for (unsigned i = 0; i < 4; ++i) {
        if (sample_header_table[i] != i + 1) return 3;
    }
    sample_header_value.bytes[0] = 11;
    sample_header_thread = 7;
    pthread_t thread;
    void *result = 0;
    if (pthread_create(&thread, 0, worker, &result)) return 4;
    if (pthread_join(thread, &result) || result || sample_header_thread != 7) return 5;
    if (sample_header_value.integer != 11) return 6;
    return sample_read_flags(&sample_header_flags);
}
