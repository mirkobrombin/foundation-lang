#include <stdbool.h>
#include <stdint.h>
struct pair { int64_t first, second; };
static int64_t *kept;
static const struct pair *seen;
int32_t test_keep(int64_t *value) { kept = value; return 0; }
int32_t test_keep_later(int64_t *value) { return test_keep(value); }
int32_t test_keep_pair(struct pair *value) { kept = &value->second; return 0; }
int32_t test_read_pair(const struct pair *value) { seen = value; return 0; }
int32_t test_bump(void) { *kept += 1; return 0; }
int64_t test_look(void) { return seen->first; }

static void (*handler)(bool *);
static bool *flag;
int32_t test_connect(void (*called)(bool *), bool *failed) { handler = called; flag = failed; return 1; }
void test_fire(void) { handler(flag); }

typedef int32_t (*keeper)(int64_t *);
keeper test_pick(void) { return test_keep; }
