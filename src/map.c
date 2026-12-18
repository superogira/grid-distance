#include "map.h"

#define MAP_TOP 8

static void pixel(app_fb_t fb, int x, int y, bool on)
{
    if ((unsigned)y >= MAP_HEIGHT)
        return;
    /* Longitude wraps; latitude clips. The width is a power of two. */
    const unsigned col = (unsigned)x & (MAP_WIDTH - 1u);
    const unsigned row = (unsigned)y + MAP_TOP;
    const uint8_t mask = (uint8_t)(1u << (row & 7u));
    if (on)
        fb[row >> 3][col] |= mask;
    else
        fb[row >> 3][col] &= (uint8_t)~mask;
}

static void connector(app_fb_t fb, int x, int y, int dx, int dy, unsigned frame)
{
    /* Unwrap the destination to its nearest copy, then wrap each pixel. */
    int delta = dx - x;
    if (delta > MAP_WIDTH / 2)
        dx -= MAP_WIDTH;
    else if (delta < -MAP_WIDTH / 2)
        dx += MAP_WIDTH;
    const int sx = x < dx ? 1 : -1, sy = y < dy ? 1 : -1;
    const int w = (dx - x) * sx, h = (y - dy) * sy;
    int err = w + h;
    /* Advancing the phase moves the dashes in the MY-to-DX direction. */
    unsigned dash = 0u - frame;
    const bool adjacent = w <= 1 && h >= -1;
    for (;;) {
        if (adjacent ? !(dash & 1u) : (dash & 3u) < 2u)
            pixel(fb, x, y, true);
        ++dash;
        if (x == dx && y == dy)
            break;
        const int twice = 2 * err;
        if (twice >= h) {
            err += h;
            x += sx;
        }
        if (twice <= w) {
            err += w;
            y += sy;
        }
    }
}

static void halo(app_fb_t fb, int x, int y)
{
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            pixel(fb, x + dx, y + dy, false);
}

void map_draw(const app_api_t *api, const struct grid_point *my,
              const struct grid_point *dx, unsigned frame)
{
    api->display_clear();
    if (api->asset_read(0, api->fb[1], MAP_ASSET_SIZE) != MAP_ASSET_SIZE) {
        api->display_clear();
        api->print_bold("WORLD MAP", 0, 127, 0);
        api->print_bold("Map unavailable", 0, 127, 3);
        api->blit_full();
        return;
    }

    /* Match the offline bitmap's projection, 48 coordinate units per degree. */
    const int x1 = (unsigned)(my->lon + 8640) / 135u, y1 = (unsigned)(4320 - my->lat) / 180u;
    const int x2 = (unsigned)(dx->lon + 8640) / 135u, y2 = (unsigned)(4320 - dx->lat) / 180u;
    const bool overlap = x1 == x2 && y1 == y2;
    api->print_tiny(overlap ? "WORLD  MY/DX overlap  EXIT" : "WORLD  +MY  xDX  EXIT", 4, 1, false, true);
    const bool markers = !(frame & 4u);
    if (markers) {
        halo(api->fb, x1, y1);
        if (!overlap)
            halo(api->fb, x2, y2);
    }
    if (!overlap)
        connector(api->fb, x1, y1, x2, y2, frame);
    if (markers && overlap) {
        /* A diamond and center dot stand for both locators at one pixel. */
        for (int i = -2; i <= 2; ++i) {
            const int j = 2 - (i < 0 ? -i : i);
            pixel(api->fb, x1 + i, y1 - j, true);
            pixel(api->fb, x1 + i, y1 + j, true);
        }
        pixel(api->fb, x1, y1, true);
    } else if (markers) {
        for (int i = -1; i <= 1; ++i) {
            pixel(api->fb, x1 + i, y1, true);
            pixel(api->fb, x1, y1 + i, true);
            pixel(api->fb, x2 + i, y2 + i, true);
            pixel(api->fb, x2 + i, y2 - i, true);
        }
    }
    api->blit_full();
}
