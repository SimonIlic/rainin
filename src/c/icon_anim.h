/*
Animated weather icons, shown while a forecast is loading.

The sun, rain and cloud animations are ported from the PebbleOS weather app's
animated forecast icons (pebble/apps/system/weather/forecast_list.c in
https://github.com/coredevices/pebbleos, Apache-2.0, Core Devices LLC),
adapted from its 40 px icons to our 50 px ones and to our theme colors.
*/

#pragma once

#include <pebble.h>

// Milliseconds between animation frames (PebbleOS uses 80 ms on rectangular
// watches: smooth enough, and light on the battery)
#define ICON_ANIM_FRAME_MS 80

typedef enum {
    ICON_ANIM_SUN,         // the rays orbit the sun
    ICON_ANIM_LIGHT_RAIN,  // the cloud bobs while drops fall
    ICON_ANIM_HEAVY_RAIN,  // the same, with slanted, wind-swept drops
    ICON_ANIM_CLOUD,       // the cloud drifts in front of the sun
    ICON_ANIM_MOON,        // the stars twinkle
} IconAnimKind;

// Draws an icon (one of the 50x50 SDK weather icons, already recolored) at
// `origin` as it looks in animation frame `frame`. Rays and drops keep the
// colors the icon's own rays and drops have.
void icon_anim_draw(GContext *ctx, GDrawCommandImage *icon, IconAnimKind kind, GPoint origin,
    int frame);
