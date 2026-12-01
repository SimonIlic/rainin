#include "draw.h"
#include "icon_anim.h"

/* Sizes and fonts ---------------------------------------------------------- */

// Ring metrics follow Halcyon: a ring of BEZEL pixels, then a black stroke of
// STROKE pixels, then the card
#if defined(PBL_PLATFORM_EMERY) || defined(PBL_PLATFORM_GABBRO)
#define BEZEL 20
#define SUN_RADIUS 8
#define SUN_INSET 10
#elif defined(PBL_PLATFORM_CHALK)
#define BEZEL 16
#define SUN_RADIUS 6
#define SUN_INSET 10
#else
#define BEZEL 16
#define SUN_RADIUS 7
#define SUN_INSET 8
#endif
#define STROKE 3
#define EDGE (BEZEL + STROKE)

// Pip lengths as in Halcyon
#ifdef PBL_ROUND
#define PIP_LENGTH 3
#define MAIN_PIP_LENGTH 4
#else
#define PIP_LENGTH 4
#define MAIN_PIP_LENGTH 5
#endif

#if PBL_DISPLAY_WIDTH >= 200
#define FONT_LABEL FONT_KEY_GOTHIC_24_BOLD
#define FONT_NUMBER FONT_KEY_LECO_38_BOLD_NUMBERS
#define FONT_WORD FONT_KEY_GOTHIC_28_BOLD
#define FONT_UNIT FONT_KEY_GOTHIC_24_BOLD
#define FONT_FOOTER FONT_KEY_GOTHIC_18_BOLD
#define FONT_FOOTER_NARROW FONT_KEY_GOTHIC_18
#define LABEL_HEIGHT 26
#define BIG_HEIGHT 42
#define FOOTER_HEIGHT 22
#else
#define FONT_LABEL FONT_KEY_GOTHIC_18_BOLD
#define FONT_NUMBER FONT_KEY_LECO_32_BOLD_NUMBERS
#define FONT_WORD FONT_KEY_GOTHIC_28_BOLD
#define FONT_UNIT FONT_KEY_GOTHIC_18_BOLD
#define FONT_FOOTER FONT_KEY_GOTHIC_14_BOLD
#define FONT_FOOTER_NARROW FONT_KEY_GOTHIC_14
#define LABEL_HEIGHT 20
#define BIG_HEIGHT 36
#define FOOTER_HEIGHT 18
#endif

#define ICON_SIZE 50
#define ICON_GAP 2
#define PIP_WIDTH 3

// Black lines across the ring at the ends of each block of rain (where a
// shower starts, stops or changes intensity)
#define CAP_WIDTH 2

// Time is laid out like a 12-hour clock face. On rectangular screens each
// side is a ruler covering 3 hours (like Halcyon), with 12 o'clock at the top
// center, so the top-left corner is 10:30.
#define MINUTES_PER_DIAL (12 * 60)
#define MINUTES_PER_SIDE (MINUTES_PER_DIAL / 4)
#define DIAL_SHIFT (MINUTES_PER_SIDE / 2)
#define SLOT_MINUTES (RAIN_SLOT_SECONDS / 60)

/* Themes ------------------------------------------------------------------- */

typedef struct {
    const char *name;
    GColor bezel;        // dry parts of the ring
    GColor stroke;       // lines around the ring and the rain blocks
    GColor rain[3];      // light, medium, heavy
    GColor card;
    GColor label;
    GColor number;
    GColor footer;
    GColor pip_main;
    GColor pip_minor;
    GColor sun;          // the "now" marker
    GColor icon_stroke;
    GColor icon_fill;    // clouds
    GColor icon_sun;     // the sun's body
    GColor icon_drops;
} Theme;

#ifdef PBL_COLOR
#define RAIN_BLUES { GColorVividCerulean, GColorBlueMoon, GColorDukeBlue }
static const Theme s_themes[] = {
    // Orange ring, white card, blue text; icons stay black and white apart
    // from blue raindrops
    { "LIGHT", GColorChromeYellow, GColorBlack, RAIN_BLUES,
      GColorWhite, GColorDukeBlue, GColorBlack, GColorCobaltBlue,
      GColorBlack, GColorLightGray, GColorYellow,
      GColorBlack, GColorWhite, GColorWhite, GColorBlueMoon },
    // Navy card with white text and colored icons
    { "DARK", GColorDarkGray, GColorBlack, RAIN_BLUES,
      GColorOxfordBlue, GColorWhite, GColorWhite, GColorBabyBlueEyes,
      GColorLightGray, GColorDarkGray, GColorYellow,
      GColorWhite, GColorCobaltBlue, GColorYellow, GColorPictonBlue },
};
#else
// Black and white: a white ring, with rain dithered in ever darker greys
static const Theme s_themes[] = {
    { "LIGHT", GColorWhite, GColorBlack, { GColorBlack, GColorBlack, GColorBlack },
      GColorWhite, GColorBlack, GColorBlack, GColorBlack,
      GColorBlack, GColorLightGray, GColorWhite,
      GColorBlack, GColorWhite, GColorWhite, GColorBlack },
};
#endif

#define NUM_THEMES ((int)(sizeof(s_themes) / sizeof(s_themes[0])))

static const Theme *s_theme = &s_themes[0];

/* Icons -------------------------------------------------------------------- */

static GDrawCommandImage *s_icon_sunny;
static GDrawCommandImage *s_icon_moon;
static GDrawCommandImage *s_icon_light_rain;
static GDrawCommandImage *s_icon_heavy_rain;
static GDrawCommandImage *s_icon_generic;

// The Pebble SDK weather icons are black outlines on white. Recolor them to
// the theme: the sun's (or moon's) body, clouds and raindrops each get their
// own color.
// Raindrops are the open paths below the cloud.
static bool recolor_command(GDrawCommand *command, uint32_t index, void *context) {
    bool is_sun = (bool)context;
    bool open = gdraw_command_get_path_open(command);
    if (!open) {
        gdraw_command_set_fill_color(command, is_sun ? s_theme->icon_sun : s_theme->icon_fill);
    }
    bool is_drop = !is_sun && open && gdraw_command_get_num_points(command) > 0
        && gdraw_command_get_point(command, 0).y > 28;
    gdraw_command_set_stroke_color(command, is_drop ? s_theme->icon_drops : s_theme->icon_stroke);
    return true;
}

static void recolor_icon(GDrawCommandImage *icon, bool is_sun) {
    gdraw_command_list_iterate(gdraw_command_image_get_command_list(icon),
        recolor_command, (void *)is_sun);
}

static void recolor_icons(void) {
    recolor_icon(s_icon_sunny, true);
    recolor_icon(s_icon_moon, true);
    recolor_icon(s_icon_light_rain, false);
    recolor_icon(s_icon_heavy_rain, false);
    recolor_icon(s_icon_generic, false);
}

void draw_init(void) {
    s_icon_sunny = gdraw_command_image_create_with_resource(RESOURCE_ID_ICON_SUNNY);
    s_icon_moon = gdraw_command_image_create_with_resource(RESOURCE_ID_ICON_MOON);
    s_icon_light_rain = gdraw_command_image_create_with_resource(RESOURCE_ID_ICON_LIGHT_RAIN);
    s_icon_heavy_rain = gdraw_command_image_create_with_resource(RESOURCE_ID_ICON_HEAVY_RAIN);
    s_icon_generic = gdraw_command_image_create_with_resource(RESOURCE_ID_ICON_GENERIC);
    recolor_icons();
}

void draw_deinit(void) {
    gdraw_command_image_destroy(s_icon_sunny);
    gdraw_command_image_destroy(s_icon_moon);
    gdraw_command_image_destroy(s_icon_light_rain);
    gdraw_command_image_destroy(s_icon_heavy_rain);
    gdraw_command_image_destroy(s_icon_generic);
}

int draw_theme_count(void) {
    return NUM_THEMES;
}

void draw_set_theme(int index) {
    if (index < 0 || index >= NUM_THEMES) index = 0;
    s_theme = &s_themes[index];
    recolor_icons();
}

/* Time helpers ------------------------------------------------------------- */

void draw_format_time(char *buffer, size_t size, time_t t, char *am_pm, size_t am_pm_size) {
    struct tm *tm = localtime(&t);
    if (clock_is_24h_style()) {
        strftime(buffer, size, "%H:%M", tm);
        if (am_pm) am_pm[0] = '\0';
    } else {
        int hour = tm->tm_hour % 12;
        snprintf(buffer, size, "%d:%02d", hour == 0 ? 12 : hour, tm->tm_min);
        if (am_pm) snprintf(am_pm, am_pm_size, "%s", tm->tm_hour < 12 ? "AM" : "PM");
    }
}

// Minute on the 12-hour dial (0 = 12 o'clock) for a point in time
static int dial_minute(time_t t) {
    struct tm *tm = localtime(&t);
    return (tm->tm_hour % 12) * 60 + tm->tm_min;
}

/* Rain fills --------------------------------------------------------------- */

#ifdef PBL_RECT
#ifdef PBL_COLOR
static void fill_rain_rect(GContext *ctx, GRect rect, RainLevel level) {
    graphics_context_set_fill_color(ctx, s_theme->rain[level - 1]);
    graphics_fill_rect(ctx, rect, 0, GCornerNone);
}
#else
// Black and white: dither black over the white ring; the heavier the rain,
// the darker the grey (25%, 50% and 75% black). The pattern uses screen
// coordinates so neighbouring blocks line up.
static bool dither_on(RainLevel level, int x, int y) {
    switch (level) {
        case RAIN_LIGHT: return (x % 2 == 0) && (y % 2 == 0);
        case RAIN_MODERATE: return ((x + y) % 2) == 0;
        default: return !((x % 2 == 1) && (y % 2 == 1));
    }
}

static void fill_rain_rect(GContext *ctx, GRect rect, RainLevel level) {
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_rect(ctx, rect, 0, GCornerNone);
    graphics_context_set_stroke_color(ctx, GColorBlack);
    for (int y = rect.origin.y; y < rect.origin.y + rect.size.h; y++) {
        for (int x = rect.origin.x; x < rect.origin.x + rect.size.w; x++) {
            if (dither_on(level, x, y)) graphics_draw_pixel(ctx, GPoint(x, y));
        }
    }
}
#endif
#endif

/* Ring: rectangular screens ------------------------------------------------ */

#ifdef PBL_RECT

// The geometry below is ported from Halcyon (MIT license, by freakified).
// Positions along each side are measured on the "pip rect", the edge of the
// card, so blocks on the ring, pips on the card and the sun all line up
// perpendicular to each other.
//
// The corner squares of the ring sit outside the rulers. Each one belongs to
// the side that starts there (going clockwise), so the edge for a corner's
// minute is where the previous side meets the square: in line with the card's
// outline, as if that outline ran on to the edge of the screen.

// Halcyon has a pip per hour of its 24-hour dial; ours is a 12-hour dial, so
// 12 pips. With 12 o'clock at the top center the corners fall on half hours
// (10:30, 1:30, ...), so each side gets 3 straight pips and no corner pip.
#define NUM_PIPS 12
#define CORNER_PIP_LENGTH 5
#define CORNER_PIP_SPREAD 2

static GRect pip_rect(GRect bounds) {
    return GRect(EDGE, EDGE, bounds.size.w - 2 * EDGE - 1, bounds.size.h - 2 * EDGE - 1);
}

// Dial minute -> minutes from the top-left corner, going clockwise
static int shift_minute(int minute) {
    return (minute + DIAL_SHIFT) % MINUTES_PER_DIAL;
}

// Coordinate along a side (x for top/bottom, y for left/right) for a minute
// into that side. Sides are numbered clockwise from the top-left corner.
static int get_along_coord(int side, int side_minute, GRect p) {
    switch (side) {
        case 0: return p.origin.x + side_minute * p.size.w / MINUTES_PER_SIDE;
        case 1: return p.origin.y + side_minute * p.size.h / MINUTES_PER_SIDE;
        case 2: return p.origin.x + p.size.w - side_minute * p.size.w / MINUTES_PER_SIDE;
        default: return p.origin.y + p.size.h - side_minute * p.size.h / MINUTES_PER_SIDE;
    }
}

// Point on a track rect for a shifted minute. Exactly on a corner minute this
// is the track's corner; otherwise it's directly across from the matching
// spot on the pip rect.
static GPoint get_track_position(int shifted, GRect track, GRect p) {
    int side = shifted / MINUTES_PER_SIDE;
    int side_minute = shifted % MINUTES_PER_SIDE;
    int x0 = track.origin.x;
    int y0 = track.origin.y;
    int x1 = x0 + track.size.w;
    int y1 = y0 + track.size.h;

    if (side_minute == 0) {
        switch (side) {
            case 0: return GPoint(x0, y0);
            case 1: return GPoint(x1, y0);
            case 2: return GPoint(x1, y1);
            default: return GPoint(x0, y1);
        }
    }

    int along = get_along_coord(side, side_minute, p);
    switch (side) {
        case 0: return GPoint(along, y0);
        case 1: return GPoint(x1, along);
        case 2: return GPoint(along, y1);
        default: return GPoint(x0, along);
    }
}

// The ring band of a side between two along-coordinates (in either order)
static GRect band_rect(int side, int from, int to, GRect bounds) {
    int lo = from < to ? from : to;
    int len = (from < to ? to : from) - lo;
    switch (side) {
        case 0: return GRect(lo, 0, len, BEZEL);
        case 1: return GRect(bounds.size.w - BEZEL, lo, BEZEL, len);
        case 2: return GRect(lo, bounds.size.h - BEZEL, len, BEZEL);
        default: return GRect(0, lo, BEZEL, len);
    }
}

// Where a side's band ends, short of the corner square that belongs to the
// next side: the near edge of the card's outline there
static int side_end_coord(int side, GRect bounds) {
    switch (side) {
        case 0: return bounds.size.w - EDGE;
        case 1: return bounds.size.h - EDGE;
        default: return EDGE;
    }
}

// Halcyon's fill_ring_span: fills the ring between two shifted minutes,
// start < end <= MINUTES_PER_DIAL. A span that starts on a corner fills the
// corner square; one that ends on a corner stops in front of it, unless it
// `continues` past the end of the dial.
static void fill_rain_span(GContext *ctx, int start, int end, bool continues, RainLevel level,
        GRect bounds) {
    GRect p = pip_rect(bounds);
    int w = bounds.size.w;
    int h = bounds.size.h;
    for (int side = 0; side < 4; side++) {
        int side_start = side * MINUTES_PER_SIDE;
        int a = (start > side_start ? start : side_start) - side_start;
        int b = (end < side_start + MINUTES_PER_SIDE ? end : side_start + MINUTES_PER_SIDE)
            - side_start;
        if (a >= b) continue;

        // Edges of the screen at the start/end of each side
        int start_edge = (side == 0 || side == 1) ? 0 : (side == 2 ? w : h);
        int end_edge = (side == 0) ? w : (side == 1 ? h : 0);
        bool passes_corner = end > side_start + MINUTES_PER_SIDE || continues;
        int from = (a == 0) ? start_edge : get_along_coord(side, a, p);
        int to = (b < MINUTES_PER_SIDE) ? get_along_coord(side, b, p)
            : passes_corner ? end_edge : side_end_coord(side, bounds);
        fill_rain_rect(ctx, band_rect(side, from, to, bounds), level);
    }
}

// Black line across the ring where a block starts or ends. On a corner the
// line continues the card's outline across the end of the previous side.
static void draw_boundary(GContext *ctx, int shifted, GRect bounds) {
    int side = shifted / MINUTES_PER_SIDE;
    int side_minute = shifted % MINUTES_PER_SIDE;
    int from;
    int to;
    if (side_minute != 0) {
        from = get_along_coord(side, side_minute, pip_rect(bounds)) - CAP_WIDTH / 2;
        to = from + CAP_WIDTH;
    } else {
        side = (side + 3) % 4;
        from = side_end_coord(side, bounds);
        to = (side < 2) ? from + STROKE : from - STROKE;
    }
    graphics_context_set_fill_color(ctx, s_theme->stroke);
    graphics_fill_rect(ctx, band_rect(side, from, to, bounds), 0, GCornerNone);
}

static void draw_ring_base(GContext *ctx, GRect bounds) {
    int w = bounds.size.w;
    int h = bounds.size.h;
    graphics_context_set_fill_color(ctx, s_theme->stroke);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);
    graphics_context_set_fill_color(ctx, s_theme->bezel);
    graphics_fill_rect(ctx, GRect(0, 0, w, BEZEL), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(0, h - BEZEL, w, BEZEL), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(0, 0, BEZEL, h), 0, GCornerNone);
    graphics_fill_rect(ctx, GRect(w - BEZEL, 0, BEZEL, h), 0, GCornerNone);
}

// A block of `slots` 5-minute slots of the same intensity from a dial minute
static void draw_rain_block(GContext *ctx, int minute, int slots, RainLevel level, GRect bounds) {
    int start = shift_minute(minute);
    int end = start + slots * SLOT_MINUTES;
    if (end <= MINUTES_PER_DIAL) {
        fill_rain_span(ctx, start, end, false, level, bounds);
    } else {
        fill_rain_span(ctx, start, MINUTES_PER_DIAL, true, level, bounds);
        fill_rain_span(ctx, 0, end - MINUTES_PER_DIAL, false, level, bounds);
    }
    draw_boundary(ctx, start, bounds);
    draw_boundary(ctx, end % MINUTES_PER_DIAL, bounds);
}

static void draw_notch(GContext *ctx, int minute, GRect bounds) {
    draw_boundary(ctx, shift_minute(minute), bounds);
}

static GPoint sun_position(int minute, GRect bounds) {
    GRect track = GRect(SUN_INSET, SUN_INSET,
        bounds.size.w - SUN_INSET * 2, bounds.size.h - SUN_INSET * 2);
    return get_track_position(shift_minute(minute), track, pip_rect(bounds));
}

static GRect card_rect(GRect bounds) {
    return grect_inset(bounds, GEdgeInsets(EDGE));
}

static void draw_card(GContext *ctx, GRect bounds) {
    graphics_context_set_fill_color(ctx, s_theme->card);
    graphics_fill_rect(ctx, card_rect(bounds), 0, GCornerNone);
}

// A small 45 degree bar pointing out of a corner of the card, drawn row by
// row (paths this small rasterize unevenly). As seen from the top-left:
//   ###..
//   ####.
//   #####
//   .###.
//   ..#..
static void draw_corner_pip(GContext *ctx, int side, GRect card) {
    int max_x = card.size.w - 1;
    int max_y = card.size.h - 1;
    int cx = (side == 0 || side == 3) ? 0 : max_x;
    int cy = (side == 0 || side == 1) ? 0 : max_y;
    int dx = (cx == 0) ? 1 : -1;
    int dy = (cy == 0) ? 1 : -1;
    int cap_sum = 2 * (CORNER_PIP_LENGTH - 1) - CORNER_PIP_SPREAD;
    for (int y = 0; y < CORNER_PIP_LENGTH; y++) {
        int x0 = (y > CORNER_PIP_SPREAD) ? y - CORNER_PIP_SPREAD : 0;
        int x1 = (y + CORNER_PIP_SPREAD < cap_sum - y) ? y + CORNER_PIP_SPREAD : cap_sum - y;
        int row_x = (dx > 0) ? cx + x0 : cx - x1;
        int row_y = cy + dy * y;
        graphics_fill_rect(ctx, GRect(card.origin.x + row_x, card.origin.y + row_y, x1 - x0 + 1, 1),
            0, GCornerNone);
    }
}

// A pip for every hour along the inside of the card, long main ones at 12, 3,
// 6 and 9. Pips are filled rather than stroked so that grays work on
// black-and-white watches (as in Halcyon).
static void draw_pips(GContext *ctx, GRect bounds) {
    GRect card = card_rect(bounds);
    GRect p = GRect(0, 0, card.size.w - 1, card.size.h - 1);
    for (int hour = 0; hour < NUM_PIPS; hour++) {
        bool main_pip = (hour % 3 == 0);
        graphics_context_set_fill_color(ctx, main_pip ? s_theme->pip_main : s_theme->pip_minor);

        int shifted = shift_minute(hour * 60);
        int side = shifted / MINUTES_PER_SIDE;
        int side_minute = shifted % MINUTES_PER_SIDE;
        if (side_minute == 0) {
            // Only if an hour ever lands on a corner
            draw_corner_pip(ctx, side, card);
            continue;
        }

        int len = main_pip ? MAIN_PIP_LENGTH : PIP_LENGTH;
        int along = get_along_coord(side, side_minute, p) - PIP_WIDTH / 2;
        GRect pip;
        switch (side) {
            case 0: pip = GRect(along, 0, PIP_WIDTH, len); break;
            case 1: pip = GRect(card.size.w - len, along, len, PIP_WIDTH); break;
            case 2: pip = GRect(along, card.size.h - len, PIP_WIDTH, len); break;
            default: pip = GRect(0, along, len, PIP_WIDTH); break;
        }
        pip.origin.x += card.origin.x;
        pip.origin.y += card.origin.y;
        graphics_fill_rect(ctx, pip, 0, GCornerNone);
    }
}

#else /* Ring: round screens ---------------------------------------------- */

// Also following Halcyon: the ring is drawn on bounds expanded by a couple of
// pixels to avoid antialiasing artifacts at the screen edge
#define EXPANSION 2
#define NUM_PIPS 12
#if defined(PBL_PLATFORM_GABBRO)
#define ARC_STROKE (TRIG_MAX_ANGLE / 270)
#else
#define ARC_STROKE (TRIG_MAX_ANGLE / 180)
#endif

static int32_t dial_angle(int minute) {
    return TRIG_MAX_ANGLE * minute / MINUTES_PER_DIAL;
}

static void fill_ring_arc(GContext *ctx, GRect bounds, GColor color, int32_t from, int32_t to) {
    graphics_context_set_fill_color(ctx, color);
    graphics_fill_radial(ctx, grect_inset(bounds, GEdgeInsets(-EXPANSION)),
        GOvalScaleModeFitCircle, BEZEL + EXPANSION, from, to);
}

static void draw_ring_base(GContext *ctx, GRect bounds) {
    graphics_context_set_fill_color(ctx, s_theme->stroke);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);
    fill_ring_arc(ctx, bounds, s_theme->bezel, 0, TRIG_MAX_ANGLE);
}

// Like Halcyon's sunrise and sunset arcs: a black arc slightly wider than
// the block, then the block on top
static void draw_rain_block(GContext *ctx, int minute, int slots, RainLevel level, GRect bounds) {
    int32_t from = dial_angle(minute);
    int32_t to = dial_angle(minute + slots * SLOT_MINUTES);
    fill_ring_arc(ctx, bounds, s_theme->stroke, from - ARC_STROKE, to + ARC_STROKE);
    fill_ring_arc(ctx, bounds, s_theme->rain[level - 1], from, to);
}

static void draw_notch(GContext *ctx, int minute, GRect bounds) {
    int32_t angle = dial_angle(minute);
    fill_ring_arc(ctx, bounds, s_theme->stroke, angle - ARC_STROKE / 2, angle + ARC_STROKE / 2);
}

static GPoint sun_position(int minute, GRect bounds) {
    GRect track = grect_inset(bounds, GEdgeInsets(SUN_INSET));
    return gpoint_from_polar(track, GOvalScaleModeFitCircle, dial_angle(minute));
}

static GRect card_rect(GRect bounds) {
    return grect_inset(bounds, GEdgeInsets(EDGE));
}

static void draw_card(GContext *ctx, GRect bounds) {
    GRect card = card_rect(bounds);
    graphics_context_set_fill_color(ctx, s_theme->card);
    graphics_fill_radial(ctx, card, GOvalScaleModeFitCircle, card.size.w / 2, 0, TRIG_MAX_ANGLE);
}

// A pip for every hour, longer at 12, 3, 6 and 9 (Halcyon has 24 for its
// 24-hour dial, every third one longer)
static void draw_pips(GContext *ctx, GRect bounds) {
    GRect card = card_rect(bounds);
    graphics_context_set_stroke_width(ctx, PIP_WIDTH);
    for (int i = 0; i < NUM_PIPS; i++) {
        bool main_pip = (i % 3 == 0);
        int len = main_pip ? MAIN_PIP_LENGTH : PIP_LENGTH;
        graphics_context_set_stroke_color(ctx, main_pip ? s_theme->pip_main : s_theme->pip_minor);
        int32_t angle = i * TRIG_MAX_ANGLE / NUM_PIPS;
        GPoint start = gpoint_from_polar(card, GOvalScaleModeFitCircle, angle);
        GPoint end = start;
        end.x -= len * sin_lookup(angle) / TRIG_MAX_RATIO;
        end.y += len * cos_lookup(angle) / TRIG_MAX_RATIO;
        graphics_draw_line(ctx, start, end);
    }
}

#endif

static void draw_ring(GContext *ctx, GRect bounds, const DrawState *state) {
    draw_ring_base(ctx, bounds);

    time_t now_slot = state->now - state->now % RAIN_SLOT_SECONDS;
    if (state->summary.state != RAIN_STATE_NO_DATA) {
        // One lap of the dial: the next 12 hours, starting with the current
        // slot, grouped into blocks of equal intensity
        int run_start = 0;
        RainLevel run_level = RAIN_NONE;
        for (int i = 0; i <= RAIN_NUM_SLOTS; i++) {
            RainLevel level = (i < RAIN_NUM_SLOTS)
                ? rain_level_for(rain_value_at(now_slot + i * RAIN_SLOT_SECONDS))
                : RAIN_NONE;
            if (i > 0 && level == run_level) continue;
            if (run_level != RAIN_NONE) {
                draw_rain_block(ctx, dial_minute(now_slot + run_start * RAIN_SLOT_SECONDS),
                    i - run_start, run_level, bounds);
            }
            run_start = i;
            run_level = level;
        }
    }

    // Mark where the 12 hours start (and end), then cue the sun, filled and
    // outlined like Halcyon's
    int now_minute = dial_minute(state->now);
    draw_notch(ctx, now_minute, bounds);
    GPoint sun = sun_position(now_minute, bounds);
    graphics_context_set_fill_color(ctx, s_theme->sun);
    graphics_context_set_stroke_color(ctx, s_theme->stroke);
    graphics_context_set_stroke_width(ctx, STROKE);
    graphics_fill_circle(ctx, sun, SUN_RADIUS);
    graphics_draw_circle(ctx, sun, SUN_RADIUS);
}

/* Card contents ------------------------------------------------------------ */

typedef struct {
    GDrawCommandImage *icon;
    char label[24];
    // The big line is either a number with a small unit ("25" "MIN") or a word
    char number[12];
    char unit[8];
    char word[16];
    char footer[32];
} CardText;

static const char *level_name(RainLevel level) {
    switch (level) {
        case RAIN_HEAVY: return "HEAVY";
        case RAIN_MODERATE: return "MEDIUM";
        default: return "LIGHT";
    }
}

static GDrawCommandImage *icon_for_level(RainLevel level, bool night) {
    switch (level) {
        case RAIN_NONE: return night ? s_icon_moon : s_icon_sunny;
        case RAIN_LIGHT: return s_icon_light_rain;
        default: return s_icon_heavy_rain;
    }
}

static IconAnimKind anim_kind_for(GDrawCommandImage *icon) {
    if (icon == s_icon_sunny) return ICON_ANIM_SUN;
    if (icon == s_icon_moon) return ICON_ANIM_MOON;
    if (icon == s_icon_light_rain) return ICON_ANIM_LIGHT_RAIN;
    if (icon == s_icon_heavy_rain) return ICON_ANIM_HEAVY_RAIN;
    return ICON_ANIM_CLOUD;
}

static void build_card_text(const DrawState *state, CardText *text) {
    memset(text, 0, sizeof(*text));
    const RainSummary *s = &state->summary;
    text->icon = icon_for_level(s->icon_level, state->night);

    switch (s->state) {
        case RAIN_STATE_NO_DATA:
            text->icon = s_icon_generic;
            strcpy(text->label, "NO DATA");
            strcpy(text->word, "- -");
            strcpy(text->footer,
                state->error == APP_ERROR_LOCATION ? "NO LOCATION" :
                state->error == APP_ERROR_NETWORK ? "NO CONNECTION" :
                state->error == APP_ERROR_PLACE ? "PLACE NOT FOUND" : "UPDATING...");
            return;

        case RAIN_STATE_RAINING:
            if (s->change_time) {
                strcpy(text->label, "RAIN UNTIL");
                draw_format_time(text->number, sizeof(text->number), s->change_time,
                    text->unit, sizeof(text->unit));
            } else {
                strcpy(text->label, "RAIN FOR");
                snprintf(text->number, sizeof(text->number), "%d",
                    (int)((s->data_end - state->now) / SECONDS_PER_HOUR));
                strcpy(text->unit, "H+");
            }
            snprintf(text->footer, sizeof(text->footer), "%s RAIN", level_name(s->icon_level));
            break;

        case RAIN_STATE_SOON: {
            int minutes = (s->change_time - state->now + 59) / 60;
            strcpy(text->label, "RAIN IN");
            snprintf(text->number, sizeof(text->number), "%d", minutes < 1 ? 1 : minutes);
            strcpy(text->unit, "MIN");
            snprintf(text->footer, sizeof(text->footer), "%s RAIN", level_name(s->level));
            break;
        }

        case RAIN_STATE_DRY_UNTIL:
            strcpy(text->label, "DRY UNTIL");
            draw_format_time(text->number, sizeof(text->number), s->change_time,
                text->unit, sizeof(text->unit));
            snprintf(text->footer, sizeof(text->footer), "THEN %s RAIN", level_name(s->level));
            break;

        case RAIN_STATE_ALL_CLEAR:
            strcpy(text->label, "ALL CLEAR");
            strcpy(text->word, "DRY");
            snprintf(text->footer, sizeof(text->footer), "NEXT %d HOURS",
                (int)((s->data_end - state->now + SECONDS_PER_HOUR / 2) / SECONDS_PER_HOUR));
            break;
    }

    // Data that hasn't been refreshed in a while, or that's more than a
    // refresh old and still being refreshed after launch: say how old it is
    // instead
    int age_minutes = (state->now - rain_fetch_time()) / 60;
    if (age_minutes >= 15 || (state->show_age && age_minutes > 5)) {
        snprintf(text->footer, sizeof(text->footer), "DATA %d MIN OLD", age_minutes);
    }
}

static void draw_text_line(GContext *ctx, const char *str, GFont font, GRect box, GColor color) {
    graphics_context_set_text_color(ctx, color);
    graphics_draw_text(ctx, str, font, box, GTextOverflowModeTrailingEllipsis,
        GTextAlignmentCenter, NULL);
}

static GSize text_size(const char *str, GFont font) {
    return graphics_text_layout_get_content_size(str, font, GRect(0, 0, 200, 60),
        GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft);
}

// Width of the card at height y (round cards get narrower towards the bottom)
static int card_width_at(GRect card, int y) {
#ifdef PBL_ROUND
    int r = card.size.w / 2;
    int dy = y - (card.origin.y + card.size.h / 2);
    int squared = r * r - dy * dy;
    int root = 0;
    while ((root + 1) * (root + 1) <= squared) root++;
    return 2 * root;
#else
    return card.size.w;
#endif
}

static void draw_card_contents(GContext *ctx, GRect bounds, const DrawState *state) {
    CardText text;
    build_card_text(state, &text);

    GRect card = card_rect(bounds);
    int total = ICON_SIZE + ICON_GAP + LABEL_HEIGHT + BIG_HEIGHT + FOOTER_HEIGHT;
    // On round screens, sit a little higher where the card is wider
    int y = card.origin.y + (card.size.h - total) / 2 - PBL_IF_ROUND_ELSE(6, 0);
    int x = card.origin.x;
    int w = card.size.w;

    GPoint icon_origin = GPoint(x + (w - ICON_SIZE) / 2, y);
    if (state->animate) {
        icon_anim_draw(ctx, text.icon, anim_kind_for(text.icon), icon_origin, state->anim_frame);
    } else {
        gdraw_command_image_draw(ctx, text.icon, icon_origin);
    }
    y += ICON_SIZE + ICON_GAP;

    draw_text_line(ctx, text.label, fonts_get_system_font(FONT_LABEL),
        GRect(x, y - 4, w, LABEL_HEIGHT + 4), s_theme->label);
    y += LABEL_HEIGHT;

    if (text.word[0]) {
        draw_text_line(ctx, text.word, fonts_get_system_font(FONT_WORD),
            GRect(x, y - 6, w, BIG_HEIGHT + 6), s_theme->number);
    } else {
        // Number in LECO with a small Gothic unit after it, centered together
        // and bottom-aligned
        GFont number_font = fonts_get_system_font(FONT_NUMBER);
        GFont unit_font = fonts_get_system_font(FONT_UNIT);
        GSize number_size = text_size(text.number, number_font);
        GSize unit_size = text.unit[0] ? text_size(text.unit, unit_font) : GSize(0, 0);
        int gap = text.unit[0] ? 3 : 0;
        int left = x + (w - number_size.w - gap - unit_size.w) / 2;
        graphics_context_set_text_color(ctx, s_theme->number);
        graphics_draw_text(ctx, text.number, number_font,
            GRect(left, y, number_size.w + 2, BIG_HEIGHT), GTextOverflowModeFill,
            GTextAlignmentLeft, NULL);
        if (text.unit[0]) {
            graphics_draw_text(ctx, text.unit, unit_font,
                GRect(left + number_size.w + gap, y + number_size.h - unit_size.h,
                    unit_size.w + 2, unit_size.h + 4),
                GTextOverflowModeFill, GTextAlignmentLeft, NULL);
        }
    }
    y += BIG_HEIGHT;

    // Fall back to the regular weight when a footer is too wide for the card
    GFont footer_font = fonts_get_system_font(FONT_FOOTER);
    if (text_size(text.footer, footer_font).w > card_width_at(card, y + FOOTER_HEIGHT / 2) - 6) {
        footer_font = fonts_get_system_font(FONT_FOOTER_NARROW);
    }
    draw_text_line(ctx, text.footer, footer_font,
        GRect(x, y - 2, w, FOOTER_HEIGHT + 2), s_theme->footer);
}

void draw_app(GContext *ctx, GRect bounds, const DrawState *state) {
    draw_ring(ctx, bounds, state);
    draw_card(ctx, bounds);
    draw_pips(ctx, bounds);
    draw_card_contents(ctx, bounds, state);
}
