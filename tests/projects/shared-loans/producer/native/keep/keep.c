#define _POSIX_C_SOURCE 200809L
#include <foundation/runtime.h>
#include <pthread.h>
#include <time.h>

static bool *flag;
void test_connect(bool *failed) { flag = failed; }
void test_signal(void) { *flag = true; }

typedef struct reader {
    const fdn_string *text;
    fdn_reactor_operation *operation;
} reader;

/* The text is read long after the call that started the operation. */
static void *read_later(void *raw) {
    reader *work = raw;
    nanosleep(&(struct timespec){0, 2000000}, NULL);
    int32_t sum = 0;
    for (size_t i = 0; i < work->text->length; i++) sum += (unsigned char)work->text->data[i];
    fdn_reactor_operation *operation = work->operation;
    fdn_dealloc(work);
    fdn_reactor_complete(operation, sum);
    return NULL;
}

void test_later(const fdn_string *text, fdn_reactor_operation *operation) {
    reader *work = fdn_alloc(sizeof(*work));
    *work = (reader){text, operation};
    pthread_t thread;
    if (pthread_create(&thread, NULL, read_later, work) != 0) fdn_panic_cstr("no thread");
    (void)pthread_detach(thread);
}
