#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static void product(double *restrict dst, const double *restrict src,
                    size_t size, bool transpose) {
    size_t row = 0;
    const size_t limit = size - size % 4;
    const double *end = src + size;
    for (; row < limit; row += 4) {
        const double base = (double)row;
        const double r0 = base;
        double denominator0 = r0 * (r0 + 1.0) * 0.5 + (transpose ? 0.0 : r0) + 1.0;
        double delta0 = r0 + (transpose ? 2.0 : 1.0);
        double sum0 = 0.0;
        const double r1 = base + 1.0;
        double denominator1 = r1 * (r1 + 1.0) * 0.5 + (transpose ? 0.0 : r1) + 1.0;
        double delta1 = r1 + (transpose ? 2.0 : 1.0);
        double sum1 = 0.0;
        const double r2 = base + 2.0;
        double denominator2 = r2 * (r2 + 1.0) * 0.5 + (transpose ? 0.0 : r2) + 1.0;
        double delta2 = r2 + (transpose ? 2.0 : 1.0);
        double sum2 = 0.0;
        const double r3 = base + 3.0;
        double denominator3 = r3 * (r3 + 1.0) * 0.5 + (transpose ? 0.0 : r3) + 1.0;
        double delta3 = r3 + (transpose ? 2.0 : 1.0);
        double sum3 = 0.0;
        for (const double *column = src; column < end; ++column) {
            const double item = *column;
            sum0 += item / denominator0;
            denominator0 += delta0;
            delta0 += 1.0;
            sum1 += item / denominator1;
            denominator1 += delta1;
            delta1 += 1.0;
            sum2 += item / denominator2;
            denominator2 += delta2;
            delta2 += 1.0;
            sum3 += item / denominator3;
            denominator3 += delta3;
            delta3 += 1.0;
        }
        dst[row + 0] = sum0;
        dst[row + 1] = sum1;
        dst[row + 2] = sum2;
        dst[row + 3] = sum3;
    }
    for (; row < size; ++row) {
        const double r = (double)row;
        double denominator = r * (r + 1.0) * 0.5 + (transpose ? 0.0 : r) + 1.0;
        double delta = r + (transpose ? 2.0 : 1.0);
        double sum = 0.0;
        for (const double *column = src; column < end; ++column) {
            sum += *column / denominator;
            denominator += delta;
            delta += 1.0;
        }
        dst[row] = sum;
    }
}

static void gram(double *dst, const double *src, double *scratch, size_t size) {
    product(scratch, src, size, false);
    product(dst, scratch, size, true);
}

static double spectral_norm(size_t size) {
    double *u = calloc(size, sizeof(*u));
    double *v = calloc(size, sizeof(*v));
    double *scratch = calloc(size, sizeof(*scratch));
    if (u == NULL || v == NULL || scratch == NULL) {
        abort();
    }
    for (size_t i = 0; i < size; ++i) {
        u[i] = 1.0;
    }
    for (unsigned iteration = 0; iteration < 10; ++iteration) {
        gram(v, u, scratch, size);
        gram(u, v, scratch, size);
    }
    double uv = 0.0;
    double vv = 0.0;
    for (size_t i = 0; i < size; ++i) {
        uv += u[i] * v[i];
        vv += v[i] * v[i];
    }
    free(scratch);
    free(v);
    free(u);
    return sqrt(uv / vv);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        return 2;
    }
    const unsigned long size = strtoul(argv[1], NULL, 10);
    if (size == 0 || size > 8192) {
        return 2;
    }
    printf("%.17g\n", spectral_norm((size_t)size));
    return 0;
}
