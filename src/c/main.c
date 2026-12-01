/*
Rainin: when is it going to rain? A rain clock for Pebble, powered by
Buienalarm and Open-Meteo.

On launch the app shows the cached forecast right away, while the phone fetches
a fresh one. It asks for new data every 5 minutes while it stays open.
*/

#include <pebble.h>
#include "rain.h"
#include "draw.h"
#include "icon_anim.h"

#define REFRESH_INTERVAL_MS (5 * 60 * 1000)
#define STORAGE_KEY_SUNRISE 4
#define STORAGE_KEY_SUNSET 5
#define STORAGE_KEY_THEME_MODE 6

// Theme indexes in draw.c
#define THEME_LIGHT 0
#define THEME_DARK 1

// Set to a theme index to always use that theme (for screenshots)
#define FORCE_THEME -1

// Chosen in the settings page. Auto uses the dark theme between sunset and
// sunrise.
typedef enum { MODE_AUTO = 0, MODE_LIGHT, MODE_DARK, NUM_MODES } ThemeMode;

// Until the phone tells us the real times
#define DEFAULT_SUNRISE (7 * 60)
#define DEFAULT_SUNSET (19 * 60)

static Window *s_window;
static Layer *s_canvas;
static AppTimer *s_refresh_timer;
static int s_error = APP_ERROR_NONE;
static ThemeMode s_mode = MODE_AUTO;
static int s_theme = -1;
static int s_sunrise = DEFAULT_SUNRISE;
static int s_sunset = DEFAULT_SUNSET;

// While a forecast is on its way the weather icon is animated. If nothing
// arrives in time we stop, to save the battery.
#define LOADING_TIMEOUT_MS (30 * 1000)
static bool s_loading;
static int s_anim_frame;
static AppTimer *s_anim_timer;
static AppTimer *s_loading_timeout;
// From launch until fresh data arrives, the footer says how old the cached
// forecast is
static bool s_show_age = true;

static bool is_night(void) {
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int minute = tm->tm_hour * 60 + tm->tm_min;
    return minute < s_sunrise || minute >= s_sunset;
}

static void canvas_update(Layer *layer, GContext *ctx) {
    DrawState state = { .now = time(NULL), .error = s_error, .night = is_night(),
        .animate = s_loading, .anim_frame = s_anim_frame, .show_age = s_show_age };
    state.summary = rain_summarize(state.now);
    draw_app(ctx, layer_get_bounds(layer), &state);
}

/* Themes ------------------------------------------------------------------- */

// Picks the theme for the current mode and time; only redraws icons when the
// theme actually changes
static void apply_theme(void) {
    int theme = THEME_LIGHT;
    if (FORCE_THEME >= 0) {
        theme = FORCE_THEME;
    } else if (s_mode == MODE_DARK || (s_mode == MODE_AUTO && is_night())) {
        theme = THEME_DARK;
    }
    if (theme >= draw_theme_count()) theme = 0;
    if (theme != s_theme) {
        s_theme = theme;
        draw_set_theme(theme);
        if (s_canvas) layer_mark_dirty(s_canvas);
    }
}

/* Loading animation -------------------------------------------------------- */

static void anim_timer_callback(void *data) {
    s_anim_timer = NULL;
    if (!s_loading) return;
    s_anim_frame++;
    layer_mark_dirty(s_canvas);
    s_anim_timer = app_timer_register(ICON_ANIM_FRAME_MS, anim_timer_callback, NULL);
}

static void stop_loading(void) {
    if (!s_loading) return;
    s_loading = false;
    if (s_anim_timer) app_timer_cancel(s_anim_timer);
    if (s_loading_timeout) app_timer_cancel(s_loading_timeout);
    s_anim_timer = NULL;
    s_loading_timeout = NULL;
    if (s_canvas) layer_mark_dirty(s_canvas);
}

static void loading_timeout_callback(void *data) {
    s_loading_timeout = NULL;
    stop_loading();
}

// Animates the icon until a forecast or an error arrives (or we give up).
// Without a phone nothing is on its way, so the icon stays still.
static void start_loading(void) {
    if (!connection_service_peek_pebble_app_connection()) return;
    if (s_loading_timeout) app_timer_cancel(s_loading_timeout);
    s_loading_timeout = app_timer_register(LOADING_TIMEOUT_MS, loading_timeout_callback, NULL);
    if (s_loading) return;
    s_loading = true;
    s_anim_frame = 0;
    s_anim_timer = app_timer_register(ICON_ANIM_FRAME_MS, anim_timer_callback, NULL);
}

/* Messaging ---------------------------------------------------------------- */

static void request_update(void) {
    DictionaryIterator *iter;
    if (app_message_outbox_begin(&iter) == APP_MSG_OK) {
        dict_write_uint8(iter, MESSAGE_KEY_REQUEST, 1);
        if (app_message_outbox_send() == APP_MSG_OK) start_loading();
    }
}

static void refresh_timer_callback(void *data) {
    request_update();
    s_refresh_timer = app_timer_register(REFRESH_INTERVAL_MS, refresh_timer_callback, NULL);
}

static void inbox_received(DictionaryIterator *iter, void *context) {
    Tuple *start = dict_find(iter, MESSAGE_KEY_RAIN_START);
    Tuple *data = dict_find(iter, MESSAGE_KEY_RAIN_DATA);
    Tuple *error = dict_find(iter, MESSAGE_KEY_ERROR);
    Tuple *sunrise = dict_find(iter, MESSAGE_KEY_SUNRISE);
    Tuple *sunset = dict_find(iter, MESSAGE_KEY_SUNSET);
    Tuple *theme_mode = dict_find(iter, MESSAGE_KEY_THEME_MODE);

    if (theme_mode) {
        int mode = (int)theme_mode->value->int32;
        s_mode = (mode >= 0 && mode < NUM_MODES) ? (ThemeMode)mode : MODE_AUTO;
        persist_write_int(STORAGE_KEY_THEME_MODE, s_mode);
        apply_theme();
    }

    if (sunrise && sunset) {
        s_sunrise = (int)sunrise->value->int32;
        s_sunset = (int)sunset->value->int32;
        persist_write_int(STORAGE_KEY_SUNRISE, s_sunrise);
        persist_write_int(STORAGE_KEY_SUNSET, s_sunset);
        apply_theme();
    }

    if (start && data) {
        rain_set((time_t)start->value->int32, data->value->data, data->length);
        s_error = APP_ERROR_NONE;
        s_show_age = false;
        stop_loading();
    } else if (error) {
        s_error = (int)error->value->int32;
        stop_loading();
    }
    layer_mark_dirty(s_canvas);
}

static void inbox_dropped(AppMessageResult reason, void *context) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Message dropped: %d", (int)reason);
}

/* App glance --------------------------------------------------------------- */

#ifndef PBL_PLATFORM_APLITE
static void update_app_glance(AppGlanceReloadSession *session, size_t limit, void *context) {
    if (limit < 1) return;

    time_t now = time(NULL);
    RainSummary s = rain_summarize(now);
    char time_buf[8], am_pm[4], message[32];
    time_t expires = now + SECONDS_PER_HOUR;
    draw_format_time(time_buf, sizeof(time_buf), s.change_time, am_pm, sizeof(am_pm));

    switch (s.state) {
        case RAIN_STATE_NO_DATA:
            return;
        case RAIN_STATE_RAINING:
            if (s.change_time) {
                snprintf(message, sizeof(message), "Rain until %s%s", time_buf, am_pm);
                expires = s.change_time;
            } else {
                snprintf(message, sizeof(message), "Raining");
            }
            break;
        case RAIN_STATE_SOON:
            snprintf(message, sizeof(message), "Rain at %s%s", time_buf, am_pm);
            expires = s.change_time;
            break;
        case RAIN_STATE_DRY_UNTIL:
            snprintf(message, sizeof(message), "Dry until %s%s", time_buf, am_pm);
            expires = s.change_time;
            break;
        case RAIN_STATE_ALL_CLEAR:
            snprintf(message, sizeof(message), "Dry for 12h");
            expires = s.data_end;
            break;
    }

    const AppGlanceSlice slice = {
        .layout = { .subtitle_template_string = message },
        .expiration_time = expires,
    };
    app_glance_add_slice(session, slice);
}
#endif

/* Lifecycle ---------------------------------------------------------------- */

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    apply_theme(); // switches at sunrise and sunset
    layer_mark_dirty(s_canvas);
}

static void window_load(Window *window) {
    Layer *root = window_get_root_layer(window);
    s_canvas = layer_create(layer_get_bounds(root));
    layer_set_update_proc(s_canvas, canvas_update);
    layer_add_child(root, s_canvas);
}

static void window_unload(Window *window) {
    layer_destroy(s_canvas);
}

static void init(void) {
    rain_init();
    draw_init();
    if (persist_exists(STORAGE_KEY_THEME_MODE)) {
        int mode = persist_read_int(STORAGE_KEY_THEME_MODE);
        s_mode = (mode >= 0 && mode < NUM_MODES) ? (ThemeMode)mode : MODE_AUTO;
    }
    if (persist_exists(STORAGE_KEY_SUNRISE) && persist_exists(STORAGE_KEY_SUNSET)) {
        s_sunrise = persist_read_int(STORAGE_KEY_SUNRISE);
        s_sunset = persist_read_int(STORAGE_KEY_SUNSET);
    }
    apply_theme();

    s_window = window_create();
    window_set_window_handlers(s_window, (WindowHandlers) {
        .load = window_load,
        .unload = window_unload,
    });
    window_stack_push(s_window, true);

    app_message_register_inbox_received(inbox_received);
    app_message_register_inbox_dropped(inbox_dropped);
    app_message_open(256, 64);

    // The phone fetches as soon as its JS is ready; after that we ask again
    // every few minutes
    s_refresh_timer = app_timer_register(REFRESH_INTERVAL_MS, refresh_timer_callback, NULL);
    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    start_loading();
}

static void deinit(void) {
#ifndef PBL_PLATFORM_APLITE
    app_glance_reload(update_app_glance, NULL);
#endif
    tick_timer_service_unsubscribe();
    app_timer_cancel(s_refresh_timer);
    stop_loading();
    window_destroy(s_window);
    draw_deinit();
}

int main(void) {
    init();
    app_event_loop();
    deinit();
}
