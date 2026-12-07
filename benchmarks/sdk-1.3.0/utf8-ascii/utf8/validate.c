#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

bool fdn_utf8_valid(const char *value, size_t length);

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    FILE *file = fopen(argv[1], "rb");
    if (!file || fseek(file, 0, SEEK_END)) return 3;
    long length = ftell(file);
    if (length <= 0 || fseek(file, 0, SEEK_SET)) return 4;
    char *data = malloc((size_t)length);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) return 5;
    fclose(file);
    unsigned long repeats = strtoul(argv[2], NULL, 10);
    unsigned long valid = 0;
    for (unsigned long i = 0; i < repeats; i++)
        valid += fdn_utf8_valid(data, (size_t)length);
    free(data);
    printf("%lu\n", valid);
    return 0;
}
