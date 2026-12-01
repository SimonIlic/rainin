/*
Rain forecast storage and interpretation.

The phone sends a 12-hour series of 5-minute slots. Each slot is one byte of
rain intensity in tenths of mm/h (0 = dry). The series is cached in persistent
storage so the app can show something instantly on launch.
*/

#pragma once

#include <pebble.h>

#define RAIN_NUM_SLOTS 144
#define RAIN_SLOT_SECONDS 300

// Intensity thresholds, in tenths of mm/h
#define RAIN_MODERATE_MIN 10  // 1.0 mm/h
#define RAIN_HEAVY_MIN 50     // 5.0 mm/h

// How far ahead the "rain in X min" countdown is used before switching to
// "dry until HH:MM"
#define RAIN_SOON_MINUTES 120

typedef enum {
    RAIN_NONE = 0,
    RAIN_LIGHT,
    RAIN_MODERATE,
    RAIN_HEAVY,
} RainLevel;

typedef enum {
    RAIN_STATE_NO_DATA,
    RAIN_STATE_RAINING,    // Raining now; change_time is when it stops (0 if not within the data)
    RAIN_STATE_SOON,       // Rain within RAIN_SOON_MINUTES; change_time is when it starts
    RAIN_STATE_DRY_UNTIL,  // Rain later on; change_time is when it starts
    RAIN_STATE_ALL_CLEAR,  // No rain for as long as the data reaches
} RainState;

typedef struct {
    RainState state;
    time_t change_time;
    // Strongest intensity of the current or upcoming shower, and when it peaks
    RainLevel level;
    time_t peak_time;
    // What the center icon shows: the current intensity while it's raining,
    // otherwise the average over the next two hours
    RainLevel icon_level;
    // When the data runs out
    time_t data_end;
} RainSummary;

// Loads cached data from persistent storage
void rain_init(void);
// Replaces the data with a fresh series from the phone and caches it
void rain_set(time_t start, const uint8_t *data, int length);
bool rain_has_data(void);
// When the current data was fetched (well, the start of its first slot)
time_t rain_start_time(void);
// When the current data arrived on the watch
time_t rain_fetch_time(void);
// Rain intensity of the slot containing t, or -1 if t is outside the data
int rain_value_at(time_t t);
RainLevel rain_level_for(int value);
RainSummary rain_summarize(time_t now);
