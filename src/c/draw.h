/*
Draws the rain clock: a bezel showing the next 12 hours of rain around a
card with the current outlook.
*/

#pragma once

#include <pebble.h>
#include "rain.h"

// Error codes sent by the phone (see ERROR message key)
#define APP_ERROR_NONE 0
#define APP_ERROR_LOCATION 1
#define APP_ERROR_NETWORK 2
#define APP_ERROR_PLACE 3

typedef struct {
    time_t now;
    RainSummary summary;
    int error;
    bool night;  // between sunset and sunrise: a moon instead of the sun
    // While a forecast is loading the icon is animated, at this frame
    bool animate;
    int anim_frame;
    // Say how old the shown data is (until fresh data arrives after launch)
    bool show_age;
} DrawState;

void draw_init(void);
void draw_deinit(void);
void draw_app(GContext *ctx, GRect bounds, const DrawState *state);

// Color themes (black-and-white watches only have one)
int draw_theme_count(void);
void draw_set_theme(int index);

// Formats a time as HH:MM (or H:MM in 12h mode, with "AM"/"PM" in am_pm if
// given)
void draw_format_time(char *buffer, size_t size, time_t t, char *am_pm, size_t am_pm_size);
