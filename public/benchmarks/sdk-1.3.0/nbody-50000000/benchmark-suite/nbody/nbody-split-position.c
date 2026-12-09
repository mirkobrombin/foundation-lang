#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct body { double x, y, z, vx, vy, vz, mass; };
#include "initial.h"

static void offset(struct body bodies[5]) {
    double momentum[3] = {0.0, 0.0, 0.0};
    for (size_t i = 0; i < 5; ++i) {
        momentum[0] += bodies[i].vx * bodies[i].mass;
        momentum[1] += bodies[i].vy * bodies[i].mass;
        momentum[2] += bodies[i].vz * bodies[i].mass;
    }
    bodies[0].vx = -momentum[0] / bodies[0].mass;
    bodies[0].vy = -momentum[1] / bodies[0].mass;
    bodies[0].vz = -momentum[2] / bodies[0].mass;
}

static void advance(struct body bodies[5]) {
    for (size_t i = 0; i < 5; ++i) {
        for (size_t j = i + 1; j < 5; ++j) {
            const double x = bodies[i].x - bodies[j].x;
            const double y = bodies[i].y - bodies[j].y;
            const double z = bodies[i].z - bodies[j].z;
            const double squared = x * x + y * y + z * z;
            const double factor = 0.01 / (squared * sqrt(squared));
            const double left = bodies[j].mass * factor;
            const double right = bodies[i].mass * factor;
            bodies[i].vx -= x * left;
            bodies[i].vy -= y * left;
            bodies[i].vz -= z * left;
            bodies[j].vx += x * right;
            bodies[j].vy += y * right;
            bodies[j].vz += z * right;
        }
    }
    for (size_t i = 0; i < 5; ++i) {
        bodies[i].x += 0.01 * bodies[i].vx;
        bodies[i].y += 0.01 * bodies[i].vy;
        bodies[i].z += 0.01 * bodies[i].vz;
    }
}

static double energy(const struct body bodies[5]) {
    double result = 0.0;
    for (size_t i = 0; i < 5; ++i) {
        const struct body item = bodies[i];
        result += 0.5 * item.mass * (item.vx * item.vx + item.vy * item.vy + item.vz * item.vz);
        for (size_t j = i + 1; j < 5; ++j) {
            const double x = item.x - bodies[j].x;
            const double y = item.y - bodies[j].y;
            const double z = item.z - bodies[j].z;
            result -= item.mass * bodies[j].mass / sqrt(x * x + y * y + z * z);
        }
    }
    return result;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const uint64_t count = strtoull(argv[1], NULL, 10);
    if (count == 0 || count > 50000000) return 2;
    struct body bodies[5];
    memcpy(bodies, initial, sizeof(bodies));
    offset(bodies);
    printf("%.9f\n", energy(bodies));
    for (uint64_t step = 0; step < count; ++step) advance(bodies);
    printf("%.9f\n", energy(bodies));
}
