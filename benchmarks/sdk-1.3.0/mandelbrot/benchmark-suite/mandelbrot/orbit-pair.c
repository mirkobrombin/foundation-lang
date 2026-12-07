#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t sieve(void) {
    const size_t limit = 8000000;
    uint8_t *composite = calloc(limit, 1);
    if (!composite) abort();
    for (size_t prime = 2; prime * prime < limit; prime++) {
        if (composite[prime] == 0) {
            for (size_t multiple = prime * prime; multiple < limit; multiple += prime)
                composite[multiple] = 1;
        }
    }
    uint64_t count = 0;
    for (size_t index = 2; index < limit; index++)
        if (composite[index] == 0) count++;
    free(composite);
    return count;
}

static uint64_t matrix(void) {
    const size_t size = 448;
    uint8_t *left = calloc(size * size, sizeof(*left));
    uint8_t *right = calloc(size * size, sizeof(*right));
    if (!left || !right) abort();
    for (size_t index = 0; index < size * size; index++) {
        left[index] = index % 29;
        right[index] = (index * 3 + 7) % 31;
    }
    uint64_t total = 0;
    for (size_t row = 0; row < size; row++) {
        for (size_t column = 0; column < size; column++) {
            uint64_t dot = 0;
            for (size_t k = 0; k < size; k++)
                dot += (uint64_t)left[row * size + k] * right[column * size + k];
            total += dot;
        }
    }
    free(right);
    free(left);
    return total;
}

/* The grid has |c| < 2, so the first two iterations always execute. */
static uint64_t mandelbrot_orbit(double cr, double ci) {
    double zr = cr * cr - ci * ci + cr, zi = 2.0 * cr * ci + ci;
    uint64_t count = 2;
    while (count < 60 && zr * zr + zi * zi <= 4.0) {
        const double next = zr * zr - zi * zi + cr;
        zi = 2.0 * zr * zi + ci;
        zr = next;
        count++;
    }
    return count;
}

static int mandelbrot_interior(double cr, double ci) {
    const double x = cr - 0.25, yy = ci * ci;
    const double q = x * x + yy, bulb = cr + 1.0;
    return q * (q + x) < yy * 0.25 - 1e-12 ||
           bulb * bulb + yy < 0.0625 - 1e-12;
}

struct orbit_pair {
    uint64_t left;
    uint64_t right;
};

static struct orbit_pair orbit_pair(double a, double b, double ci) {
    double ar = a * a - ci * ci + a, ai = 2.0 * a * ci + ci;
    double br = b * b - ci * ci + b, bi = 2.0 * b * ci + ci;
    uint64_t count = 2;
    while (count < 60 && ar * ar + ai * ai <= 4.0 && br * br + bi * bi <= 4.0) {
        const double next_a = ar * ar - ai * ai + a;
        const double next_b = br * br - bi * bi + b;
        ai = 2.0 * ar * ai + ci;
        bi = 2.0 * br * bi + ci;
        ar = next_a;
        br = next_b;
        ++count;
    }
    uint64_t left = count;
    while (left < 60 && ar * ar + ai * ai <= 4.0) {
        const double next = ar * ar - ai * ai + a;
        ai = 2.0 * ar * ai + ci;
        ar = next;
        ++left;
    }
    uint64_t right = count;
    while (right < 60 && br * br + bi * bi <= 4.0) {
        const double next = br * br - bi * bi + b;
        bi = 2.0 * br * bi + ci;
        br = next;
        ++right;
    }
    return (struct orbit_pair){left, right};
}

static uint64_t mandelbrot(void) {
    uint64_t total = 0;
    for (int y = 0; y <= 450; y++) {
        uint64_t row_total = 0;
        const double ci = (double)(y - 450) / 512.0;
        for (int x = 0; x < 1200; x += 2) {
            const double left = (double)(x - 770) / 512.0;
            const double right = (double)(x - 769) / 512.0;
            const int inside_left = mandelbrot_interior(left, ci);
            const int inside_right = mandelbrot_interior(right, ci);
            if (inside_left || inside_right) {
                row_total += inside_left ? 60 : mandelbrot_orbit(left, ci);
                row_total += inside_right ? 60 : mandelbrot_orbit(right, ci);
            } else {
                const struct orbit_pair pair = orbit_pair(left, right, ci);
                row_total += pair.left + pair.right;
            }
        }
        total += y == 0 || y == 450 ? row_total : 2 * row_total;
    }
    return total;
}

static uint64_t decimal(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END)) abort();
    const long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET)) abort();
    uint8_t *input = malloc((size_t)length);
    if (!input || fread(input, 1, (size_t)length, file) != (size_t)length) abort();
    fclose(file);
    uint64_t total = 0, value = 0;
    for (long index = 0; index < length; index++) {
        if (input[index] == 10) {
            total += value;
            value = 0;
        } else {
            value = value * 10 + (uint64_t)(input[index] - 48);
        }
    }
    free(input);
    return total;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *name = argv[1];
    uint64_t result;
    if (!strcmp(name, "sieve")) result = sieve();
    else if (!strcmp(name, "matrix")) result = matrix();
    else if (!strcmp(name, "mandelbrot")) result = mandelbrot();
    else if (argc == 3 && !strcmp(name, "decimal")) result = decimal(argv[2]);
    else return 2;
    printf("%s %" PRIu64 "\n", name, result);
    return 0;
}
