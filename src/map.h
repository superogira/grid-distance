#ifndef GRID_DISTANCE_MAP_H
#define GRID_DISTANCE_MAP_H

#include "app_api.h"
#include "grid.h"

#define MAP_WIDTH 128
#define MAP_HEIGHT 48
#define MAP_ASSET_SIZE (MAP_WIDTH * MAP_HEIGHT / 8)

void map_draw(const app_api_t *api, const struct grid_point *my,
              const struct grid_point *dx, unsigned frame, const char *summary);

#endif
