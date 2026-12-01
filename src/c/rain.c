#include "rain.h"

#define STORAGE_KEY_START 1
#define STORAGE_KEY_DATA 2
#define STORAGE_KEY_FETCHED 3

static time_t s_start;
static time_t s_fetched;
static uint8_t s_data[RAIN_NUM_SLOTS];
static bool s_has_data;

void rain_init(void) {
    s_has_data = false;
    if (persist_exists(STORAGE_KEY_START) && persist_exists(STORAGE_KEY_DATA)) {
        s_start = (time_t)persist_read_int(STORAGE_KEY_START);
        s_has_data = persist_read_data(STORAGE_KEY_DATA, s_data, sizeof(s_data))
            == (int)sizeof(s_data);
        // Caches from before the fetch time was stored: the first slot will do
        s_fetched = persist_exists(STORAGE_KEY_FETCHED)
            ? (time_t)persist_read_int(STORAGE_KEY_FETCHED) : s_start;
    }
}

void rain_set(time_t start, const uint8_t *data, int length) {
    memset(s_data, 0, sizeof(s_data));
    memcpy(s_data, data, length < RAIN_NUM_SLOTS ? length : RAIN_NUM_SLOTS);
    s_start = start;
    s_fetched = time(NULL);
    s_has_data = true;
    persist_write_int(STORAGE_KEY_FETCHED, (int32_t)s_fetched);
    persist_write_int(STORAGE_KEY_START, (int32_t)s_start);
    persist_write_data(STORAGE_KEY_DATA, s_data, sizeof(s_data));
}

bool rain_has_data(void) {
    return s_has_data;
}

time_t rain_start_time(void) {
    return s_start;
}

time_t rain_fetch_time(void) {
    return s_fetched;
}

static int slot_for(time_t t) {
    if (!s_has_data || t < s_start) return -1;
    int slot = (t - s_start) / RAIN_SLOT_SECONDS;
    return slot < RAIN_NUM_SLOTS ? slot : -1;
}

static time_t time_of_slot(int slot) {
    return s_start + slot * RAIN_SLOT_SECONDS;
}

int rain_value_at(time_t t) {
    int slot = slot_for(t);
    return slot < 0 ? -1 : s_data[slot];
}

RainLevel rain_level_for(int value) {
    if (value <= 0) return RAIN_NONE;
    if (value < RAIN_MODERATE_MIN) return RAIN_LIGHT;
    if (value < RAIN_HEAVY_MIN) return RAIN_MODERATE;
    return RAIN_HEAVY;
}

// First slot from `from` on that is wet (wet = true) or dry (wet = false),
// or RAIN_NUM_SLOTS if there's none
static int find_slot(int from, bool wet) {
    for (int i = from; i < RAIN_NUM_SLOTS; i++) {
        if ((s_data[i] > 0) == wet) return i;
    }
    return RAIN_NUM_SLOTS;
}

// Fills in the strongest intensity and its time for slots [from, to)
static void find_peak(int from, int to, RainSummary *summary) {
    int peak = from;
    for (int i = from; i < to; i++) {
        if (s_data[i] > s_data[peak]) peak = i;
    }
    summary->level = rain_level_for(s_data[peak]);
    summary->peak_time = time_of_slot(peak);
}

RainSummary rain_summarize(time_t now) {
    RainSummary summary = { .state = RAIN_STATE_NO_DATA };
    // If the phone's clock is a bit ahead of ours, start at the first slot
    int current = (s_has_data && now < s_start) ? 0 : slot_for(now);
    if (current < 0) return summary;

    summary.data_end = time_of_slot(RAIN_NUM_SLOTS);

    if (s_data[current] > 0) {
        int stop = find_slot(current, false);
        summary.state = RAIN_STATE_RAINING;
        summary.change_time = stop < RAIN_NUM_SLOTS ? time_of_slot(stop) : 0;
        find_peak(current, stop, &summary);
        summary.icon_level = rain_level_for(s_data[current]);
        return summary;
    }

    // Average over the next two hours decides the icon
    int sum = 0;
    int end = current + RAIN_SOON_MINUTES * 60 / RAIN_SLOT_SECONDS;
    if (end > RAIN_NUM_SLOTS) end = RAIN_NUM_SLOTS;
    for (int i = current; i < end; i++) sum += s_data[i];
    int average = (end > current) ? sum / (end - current) : 0;
    summary.icon_level = (sum > 0 && average == 0) ? RAIN_LIGHT : rain_level_for(average);

    int start = find_slot(current, true);
    if (start >= RAIN_NUM_SLOTS) {
        summary.state = RAIN_STATE_ALL_CLEAR;
        return summary;
    }

    summary.change_time = time_of_slot(start);
    summary.state = (summary.change_time - now < RAIN_SOON_MINUTES * 60)
        ? RAIN_STATE_SOON : RAIN_STATE_DRY_UNTIL;
    find_peak(start, find_slot(start, false), &summary);
    return summary;
}
