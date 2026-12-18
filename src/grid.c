#include "grid.h"

#define HALF_ANGLE UINT32_C(0x80000000)
#define QUARTER_ANGLE INT32_C(0x40000000)
#define Q30_ONE INT32_C(1073741824)
#define CORDIC_INV_GAIN INT32_C(652032874)

/* round(atan(2^-i) * 2^32 / (2*pi)), independently generated. */
static const int32_t arc[] = {
    536870912, 316933406, 167458907, 85004756, 42667331, 21354465, 10679838,
    5340245, 2670163, 1335087, 667544, 333772, 166886, 83443,
    41722, 20861, 10430, 5215, 2608, 1304, 652,
    326, 163, 81, 41, 20, 10, 5,
};
#define ITERATIONS (sizeof(arc) / sizeof(arc[0]))

static int letter(char c)
{
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    return c - 'A';
}

bool grid_decode(const char *locator, struct grid_point *out)
{
    if (!locator || !out)
        return false;
    unsigned n = 0;
    while (n <= 6 && locator[n])
        ++n;
    if (n != 2 && n != 4 && n != 6)
        return false;

    const int a = letter(locator[0]), b = letter(locator[1]);
    if ((unsigned)a >= 18 || (unsigned)b >= 18)
        return false;
    int lon = a * 960 - 8640, lat = b * 480 - 4320;
    if (n == 2) {
        lon += 480;
        lat += 240;
    } else {
        const int c = locator[2] - '0', d = locator[3] - '0';
        if ((unsigned)c >= 10 || (unsigned)d >= 10)
            return false;
        lon += c * 96;
        lat += d * 48;
        if (n == 4) {
            lon += 48;
            lat += 24;
        } else {
            const int e = letter(locator[4]), f = letter(locator[5]);
            if ((unsigned)e >= 24 || (unsigned)f >= 24)
                return false;
            lon += e * 4 + 2;
            lat += f * 2 + 1;
        }
    }
    out->lat = lat;
    out->lon = lon;
    return true;
}

static int32_t qmul(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b + (INT64_C(1) << 29)) >> 30);
}

static void sincos_coord(int32_t units, int32_t *s, int32_t *c)
{
    /* 2^32 units per turn; convert 1/48-degree steps without division. */
    int32_t z = (int32_t)(uint32_t)(((int64_t)units * 1018066322 + 2048) >> 12);
    int32_t x = CORDIC_INV_GAIN, y = 0;
    if (z > QUARTER_ANGLE || z < -QUARTER_ANGLE) {
        z = (int32_t)((uint32_t)z + HALF_ANGLE);
        x = -x;
    }
    for (unsigned i = 0; i < ITERATIONS; ++i) {
        const int32_t t = x;
        if (z >= 0) {
            x -= y >> i;
            y += t >> i;
            z -= arc[i];
        } else {
            x += y >> i;
            y -= t >> i;
            z += arc[i];
        }
    }
    *s = y;
    *c = x;
}

/* Vectoring: input norm is at most Q30_ONE plus rounding noise. Even
 * with the 1.647 CORDIC gain, the signed 32-bit state has headroom. */
static uint32_t vector_angle(int32_t y, int32_t x, int32_t *norm)
{
    if (!y || !x) {
        if (norm)
            *norm = x < 0 ? -x : y < 0 ? -y : x + y;
        if (!y)
            return x < 0 ? HALF_ANGLE : 0;
        return y < 0 ? UINT32_C(0xc0000000) : QUARTER_ANGLE;
    }

    uint32_t z = 0;
    if (x < 0) {
        x = -x;
        y = -y;
        z = HALF_ANGLE;
    }
    for (unsigned i = 0; i < ITERATIONS; ++i) {
        const int32_t t = x;
        if (y >= 0) {
            x += y >> i;
            y -= t >> i;
            z += (uint32_t)arc[i];
        } else {
            x -= y >> i;
            y += t >> i;
            z -= (uint32_t)arc[i];
        }
    }
    if (norm)
        *norm = qmul(x, CORDIC_INV_GAIN);
    return z;
}

void grid_measure(const struct grid_point *my, const struct grid_point *dx,
                  struct grid_result *out)
{
    int32_t dl = dx->lon - my->lon;
    if (dl > 8640)
        dl -= 17280;
    else if (dl < -8640)
        dl += 17280;

    out->bearing = -1;
    if (!dl && my->lat == dx->lat) {
        out->metres = 0;
        return;
    }
    if ((dl == 8640 || dl == -8640) && my->lat == -dx->lat) {
        out->metres = 20015087;
        return;
    }

    int32_t s1, c1, s2, c2, sl, cl;
    sincos_coord(my->lat, &s1, &c1);
    sincos_coord(dx->lat, &s2, &c2);
    sincos_coord(dl, &sl, &cl);
    const int32_t projected = qmul(c2, cl);
    const int32_t east = qmul(c2, sl);
    const int32_t north = qmul(c1, s2) - qmul(s1, projected);
    const int32_t dot = qmul(s1, s2) + qmul(c1, projected);

    int32_t cross;
    const uint32_t az = vector_angle(east, north, &cross);
    uint32_t angle = vector_angle(cross, dot, 0);
    /* Very small positive angles may round to just below zero, and nearly
     * antipodal angles may round just past half a turn. Clamp by the dot sign. */
    if (angle > HALF_ANGLE)
        angle = dot < 0 ? HALF_ANGLE : 0;
    out->metres = (uint32_t)(((uint64_t)angle * 40030174 + HALF_ANGLE) >> 32);
    uint32_t degrees = (uint32_t)(((uint64_t)az * 360 + HALF_ANGLE) >> 32);
    out->bearing = (int32_t)(degrees == 360 ? 0 : degrees);
}
