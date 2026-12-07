#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static void product(double *restrict dst, const double *restrict src,
                    size_t size, bool transpose) {
    size_t row = 0;
    const size_t limit = size - size % 4;
    for (; row < limit; row += 4) {
        const double base = (double)row;
        double denominator = base * (base + 1.0) * 0.5 + (transpose ? 0.0 : base) + 1.0;
        double column_step = base + (transpose ? 2.0 : 1.0);
        const double row_offset = transpose ? -1.0 : 1.0;
        double sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;
        double sumNext0 = 0.0;
        double sumNext1 = 0.0;
        double sumNext2 = 0.0;
        double sumNext3 = 0.0;
        const size_t column_limit = size - size % 2;
        size_t column = 0;
        while (column < column_limit) {
            const double item0 = src[column];
            const double step0 = column_step + row_offset;
            sum0 += item0 / denominator;
            sum1 += item0 / (denominator + step0);
            sum2 += item0 / (denominator + step0 * 2.0 + 1.0);
            sum3 += item0 / (denominator + step0 * 3.0 + 3.0);
            const double item1 = src[column + 1];
            const double next_denominator = denominator + column_step;
            const double step1 = step0 + 1.0;
            sumNext0 += item1 / next_denominator;
            sumNext1 += item1 / (next_denominator + step1);
            sumNext2 += item1 / (next_denominator + step1 * 2.0 + 1.0);
            sumNext3 += item1 / (next_denominator + step1 * 3.0 + 3.0);
            denominator += column_step * 2.0 + 1.0;
            column_step += 2.0;
            column += 2;
        }
        for (; column < size; ++column) {
            const double item = src[column];
            const double step = column_step + row_offset;
            sum0 += item / denominator;
            sum1 += item / (denominator + step);
            sum2 += item / (denominator + step * 2.0 + 1.0);
            sum3 += item / (denominator + step * 3.0 + 3.0);
            denominator += column_step;
            column_step += 1.0;
        }
        dst[row + 0] = sum0 + sumNext0;
        dst[row + 1] = sum1 + sumNext1;
        dst[row + 2] = sum2 + sumNext2;
        dst[row + 3] = sum3 + sumNext3;
    }
    for (; row < size; ++row) {
        const double r = (double)row;
        double denominator = r * (r + 1.0) * 0.5 + (transpose ? 0.0 : r) + 1.0;
        double delta = r + (transpose ? 2.0 : 1.0);
        double sum = 0.0;
        for (size_t column = 0; column < size; ++column) {
            sum += src[column] / denominator;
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
