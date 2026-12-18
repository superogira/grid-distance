#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "map.h"

void app_main(const app_api_t *api);

#define IDLE APP_KEY_INVALID
#define MENU APP_KEY_MENU
#define FLIP APP_KEY_F
#define ERASE APP_KEY_STAR
#define EXIT APP_KEY_EXIT
#define PLUS APP_KEY_UP
#define MINUS APP_KEY_DOWN

static uint8_t keys[350];
static uint8_t fb[7][128];
static char map_label[32];
static unsigned map_frames;
static bool asset_short, blank_map, check_animation, map_units_changed;
static const char *expected_map;
static uint32_t first_map_frame;
static const char test_summary[] = "Dist: <1 km  Bearing: 270 deg T";
static uint32_t elapsed;
static size_t count, next_key;
static bool reversed;
static char lcd[7][19];
static const char *const *expected;
static size_t seen;
static unsigned underline_x, underline_y;

static void raw(uint8_t key)
{
    assert(count < sizeof keys);
    keys[count++] = key;
}

static void tap(uint8_t key)
{
    raw(reversed && key == PLUS ? MINUS : reversed && key == MINUS ? PLUS : key);
    raw(IDLE);
}

static void locator(const char *text)
{
    for (unsigned i = 0; text[i]; ++i) {
        if (i >= 2 && i < 4) {
            tap((uint8_t)(text[i] - '0'));
        } else {
            const unsigned pos = (unsigned)(text[i] - 'A');
            const unsigned span = i < 2 ? 18 : 24;
            if (pos + 1 <= span - pos) {
                for (unsigned j = 0; j <= pos; ++j)
                    tap(PLUS);
            } else {
                for (unsigned j = pos; j < span; ++j)
                    tap(MINUS);
            }
            if (text[i + 1])
                tap(MENU);
        }
    }
}

static void clear(void)
{
    memset(lcd, 0, sizeof lcd);
    memset(fb, 0, sizeof fb);
    map_label[0] = '\0';
}

static void noop(void) {}

static uint16_t read_asset(uint16_t offset, void *out, uint16_t length)
{
    assert(offset == 0 && out == fb[1] && length == MAP_ASSET_SIZE);
    if (asset_short)
        length /= 2;
    memset(out, blank_map ? 0 : 0x80, length);
    return length;
}

static bool pixel(unsigned x, unsigned y)
{
    return (fb[(y + 8) / 8][x] & (1u << (y % 8))) != 0;
}

static void bold(const char *s, uint8_t start, uint8_t end, uint8_t row)
{
    assert(row < 7 && strlen(s) <= 18);
    assert(start + 7 * strlen(s) <= (end ? end + 1u : 128u));
    strcpy(lcd[row], s);
}

static void tiny(const char *s, uint8_t x, uint8_t y, bool status, bool fill)
{
    assert(!status && fill && x + 4 * strlen(s) <= 128 && y + 6 <= 56);
    if (y == 1) {
        assert(y + 6 <= 8 && strlen(s) < sizeof map_label);
        strcpy(map_label, s);
    }
}

static void line(app_fb_t fb, int16_t x, int16_t y, int16_t x2, int16_t y2, bool on)
{
    (void)fb;
    assert(on && x >= 0 && x2 >= x && x2 < 128 && y == y2 && y < 56);
    if (y > 9) {
        assert(x >= 36 && x <= 71 && (x - 36) % 7 == 0 && x2 == x + 5);
        assert(y == 23 || y == 31);
        underline_x = (unsigned)x;
        underline_y = (unsigned)y;
    }
}

static void blit(void)
{
    if (map_label[0]) {
        if (expected_map)
            assert(!strcmp(map_label, expected_map));
        if (check_animation) {
            if (!map_frames)
                first_map_frame = elapsed;
            const uint32_t age = elapsed - first_map_frame;
            const bool km = !strcmp(map_label, "~ 9 km  Bearing: 270 deg T");
            if (km && !map_units_changed) {
                assert(age % 120u != 0);  /* Refresh without waiting for animation. */
                map_units_changed = true;
            }
            assert(map_units_changed ? km : !strcmp(map_label, "~ 6 mi  Bearing: 270 deg T"));
            assert(fb[1][64] == 0x80 && fb[6][64] == 0x80);
            assert(pixel(0, 22) == (((age / 120u) & 4u) == 0));
        }
        ++map_frames;
        return;
    }
    assert(!strcmp(lcd[0], "GRID DISTANCE"));
    assert(!strncmp(lcd[2], "MY: ", 4) && strlen(lcd[2]) == 10);
    assert(!strncmp(lcd[3], "DX: ", 4) && strlen(lcd[3]) == 10);
    if (expected[seen] && !strcmp(lcd[4], expected[seen]) && !strcmp(lcd[5], expected[seen + 1]))
        seen += 2;
}

static void delay(uint32_t ms) { assert(ms == 20); elapsed += ms; }
static uint32_t ticks(void) { return elapsed; }

static void hold(uint8_t k, unsigned polls)
{
    for (unsigned i = 0; i < polls; ++i)
        raw(k);
    raw(IDLE);
}
static uint8_t key(void) { assert(next_key < count); return keys[next_key++]; }
static int8_t dir(uint8_t k)
{
    int d = k == PLUS ? 1 : k == MINUS ? -1 : 0;
    return (int8_t)(reversed ? -d : d);
}

static char *decimal(char *out, uint32_t n)
{
    int len = sprintf(out, "%u", n);
    return out + len;
}

static void run(const char *const *want)
{
    const app_api_t api = {
        .display_clear = clear, .print_bold = bold, .print_tiny = tiny,
        .draw_line = line, .blit_full = blit, .get_key = key, .nav_dir = dir,
        .backlight_on = noop, .backlight_update = noop, .delay_ms = delay,
        .append_u32 = decimal, .fb = fb, .ticks_ms = ticks, .asset_read = read_asset,
    };
    raw(EXIT);
    next_key = seen = map_frames = 0;
    map_units_changed = false;
    elapsed = UINT32_MAX - 300u;
    expected = want;
    app_main(&api);
    assert(next_key == count);
    if (want[seen])
        fprintf(stderr, "Missing frame: %s / %s; last: %s / %s\n",
                want[seen], want[seen + 1], lcd[4], lcd[5]);
    assert(!want[seen]);
    count = 0;
}

static void test_map_pixels(void)
{
    const app_api_t api = {
        .fb = fb, .display_clear = clear, .asset_read = read_asset,
        .print_bold = bold, .print_tiny = tiny, .blit_full = blit,
    };
    const struct grid_point west = {.lat = 0, .lon = -7540}; /* x=8 */
    const struct grid_point east = {.lat = 0, .lon = 7580};  /* x=120 */
    const struct grid_point polar = {.lat = 4319, .lon = -8638};
    const struct grid_point near = {.lat = 0, .lon = -7400}; /* x=9 */

    blank_map = true;
    map_draw(&api, &west, &east, 0, test_summary);
    assert(pixel(8, 23) && pixel(9, 24) && !pixel(9, 23));
    assert(pixel(120, 24) && pixel(121, 25) && !pixel(121, 24));
    assert(pixel(0, 24) && pixel(127, 24) && !pixel(64, 24));
    map_draw(&api, &west, &east, 1, test_summary);
    assert(!pixel(0, 24) && pixel(126, 24) && pixel(127, 24));
    map_draw(&api, &east, &west, 0, test_summary);
    assert(pixel(0, 24) && pixel(125, 24) && !pixel(64, 24));

    map_draw(&api, &polar, &polar, 0, test_summary);
    assert(!strcmp(map_label, test_summary) && pixel(0, 0) && pixel(126, 0) && pixel(0, 2));
    assert(!pixel(0, 47));
    for (unsigned i = 0; i < 128; ++i)
        assert(!fb[0][i]);  /* North-edge marker stays out of the header. */

    /* Even endpoints only one pixel apart retain a moving dot. */
    map_draw(&api, &west, &near, 4, test_summary);
    assert(pixel(8, 24) && !pixel(9, 24));
    map_draw(&api, &west, &near, 5, test_summary);
    assert(!pixel(8, 24) && pixel(9, 24));

    blank_map = false;
    map_draw(&api, &west, &east, 0, test_summary);
    assert(fb[1][64] == 0x80 && fb[6][64] == 0x80);
    assert(!pixel(6, 23) && pixel(0, 24));
    map_draw(&api, &west, &east, 4, test_summary);
    assert(!strcmp(map_label, test_summary));
    assert(pixel(6, 23) && pixel(0, 24));
    map_draw(&api, &polar, &polar, 4, test_summary);
    assert(!strcmp(map_label, test_summary) && !pixel(0, 0));
    asset_short = true;
    map_draw(&api, &west, &east, 0, test_summary);
    assert(!strcmp(lcd[3], "Map unavailable") && !pixel(64, 7));
    asset_short = false;
}

int main(void)
{
    test_map_pixels();
    /* A held launch MENU cannot skip the first position. Both fields start blank. */
    raw(MENU); raw(MENU); raw(IDLE);
    tap(MENU); hold(MENU, 34); tap(APP_KEY_0); tap(APP_KEY_PTT);
    run((const char *const[]){"Enter 2/4/6 chars", "", NULL});
    assert(!strcmp(lcd[2], "MY: ------") && !strcmp(lcd[3], "DX: ------"));
    assert(underline_x == 36 && underline_y == 23 && map_frames == 0);

    raw(IDLE); locator("AJ00AA"); tap(FLIP); locator("RJ90XA");
    hold(FLIP, 60); hold(MENU, 34); tap(FLIP); tap(ERASE);
    hold(FLIP, 48); tap(EXIT);
    check_animation = true;
    run((const char *const[]){"~ 9 km", "Bearing: 270 deg T", "~ 6 mi", "Bearing: 270 deg T",
                            "~ 9 km", "Bearing: 270 deg T", NULL});
    check_animation = false;
    assert(!strcmp(lcd[2], "MY: AJ00AA") && !strcmp(lcd[3], "DX: RJ90XA"));
    assert(underline_x == 71 && underline_y == 31 && map_frames == 11 && map_units_changed);

    reversed = true;
    raw(IDLE); locator("OK"); tap(FLIP); locator("OK");
    tap(MENU); tap(APP_KEY_0); tap(ERASE); tap(FLIP);
    run((const char *const[]){"~ 0 km", "Bearing: --", "Enter 2/4/6 chars", "",
                            "~ 0 km", "Bearing: --", NULL});
    assert(!strcmp(lcd[2], "MY: OK----") && !strcmp(lcd[3], "DX: OK----"));
    assert(underline_x == 43 && underline_y == 23);

    raw(IDLE); locator("JJ00"); tap(FLIP); locator("AI09");
    hold(MENU, 34); tap(EXIT);
    expected_map = "~ 20015 km  Bearing: --";
    run((const char *const[]){"~ 20015 km", "Bearing: --", NULL});
    assert(map_frames == 1);
    expected_map = NULL;

    raw(IDLE); locator("AR09AX"); tap(FLIP); locator("AR09BX");
    hold(FLIP, 30);  /* Threshold reached on the release sample. */
    hold(MENU, 34); tap(EXIT);
    expected_map = "Dist: <1 mi  Bearing: 90 deg T";
    run((const char *const[]){"Dist: <1 km", "Bearing: 90 deg T",
                            "Dist: <1 mi", "Bearing: 90 deg T", NULL});
    assert(underline_y == 31 && map_frames == 1);
    expected_map = NULL;

    puts("UI: entry, redraw, reverse navigation, deletion, distance, bearing, and exit passed");
    return 0;
}
