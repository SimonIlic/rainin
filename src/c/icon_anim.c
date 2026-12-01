/*
 * Loading animations for the weather icons, adapted from the PebbleOS weather
 * app's animated forecast icons (https://github.com/coredevices/pebbleos,
 * pebble/apps/system/weather/forecast_list.c).
 *
 * SPDX-FileCopyrightText: 2026 Core Devices LLC (original animations)
 * SPDX-License-Identifier: Apache-2.0
 *
 * Modified for Rainin: ported from the firmware to the app SDK (no draw
 * command processor, so parts are drawn by hiding commands), scaled from
 * 40 px to 50 px icons, and drawn in the theme's colours.
 * See licenses/Apache-2.0.txt.
 */

#include "icon_anim.h"

// PebbleOS counts time in "ticks" of its sun phase, advancing 2 per 80 ms frame
#define TICKS_PER_FRAME 2

/* Drawing parts of an icon ------------------------------------------------- */

// The SDK icons' rays, raindrops and stars are all 2-point lines
static bool is_line(GDrawCommand *command) {
    return gdraw_command_get_num_points(command) == 2;
}

static bool is_not_line(GDrawCommand *command) {
    return !is_line(command);
}

// The cloud of the generic weather icon: its outline plus the little 3-point
// highlight inside it
static bool is_cloud(GDrawCommand *command) {
    int points = gdraw_command_get_num_points(command);
    bool open = gdraw_command_get_path_open(command);
    return (!open && points >= 12) || (open && points == 3);
}

static bool is_not_cloud(GDrawCommand *command) {
    return !is_cloud(command);
}

// Draws only the commands that `keep` accepts, by hiding the others for the
// moment (what PebbleOS does with a draw command processor, which apps don't
// have)
static void draw_parts(GContext *ctx, GDrawCommandImage *icon, GPoint origin,
        bool (*keep)(GDrawCommand *)) {
    GDrawCommandList *list = gdraw_command_image_get_command_list(icon);
    uint32_t count = gdraw_command_list_get_num_commands(list);
    for (uint32_t i = 0; i < count; i++) {
        GDrawCommand *command = gdraw_command_list_get_command(list, i);
        gdraw_command_set_hidden(command, !keep(command));
    }
    gdraw_command_image_draw(ctx, icon, origin);
    for (uint32_t i = 0; i < count; i++) {
        gdraw_command_set_hidden(gdraw_command_list_get_command(list, i), false);
    }
}

// Stroke color of the icon's first line (its rays or drops)
static GColor line_color(GDrawCommandImage *icon) {
    GDrawCommandList *list = gdraw_command_image_get_command_list(icon);
    uint32_t count = gdraw_command_list_get_num_commands(list);
    for (uint32_t i = 0; i < count; i++) {
        GDrawCommand *command = gdraw_command_list_get_command(list, i);
        if (is_line(command)) return gdraw_command_get_stroke_color(command);
    }
    return GColorBlack;
}

// Offset of a gentle sine wave with the given amplitude and period
static int wave(int amplitude, int tick, int period, int32_t shift) {
    int32_t angle = (int32_t)(tick % period) * (TRIG_MAX_ANGLE / period) + shift;
    return amplitude * sin_lookup(angle) / TRIG_MAX_RATIO;
}

/* Sun ---------------------------------------------------------------------- */

// The ten rays of the SDK's sun turn around it as one wheel. Each ray takes
// the length the static art has at the angle it's passing, so the rays grow
// as they go down and shrink as they come up.
#define SUN_RAYS 10
#define SUN_ANGLE_STEP (TRIG_MAX_ANGLE / 168)
// PebbleOS's ray table is for a 40 px icon; ours is 50 px
#define SUN_SCALE 125
// Center of the sun in Pebble_50x50_Sunny_day, in tenths of a pixel
#define SUN_CX10 245
#define SUN_CY10 195

// The rays' angles in the static art (from the top, clockwise). They aren't
// evenly spaced, which is part of what makes the sun look right.
static const uint16_t s_ray_angles[SUN_RAYS] = {
    0,
    TRIG_MAX_ANGLE * 43 / 360,
    TRIG_MAX_ANGLE * 73 / 360,
    TRIG_MAX_ANGLE * 104 / 360,
    TRIG_MAX_ANGLE * 137 / 360,
    TRIG_MAX_ANGLE / 2,
    TRIG_MAX_ANGLE * 223 / 360,
    TRIG_MAX_ANGLE * 256 / 360,
    TRIG_MAX_ANGLE * 287 / 360,
    TRIG_MAX_ANGLE * 317 / 360,
};

// Ray length and distance from the center at each angle of the static art
// (mirrored for the left half), in tenths of a pixel at 40 px: stubs at the
// top, the longest rays on the lower diagonals
static const struct {
    uint16_t angle;
    uint8_t length;
    uint8_t inner;
} s_ray_profile[] = {
    { 0, 24, 138 },
    { TRIG_MAX_ANGLE * 43 / 360, 34, 163 },
    { TRIG_MAX_ANGLE * 73 / 360, 66, 144 },
    { TRIG_MAX_ANGLE * 104 / 360, 66, 142 },
    { TRIG_MAX_ANGLE * 137 / 360, 113, 152 },
    { TRIG_MAX_ANGLE / 2, 104, 138 },
};
#define PROFILE_SIZE ((int)(sizeof(s_ray_profile) / sizeof(s_ray_profile[0])))

// Ray length and inner radius at any angle, interpolated from the profile
static void ray_at(int32_t angle, int *length, int *inner) {
    int32_t a = angle % TRIG_MAX_ANGLE;
    if (a < 0) a += TRIG_MAX_ANGLE;
    if (a > TRIG_MAX_ANGLE / 2) a = TRIG_MAX_ANGLE - a;
    for (int i = 1; i < PROFILE_SIZE; i++) {
        if (a <= s_ray_profile[i].angle) {
            int32_t a0 = s_ray_profile[i - 1].angle;
            int32_t a1 = s_ray_profile[i].angle;
            int32_t t = (a1 > a0) ? (a - a0) * 256 / (a1 - a0) : 0;
            *length = s_ray_profile[i - 1].length
                + (s_ray_profile[i].length - s_ray_profile[i - 1].length) * t / 256;
            *inner = s_ray_profile[i - 1].inner
                + (s_ray_profile[i].inner - s_ray_profile[i - 1].inner) * t / 256;
            return;
        }
    }
    *length = s_ray_profile[PROFILE_SIZE - 1].length;
    *inner = s_ray_profile[PROFILE_SIZE - 1].inner;
}

// Pixel `radius` tenths of a pixel from a center (also in tenths) along a
// direction component, rounded to the nearest pixel
static int project(int origin, int center10, int radius10, int32_t trig) {
    int v = center10 + radius10 * trig / TRIG_MAX_RATIO;
    return origin + (v + 1005) / 10 - 100;
}

static void draw_sun(GContext *ctx, GDrawCommandImage *icon, GPoint origin, int tick) {
    draw_parts(ctx, icon, origin, is_not_line);

    graphics_context_set_antialiased(ctx, true);
    graphics_context_set_stroke_color(ctx, line_color(icon));
    graphics_context_set_stroke_width(ctx, 2);
    int32_t phase = tick * SUN_ANGLE_STEP;
    for (int i = 0; i < SUN_RAYS; i++) {
        int32_t angle = phase + s_ray_angles[i];
        int length, inner;
        ray_at(angle, &length, &inner);
        length = length * SUN_SCALE / 100;
        inner = inner * SUN_SCALE / 100;
        if (length < 8) continue;
        // Outwards from the center, clockwise from the top: (sin, -cos)
        int32_t sin_a = sin_lookup(angle);
        int32_t cos_a = cos_lookup(angle);
        GPoint from = GPoint(project(origin.x, SUN_CX10, inner, sin_a),
            project(origin.y, SUN_CY10, inner, -cos_a));
        GPoint to = GPoint(project(origin.x, SUN_CX10, inner + length, sin_a),
            project(origin.y, SUN_CY10, inner + length, -cos_a));
        graphics_draw_line(ctx, from, to);
    }
}

/* Rain --------------------------------------------------------------------- */

// The cloud bobs gently while drops fall from just below it: each one grows
// in, falls, and shrinks away. Drops have their own column, speed and start
// so they scatter rather than sweep. Heavy rain slants down to the left.
// (PebbleOS's numbers, scaled from 40 to 50 px.)
#define DROP_TOP 30      // where drops appear, a gap below the cloud
#define DROP_BOTTOM 49   // where they vanish
#define DROP_LENGTH 6
#define DROP_FADE 5      // pixels over which a drop grows in or shrinks out
#define DROP_CENTER_X 24
#define CLOUD_BOB 2
#define CLOUD_BOB_TICKS 88

typedef struct {
    int8_t dx;      // column, from the center of the cloud
    uint8_t speed;
    uint8_t offset; // where in its fall the drop starts
} Drop;

#define NUM_DROPS 4
static const Drop s_light_drops[NUM_DROPS] = {
    { -14, 14, 0 }, { -5, 18, 10 }, { 5, 12, 4 }, { 14, 16, 14 },
};
static const Drop s_heavy_drops[NUM_DROPS] = {
    { -12, 15, 0 }, { -5, 19, 11 }, { 3, 13, 5 }, { 10, 17, 15 },
};
// Sideways drift per pixel of fall, in sixteenths of a pixel
#define HEAVY_SLANT 4

static void draw_rain(GContext *ctx, GDrawCommandImage *icon, GPoint origin, int tick,
        bool heavy) {
    GColor drop_color = line_color(icon);
    int bob = wave(CLOUD_BOB, tick, CLOUD_BOB_TICKS, 0);
    draw_parts(ctx, icon, GPoint(origin.x, origin.y + bob), is_not_line);

    const Drop *drops = heavy ? s_heavy_drops : s_light_drops;
    int slant = heavy ? HEAVY_SLANT : 0;
    int range = DROP_BOTTOM - DROP_TOP;
    graphics_context_set_antialiased(ctx, true);
    graphics_context_set_stroke_color(ctx, drop_color);
    graphics_context_set_stroke_width(ctx, 2);
    for (int i = 0; i < NUM_DROPS; i++) {
        const Drop *d = &drops[i];
        int fallen = (tick * d->speed / 8 + d->offset) % range;
        int length = DROP_LENGTH;
        if (fallen < DROP_FADE) {
            length = 1 + (DROP_LENGTH - 1) * fallen / DROP_FADE;
        } else if (fallen >= range - DROP_FADE) {
            length = 1 + (DROP_LENGTH - 1) * (range - 1 - fallen) / DROP_FADE;
        }
        // A lone pixel reads as a stray dot rather than a drop
        if (length < 2) continue;
        int y = origin.y + DROP_TOP + fallen;
        int x = origin.x + DROP_CENTER_X + d->dx - fallen * slant / 16;
        graphics_draw_line(ctx, GPoint(x, y), GPoint(x + length * slant / 16, y - length));
    }
}

/* Cloud -------------------------------------------------------------------- */

// The generic weather icon's cloud floats a small ellipse, wider than tall,
// in front of everything else (like PebbleOS's cloudy icon)
#define CLOUD_DRIFT_X 3
#define CLOUD_DRIFT_Y 2
#define CLOUD_DRIFT_TICKS 140

static void draw_cloud(GContext *ctx, GDrawCommandImage *icon, GPoint origin, int tick) {
    int dx = wave(CLOUD_DRIFT_X, tick, CLOUD_DRIFT_TICKS, TRIG_MAX_ANGLE / 4);
    int dy = wave(CLOUD_DRIFT_Y, tick, CLOUD_DRIFT_TICKS, 0);
    draw_parts(ctx, icon, origin, is_not_cloud);
    draw_parts(ctx, icon, GPoint(origin.x + dx, origin.y + dy), is_cloud);
}

/* Moon --------------------------------------------------------------------- */

// Not in PebbleOS: the moon's stars (crosses of two lines) shrink and grow,
// out of step with each other
#define TWINKLE_TICKS 80
#define TWINKLE_MIN 30  // smallest size, percent
#define MAX_LINES 8

static void draw_moon(GContext *ctx, GDrawCommandImage *icon, GPoint origin, int tick) {
    GDrawCommandList *list = gdraw_command_image_get_command_list(icon);
    uint32_t count = gdraw_command_list_get_num_commands(list);
    GPoint saved[MAX_LINES][2];
    GDrawCommand *lines[MAX_LINES];
    int num_lines = 0;

    for (uint32_t i = 0; i < count && num_lines < MAX_LINES; i++) {
        GDrawCommand *command = gdraw_command_list_get_command(list, i);
        if (!is_line(command)) continue;
        GPoint a = gdraw_command_get_point(command, 0);
        GPoint b = gdraw_command_get_point(command, 1);
        lines[num_lines] = command;
        saved[num_lines][0] = a;
        saved[num_lines][1] = b;
        num_lines++;

        // Both lines of a star share a middle, so they share a phase (raw
        // point units; precise paths count in eighths of a pixel)
        int mx = (a.x + b.x) / 2;
        int my = (a.y + b.y) / 2;
        int32_t shift = (mx + my) * (TRIG_MAX_ANGLE / 80);
        int size = (100 + TWINKLE_MIN) / 2
            + wave((100 - TWINKLE_MIN) / 2, tick, TWINKLE_TICKS, shift);
        gdraw_command_set_point(command, 0,
            GPoint(mx + (a.x - mx) * size / 100, my + (a.y - my) * size / 100));
        gdraw_command_set_point(command, 1,
            GPoint(mx + (b.x - mx) * size / 100, my + (b.y - my) * size / 100));
    }

    gdraw_command_image_draw(ctx, icon, origin);

    for (int i = 0; i < num_lines; i++) {
        gdraw_command_set_point(lines[i], 0, saved[i][0]);
        gdraw_command_set_point(lines[i], 1, saved[i][1]);
    }
}

void icon_anim_draw(GContext *ctx, GDrawCommandImage *icon, IconAnimKind kind, GPoint origin,
        int frame) {
    int tick = frame * TICKS_PER_FRAME;
    switch (kind) {
        case ICON_ANIM_SUN: draw_sun(ctx, icon, origin, tick); break;
        case ICON_ANIM_LIGHT_RAIN: draw_rain(ctx, icon, origin, tick, false); break;
        case ICON_ANIM_HEAVY_RAIN: draw_rain(ctx, icon, origin, tick, true); break;
        case ICON_ANIM_CLOUD: draw_cloud(ctx, icon, origin, tick); break;
        case ICON_ANIM_MOON: draw_moon(ctx, icon, origin, tick); break;
    }
}
