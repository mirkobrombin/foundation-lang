#include <stdbool.h>
static bool *flag;
void test_connect(bool *failed) { flag = failed; }
void test_signal(void) { *flag = true; }
