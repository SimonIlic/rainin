/*
Runs on the phone. Fetches rain forecasts (no API keys needed), merges them
into one 12-hour series of 5-minute slots, and sends it to the watch.

Sources:
- Buienalarm nowcast: radar nowcast, 5-minute steps, ~2 hours ahead. Only
  covers Europe, but never says when a place is out of range (it just returns
  zeros), so it's only asked inside NOWCAST_AREA.
- Open-Meteo: model forecast in 15-minute steps (its finest), fills the rest
  of the 12 hours. Native 15-minute data in Central Europe and North America;
  elsewhere Open-Meteo interpolates it from hourly. Buienalarm has no public
  feed beyond the nowcast.
Inside NOWCAST_AREA the nowcast wins wherever it has data and the model
forecast fills the rest; outside it the model forecast covers all 12 hours.
*/

var NOWCAST_URL = 'https://imn-rust-lb.infoplaza.io/v4/nowcast/ba/timeseries/';
var MODEL_URL = 'https://api.open-meteo.com/v1/forecast';

var SLOT_MS = 5 * 60 * 1000;
var HOUR_MS = 60 * 60 * 1000;
var MODEL_STEP_MS = 15 * 60 * 1000;
// 13 hours: the first step can end up to 15 minutes before now
var MODEL_STEPS = 52;
var NUM_SLOTS = 144; // 12 hours

var GEOCODE_URL = 'https://geocoding-api.open-meteo.com/v1/search';

// Roughly where Buienalarm's radar nowcast has coverage (Europe). Elsewhere it
// still answers, with a normal-looking but always-dry series, which would hide
// Open-Meteo's rain for the first 2 hours. So outside this box we don't ask it
// at all (which also keeps the location from being sent there).
var NOWCAST_AREA = { south: 34, north: 72, west: -25, east: 45 };

function inNowcastArea(lat, lon) {
    return lat >= NOWCAST_AREA.south && lat <= NOWCAST_AREA.north
        && lon >= NOWCAST_AREA.west && lon <= NOWCAST_AREA.east;
}

// Error codes shared with the watch (see ERROR message key)
var ERROR_LOCATION = 1;
var ERROR_NETWORK = 2;
var ERROR_PLACE = 3;

// Set to 'soon', 'raining', 'later', 'clear' or 'corners' to send made-up data
// instead of fetching, for testing the watch UI in the emulator. Keep null when shipping.
var DEMO_SCENARIO = null;

// Set to true to log routine progress (what was sent, how many points came
// back, which place is in use). Failures are always logged. Keep false when shipping.
var DEBUG = false;

function debug(message) {
    if (DEBUG) console.log(message);
}

var LOCATION_STORAGE_KEY = 'lastLocation';
// The fixed place from the settings, once looked up: { query, name, lat, lon }
var FIXED_PLACE_STORAGE_KEY = 'fixedPlace';
// The last place a forecast was fetched for, shown in the settings for
// debugging: { lat, lon, source, time (ms) }
var LAST_FETCH_STORAGE_KEY = 'lastFetch';

// Clay 1.0.4 (MIT), vendored: only its phone-side JS is needed, and its native
// part doesn't support every platform
var Clay = require('./vendor/clay');
var clayConfig = require('./config');
var customClay = require('./custom-clay');
var clay = new Clay(clayConfig, customClay, { autoHandleEvents: false });

function loadJson(key) {
    try {
        return JSON.parse(localStorage.getItem(key));
    } catch (e) {
        return null;
    }
}

// Saved settings, flattened by Clay into { MESSAGE_KEY: value }
function settings() {
    return loadJson('clay-settings') || {};
}

// Calls back exactly once: with the parsed JSON, or null on any failure
function getJson(url, callback) {
    var finished = false;
    function finish(json) {
        if (finished) return;
        finished = true;
        callback(json);
    }
    var xhr = new XMLHttpRequest();
    xhr.onload = function() {
        var json = null;
        if (xhr.status === 200) {
            try {
                json = JSON.parse(xhr.responseText);
            } catch (e) {
                console.log('Not JSON: ' + url);
            }
        } else {
            console.log('HTTP ' + xhr.status + ': ' + url);
        }
        finish(json);
    };
    xhr.onerror = function() { console.log('Network error: ' + url); finish(null); };
    xhr.ontimeout = function() { console.log('Timed out: ' + url); finish(null); };
    try {
        xhr.open('GET', url);
        xhr.timeout = 15000;
        xhr.send();
    } catch (e) {
        console.log('Request failed: ' + url);
        finish(null);
    }
}

// mm/h -> one byte in tenths of mm/h (0 = dry, 254 = 25.4 mm/h or more)
function encode(mmPerHour) {
    if (!(mmPerHour >= 0.1)) return 0;
    return Math.min(254, Math.round(mmPerHour * 10));
}

function isNumber(x) {
    return typeof x === 'number' && isFinite(x);
}

/*
Each source is parsed on its own and anything unexpected is skipped, so if
Buienalarm's undocumented endpoint changes shape, starts failing or goes away,
we lose only the nowcast and Open-Meteo still covers all 12 hours.
*/

// Buienalarm: { data: [{ timestamp (s), precipitationrate (mm/h) }] }
// -> { slot start in ms: mm/h }, plus how many points were usable
function parseNowcast(nowcast) {
    var bySlot = {};
    var count = 0;
    try {
        var data = nowcast && nowcast.data;
        if (!Array.isArray(data)) return { bySlot: bySlot, count: 0 };
        data.forEach(function(f) {
            if (f && isNumber(f.timestamp) && isNumber(f.precipitationrate)) {
                // Snap to the nearest step of our 5-minute grid, in case its steps drift
                bySlot[Math.round(f.timestamp * 1000 / SLOT_MS) * SLOT_MS] = f.precipitationrate;
                count++;
            }
        });
    } catch (e) {
        console.log('Ignoring unreadable nowcast: ' + e);
        return { bySlot: {}, count: 0 };
    }
    return { bySlot: bySlot, count: count };
}

// Open-Meteo: { minutely_15: { time: [s], precipitation: [mm] } }. Each
// value is the total for the 15 minutes that *end* at its timestamp.
// -> [{ start, end (ms), value (mm/h) }]
function parseModel(model) {
    var ranges = [];
    try {
        var m15 = model && model.minutely_15;
        var times = m15 && m15.time;
        var amounts = m15 && m15.precipitation;
        if (!Array.isArray(times) || !Array.isArray(amounts)) return ranges;
        var perHour = HOUR_MS / MODEL_STEP_MS;
        for (var m = 0; m < times.length; m++) {
            if (!isNumber(times[m]) || !isNumber(amounts[m])) continue;
            var end = times[m] * 1000;
            ranges.push({ start: end - MODEL_STEP_MS, end: end, value: amounts[m] * perHour });
        }
    } catch (e) {
        console.log('Ignoring unreadable model forecast: ' + e);
        return [];
    }
    return ranges;
}

// Merges both forecasts into NUM_SLOTS bytes starting at startMs
function buildSeries(startMs, nowcastBySlot, modelRanges) {
    var series = [];
    for (var i = 0; i < NUM_SLOTS; i++) {
        var t = startMs + i * SLOT_MS;
        var value = 0;
        if (nowcastBySlot.hasOwnProperty(t)) {
            value = nowcastBySlot[t];
        } else {
            for (var j = 0; j < modelRanges.length; j++) {
                if (t >= modelRanges[j].start && t < modelRanges[j].end) {
                    value = modelRanges[j].value;
                    break;
                }
            }
        }
        series.push(encode(value));
    }
    return series;
}

function demoSeries(scenario) {
    var mm = [];
    for (var i = 0; i < NUM_SLOTS; i++) mm.push(0);
    function fill(from, to, peak) {
        for (var k = from; k < to && k < NUM_SLOTS; k++) {
            var x = (k - from) / Math.max(1, to - from - 1);
            mm[k] = peak * (0.25 + 0.75 * Math.sin(Math.PI * x));
        }
    }
    if (scenario === 'soon') { fill(5, 26, 4.5); fill(40, 52, 0.6); fill(110, 124, 2.3); }
    if (scenario === 'raining') { fill(0, 30, 2.5); fill(90, 100, 6); }
    if (scenario === 'later') { fill(70, 95, 1.8); }
    if (scenario === 'corners') {
        // Edges on and next to each corner of the dial (10:30, 1:30, 4:30, 7:30)
        var d = new Date(Math.floor(Date.now() / SLOT_MS) * SLOT_MS);
        var dial = (d.getHours() % 12) * 60 + d.getMinutes();
        var c = (((630 - dial) % 720) + 720) % 720 / 5;
        var flat = function (from, to, value) {
            for (var k = from; k < to; k++) mm[((k % NUM_SLOTS) + NUM_SLOTS) % NUM_SLOTS] = value;
        };
        flat(c - 6, c, 0.5);               // ends exactly on the top-left corner
        flat(c + 36, c + 42, 2);           // starts exactly on the top-right corner
        flat(c + 66, c + 72, 0.5);         // changes intensity on the bottom-right
        flat(c + 72, c + 78, 6);
        flat(c + 102, c + 114, 2);         // runs straight through the bottom-left
    }
    return mm.map(encode);
}

/*
Sunrise and sunset, for switching to the dark theme at night. This is the
standard NOAA-style approximation (as used by SunCalc), accurate to about a
minute, which is plenty for picking a color theme.
*/
var RAD = Math.PI / 180;
var DAY_MS = 86400000;
var J1970 = 2440588;
var J2000 = 2451545;
var J0 = 0.0009;
var OBLIQUITY = RAD * 23.4397;

function sunTimes(dateMs, lat, lon) {
    var lw = RAD * -lon;
    var phi = RAD * lat;
    var d = dateMs / DAY_MS - 0.5 + J1970 - J2000;
    var n = Math.round(d - J0 - lw / (2 * Math.PI));
    var ds = J0 + lw / (2 * Math.PI) + n;
    var M = RAD * (357.5291 + 0.98560028 * ds);
    var C = RAD * (1.9148 * Math.sin(M) + 0.02 * Math.sin(2 * M) + 0.0003 * Math.sin(3 * M));
    var L = M + C + RAD * 102.9372 + Math.PI;
    var dec = Math.asin(Math.sin(OBLIQUITY) * Math.sin(L));
    var jNoon = J2000 + ds + 0.0053 * Math.sin(M) - 0.0069 * Math.sin(2 * L);
    // Sun's upper edge on the horizon, with refraction
    var cosW = (Math.sin(RAD * -0.833) - Math.sin(phi) * Math.sin(dec))
        / (Math.cos(phi) * Math.cos(dec));
    if (cosW < -1 || cosW > 1) return null; // polar day or night
    var w = Math.acos(cosW);
    var a = J0 + (w + lw) / (2 * Math.PI) + n;
    var jSet = J2000 + a + 0.0053 * Math.sin(M) - 0.0069 * Math.sin(2 * L);
    var jRise = jNoon - (jSet - jNoon);
    function toMs(j) { return (j + 0.5 - J1970) * DAY_MS; }
    return { rise: toMs(jRise), set: toMs(jSet) };
}

// Today's sunrise and sunset as minutes after local midnight
function sunDict(lat, lon) {
    var times = sunTimes(Date.now(), lat, lon);
    if (!times) return {};
    function minuteOfDay(ms) {
        var t = new Date(ms);
        return t.getHours() * 60 + t.getMinutes();
    }
    return { SUNRISE: minuteOfDay(times.rise), SUNSET: minuteOfDay(times.set) };
}

function send(dict) {
    Pebble.sendAppMessage(dict,
        function() { debug('Sent to watch: ' + Object.keys(dict).join(', ')); },
        function() { console.log('Failed to send to watch'); });
}

// source says where the coordinates came from, in words for the settings page
function fetchRain(lat, lon, source) {
    localStorage.setItem(LAST_FETCH_STORAGE_KEY,
        JSON.stringify({ lat: lat, lon: lon, source: source, time: Date.now() }));
    var nowcastUrl = NOWCAST_URL + lat.toFixed(2) + '/' + lon.toFixed(2) + '/';
    var modelUrl = MODEL_URL + '?latitude=' + lat.toFixed(2) + '&longitude=' + lon.toFixed(2)
        + '&minutely_15=precipitation&forecast_minutely_15=' + MODEL_STEPS
        + '&timeformat=unixtime&timezone=GMT';
    var useNowcast = inNowcastArea(lat, lon);
    var nowcast = null, model, pending = useNowcast ? 2 : 1;

    function done() {
        if (--pending > 0) return;
        var dict = sunDict(lat, lon);
        var now = parseNowcast(nowcast);
        var ranges = parseModel(model);
        debug('Nowcast: ' + now.count + ' points, model: ' + ranges.length + ' steps');
        if (now.count === 0 && ranges.length === 0) {
            dict.ERROR = ERROR_NETWORK;
        } else {
            var startMs = Math.floor(Date.now() / SLOT_MS) * SLOT_MS;
            dict.RAIN_START = Math.floor(startMs / 1000);
            dict.RAIN_DATA = buildSeries(startMs, now.bySlot, ranges);
        }
        send(dict);
    }

    if (useNowcast) getJson(nowcastUrl, function(json) { nowcast = json; done(); });
    getJson(modelUrl, function(json) { model = json; done(); });
}

function update() {
    if (DEMO_SCENARIO) {
        var startMs = Math.floor(Date.now() / SLOT_MS) * SLOT_MS;
        var dict = sunDict(52.37, 4.89); // Amsterdam
        dict.RAIN_START = Math.floor(startMs / 1000);
        dict.RAIN_DATA = demoSeries(DEMO_SCENARIO);
        send(dict);
        return;
    }

    if (settings().LOCATION_MODE === 'fixed') {
        updateFixedPlace();
        return;
    }

    navigator.geolocation.getCurrentPosition(
        function(pos) {
            var loc = { lat: pos.coords.latitude, lon: pos.coords.longitude };
            localStorage.setItem(LOCATION_STORAGE_KEY, JSON.stringify(loc));
            fetchRain(loc.lat, loc.lon, 'current location');
        },
        function() {
            // Fall back to the last place we knew about
            var saved = loadJson(LOCATION_STORAGE_KEY);
            if (saved && isNumber(saved.lat) && isNumber(saved.lon)) {
                fetchRain(saved.lat, saved.lon, 'last known location, current one unavailable');
            } else {
                send({ ERROR: ERROR_LOCATION });
            }
        },
        { timeout: 15000, maximumAge: 10 * 60 * 1000 }
    );
}

/*
The fixed place from the settings. It's looked up once per query and then
reused (including "not found"); if the lookup fails for lack of network, the
next update tries again.
A place saved for an older query is never used.
*/
function updateFixedPlace() {
    var query = (settings().LOCATION_NAME || '').trim();
    var place = loadJson(FIXED_PLACE_STORAGE_KEY);
    if (!query) {
        localStorage.removeItem(FIXED_PLACE_STORAGE_KEY);
        send({ ERROR: ERROR_PLACE });
        return;
    }
    if (place && place.query === query) {
        if (place.notFound) {
            send({ ERROR: ERROR_PLACE });
            return;
        }
        if (isNumber(place.lat) && isNumber(place.lon)) {
            fetchRain(place.lat, place.lon, 'fixed place: ' + place.name);
            return;
        }
    }
    lookUpPlace(query, function(found, networkFailed) {
        if (found) {
            localStorage.setItem(FIXED_PLACE_STORAGE_KEY, JSON.stringify(found));
            debug('Fixed place: ' + found.name + ' (' + found.lat + ', ' + found.lon + ')');
            fetchRain(found.lat, found.lon, 'fixed place: ' + found.name);
        } else if (networkFailed) {
            // Try again on the next update
            localStorage.removeItem(FIXED_PLACE_STORAGE_KEY);
            send({ ERROR: ERROR_NETWORK });
        } else {
            // Remember that this query wasn't found, until the setting changes
            localStorage.setItem(FIXED_PLACE_STORAGE_KEY,
                JSON.stringify({ query: query, notFound: true }));
            send({ ERROR: ERROR_PLACE });
        }
    });
}

/*
Turns the place typed in the settings into coordinates: either "lat, lon"
directly, or a town name looked up with Open-Meteo's geocoder (no key needed).
Calls back with { query, name, lat, lon }, or with null and whether that was
because the geocoder couldn't be reached (rather than not knowing the place).
*/
function lookUpPlace(query, callback) {
    var coords = query.match(/^\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*$/);
    if (coords) {
        var lat = parseFloat(coords[1]);
        var lon = parseFloat(coords[2]);
        if (Math.abs(lat) > 90 || Math.abs(lon) > 180) {
            callback(null, false);
            return;
        }
        callback({ query: query, name: lat.toFixed(2) + ', ' + lon.toFixed(2), lat: lat, lon: lon });
        return;
    }
    getJson(GEOCODE_URL + '?count=1&language=en&format=json&name=' + encodeURIComponent(query),
        function(json) {
            if (!json) {
                callback(null, true);
                return;
            }
            var hit = json.results && json.results[0];
            if (!hit || !isNumber(hit.latitude) || !isNumber(hit.longitude)) {
                callback(null, false);
                return;
            }
            var name = hit.name + (hit.admin1 && hit.admin1 !== hit.name ? ', ' + hit.admin1 : '');
            callback({ query: query, name: name, lat: hit.latitude, lon: hit.longitude });
        });
}

Pebble.addEventListener('ready', function() {
    update();
});

// The last fetch as one line of text, e.g.
// "52.37, 4.89 (current location), 1 Dec 14:32"
function describeLastFetch() {
    var f = loadJson(LAST_FETCH_STORAGE_KEY);
    if (!f || !isNumber(f.lat) || !isNumber(f.lon)) return 'No weather fetched yet.';
    var months = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun',
        'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
    var t = new Date(f.time);
    function pad(n) { return (n < 10 ? '0' : '') + n; }
    // The coordinates as sent to the forecast services (rounded to 2 decimals)
    return f.lat.toFixed(2) + ', ' + f.lon.toFixed(2) + ' (' + f.source + '), '
        + t.getDate() + ' ' + months[t.getMonth()] + ' '
        + pad(t.getHours()) + ':' + pad(t.getMinutes());
}

Pebble.addEventListener('showConfiguration', function() {
    var place = loadJson(FIXED_PLACE_STORAGE_KEY);
    clay.meta.userData = { place: place && place.name ? place.name : '', lastFetch: describeLastFetch() };
    Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function(e) {
    if (!e || !e.response) return;
    try {
        clay.getSettings(e.response); // saves them to localStorage
    } catch (err) {
        return; // closed without saving (e.g. "CANCELLED")
    }
    // The theme lives on the watch; update() looks up a new fixed place if needed
    send({ THEME_MODE: parseInt(settings().THEME_MODE, 10) || 0 });
    update();
});

// The watch asks for fresh data every few minutes while the app is open
Pebble.addEventListener('appmessage', function(e) {
    if (e.payload && e.payload.REQUEST !== undefined) {
        update();
    }
});
