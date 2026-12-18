#include "app_api.h"
#include "map.h"

#define POLL_MS 20u
#define HOLD_MS 600u
#define MAP_FRAME_MS 120u

static char *copy_text(char *out, const char *text)
{
    while (*text)
        *out++ = *text++;
    return out;
}

static char *distance_text(const app_api_t *api, char *out, uint32_t metres, bool miles)
{
    if (metres && metres < (miles ? 1610u : 1000u)) {
        out = copy_text(out, "Dist: <1");
    } else {
        out = copy_text(out, "~ ");
        /* One international mile is 201168/125 metres. */
        const uint32_t whole = miles ? (metres * 125u + 100584u) / 201168u
                                     : (metres + 500u) / 1000u;
        out = api->append_u32(out, whole);
    }
    return copy_text(out, miles ? " mi" : " km");
}

static char *bearing_text(const app_api_t *api, char *out, int32_t bearing)
{
    out = copy_text(out, "Bearing: ");
    if (bearing < 0)
        return copy_text(out, "--");
    return copy_text(api->append_u32(out, (uint32_t)bearing), " deg T");
}

static void map_text(const app_api_t *api, char *out, const struct grid_result *r, bool miles)
{
    out = distance_text(api, out, r->metres, miles);
    out = copy_text(out, "  ");
    *bearing_text(api, out, r->bearing) = '\0';
}

static void draw(const app_api_t *api, char loc[2][7], unsigned field,
                 unsigned cursor, bool miles)
{
    struct grid_point my, dx;
    api->display_clear();
    api->print_bold("GRID DISTANCE", 0, 127, 0);
    api->draw_line(api->fb, 4, 9, 123, 9, true);

    for (unsigned row = 0; row < 2; ++row) {
        char text[11];
        text[0] = row ? 'D' : 'M';
        text[1] = row ? 'X' : 'Y';
        text[2] = ':';
        text[3] = ' ';
        for (unsigned i = 0; i < 6; ++i)
            text[4 + i] = loc[row][i] ? loc[row][i] : '-';
        text[10] = '\0';
        api->print_bold(text, 8, 0, (uint8_t)(row + 2));
    }
    const int16_t x = (int16_t)(36 + cursor * 7);
    const int16_t y = (int16_t)(23 + field * 8);
    api->draw_line(api->fb, x, y, (int16_t)(x + 5), y, true);

    if (grid_decode(loc[0], &my) && grid_decode(loc[1], &dx)) {
        struct grid_result r;
        grid_measure(&my, &dx, &r);
        char line[19];
        *distance_text(api, line, r.metres, miles) = '\0';
        api->print_bold(line, 0, 127, 4);
        *bearing_text(api, line, r.bearing) = '\0';
        api->print_bold(line, 0, 127, 5);
    } else {
        api->print_bold("Enter 2/4/6 chars", 0, 127, 4);
        api->print_tiny("Grid centers / True bearing", 8, 41, false, true);
    }
    api->print_tiny("Hold: MENU map / F km-mi", 8, 50, false, true);
    api->blit_full();
}

static char next_char(char ch, unsigned pos, int direction)
{
    const char first = pos >= 2 && pos < 4 ? '0' : 'A';
    const char last = pos < 2 ? 'R' : pos < 4 ? '9' : 'X';
    if (direction > 0)
        return !ch || ch == last ? first : (char)(ch + 1);
    return !ch || ch == first ? last : (char)(ch - 1);
}

__attribute__((section(".text.entry"), used))
void app_main(const app_api_t *api)
{
    char loc[2][7];
    for (unsigned i = 0; i < 7; ++i) {
        loc[0][i] = '\0';
        loc[1][i] = '\0';
    }
    uint8_t cursor[2] = {0, 0};
    unsigned field = 0, repeat = 0;
    bool redraw = true, showing_map = false, miles = false;
    uint8_t held = APP_KEY_INVALID;
    unsigned frame = 0;
    uint32_t started = 0, last_frame = 0;
    struct grid_point map_my, map_dx;
    struct grid_result map_result;
    char summary[32];  /* 11 distance + 2 spaces + 18 bearing + NUL. */

    api->backlight_on();
    uint8_t previous = api->get_key();  /* Ignore the launch key until released. */
    for (;;) {
        if (redraw) {
            if (showing_map)
                map_draw(api, &map_my, &map_dx, frame, summary);
            else
                draw(api, loc, field, cursor[field], miles);
            redraw = false;
        }
        const uint8_t raw = api->get_key();
        const bool changed = raw != previous;
        const uint32_t now = api->ticks_ms();
        previous = raw;
        uint8_t key = changed ? raw : APP_KEY_INVALID;
        const int direction = showing_map ? 0 : api->nav_dir(raw);
        if (changed)
            repeat = direction ? 18u : 0u;
        else if (repeat && --repeat == 0) {
            key = raw;
            repeat = 5u;
        }

        if (held != APP_KEY_INVALID) {
            if ((raw == held || raw == APP_KEY_INVALID) && now - started >= HOLD_MS) {
                if (held == APP_KEY_F) {
                    miles = !miles;
                    if (showing_map)
                        map_text(api, summary, &map_result, miles);
                    redraw = true;
                } else if (grid_decode(loc[0], &map_my) && grid_decode(loc[1], &map_dx)) {
                    grid_measure(&map_my, &map_dx, &map_result);
                    map_text(api, summary, &map_result, miles);
                    showing_map = redraw = true;
                    frame = 0;
                    last_frame = now;
                }
                held = APP_KEY_INVALID;
            } else if (raw != held) {
                if (raw == APP_KEY_INVALID)
                    key = held;
                held = APP_KEY_INVALID;
            }
        }
        if (changed && (raw == APP_KEY_F || (!showing_map && raw == APP_KEY_MENU))) {
            held = raw;
            started = now;
            key = APP_KEY_INVALID;
        }
        if (key == APP_KEY_EXIT) {
            if (!showing_map)
                return;
            showing_map = false;
            redraw = true;
        } else if (!showing_map && key != APP_KEY_INVALID) {
            unsigned pos = cursor[field];
            char *s = loc[field];
            if (direction) {
                s[pos] = next_char(s[pos], pos, direction);
                redraw = true;
            } else if (key == APP_KEY_MENU && s[pos]) {
                cursor[field] = pos < 5 ? (uint8_t)(pos + 1) : 0;
                redraw = true;
            } else if (key == APP_KEY_F) {
                field ^= 1;
                redraw = true;
            } else if (key <= APP_KEY_9 && pos >= 2 && pos < 4) {
                s[pos] = (char)('0' + key);
                cursor[field] = (uint8_t)(pos + 1);
                redraw = true;
            } else if (key == APP_KEY_STAR) {
                if (!s[pos] && pos)
                    --pos;
                cursor[field] = (uint8_t)pos;
                for (; pos < 6; ++pos)
                    s[pos] = '\0';
                redraw = true;
            }
        }
        if (redraw)
            api->backlight_on();
        if (showing_map && now - last_frame >= MAP_FRAME_MS) {
            last_frame = now;
            ++frame;
            redraw = true;
        }
        api->backlight_update();
        api->delay_ms(POLL_MS);
    }
}
