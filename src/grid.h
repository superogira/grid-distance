#ifndef GRID_DISTANCE_GRID_H
#define GRID_DISTANCE_GRID_H

#include <stdbool.h>
#include <stdint.h>

/* Coordinates are signed 1/48-degree units: exact for 2/4/6-char centers. */
struct grid_point {
    int32_t lat;
    int32_t lon;
};

struct grid_result {
    uint32_t metres;
    int32_t bearing;  /* 0..359 degrees true, or -1 if undefined. */
};

bool grid_decode(const char *locator, struct grid_point *out);
void grid_measure(const struct grid_point *my, const struct grid_point *dx,
                  struct grid_result *out);

#endif
