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

static void interact(struct body *restrict left, struct body *restrict right) {
    const double x = left->x - right->x;
    const double y = left->y - right->y;
    const double z = left->z - right->z;
    const double squared = x * x + y * y + z * z;
    const double factor = 0.01 / (squared * sqrt(squared));
    const double left_factor = right->mass * factor;
    const double right_factor = left->mass * factor;
    left->vx -= x * left_factor;
    left->vy -= y * left_factor;
    left->vz -= z * left_factor;
    right->vx += x * right_factor;
    right->vy += y * right_factor;
    right->vz += z * right_factor;
}

static void move_body(struct body *body) {
    body->x += 0.01 * body->vx;
    body->y += 0.01 * body->vy;
    body->z += 0.01 * body->vz;
}

static void advance(struct body bodies[5]) {
    struct body body0 = bodies[0];
    struct body body1 = bodies[1];
    struct body body2 = bodies[2];
    struct body body3 = bodies[3];
    struct body body4 = bodies[4];
    interact(&body0, &body1);
    interact(&body0, &body2);
    interact(&body0, &body3);
    interact(&body0, &body4);
    move_body(&body0);
    interact(&body1, &body2);
    interact(&body1, &body3);
    interact(&body1, &body4);
    move_body(&body1);
    interact(&body2, &body3);
    interact(&body2, &body4);
    move_body(&body2);
    interact(&body3, &body4);
    move_body(&body3);
    move_body(&body4);
    bodies[0] = body0;
    bodies[1] = body1;
    bodies[2] = body2;
    bodies[3] = body3;
    bodies[4] = body4;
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
