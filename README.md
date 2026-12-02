# Rainin

![Rainin: rain on the clock, on Pebble Time and Pebble Time Round](store-assets/final/banner-720x320.png)

A rain clock for Pebble. The bezel shows the next 12 hours of rain laid out on a
12-hour clock face (one block per 5 minutes, like Halcyon's ruler-style ring),
and the center card tells you when rain starts or stops.

- **Data:** no API keys. The [Buienalarm](https://www.buienalarm.nl) radar
  nowcast (5-minute steps, ~2 hours ahead) is merged with
  [Open-Meteo](https://open-meteo.com)'s 15-minute forecast (its finest; native
  in Central Europe and North America, interpolated from hourly elsewhere) for
  the rest of the 12 hours on the phone, then sent to the watch as 144 one-byte
  slots. The nowcast only covers Europe, and elsewhere it answers with an
  always-dry series rather than an error, so it's only asked inside a rough
  European box (`NOWCAST_AREA`); everywhere else Open-Meteo covers all 12
  hours, and your location isn't sent to Buienalarm. Buienalarm's endpoint is the one
  its website uses and isn't a documented public API, so it could change. If
  it fails or returns something unexpected, the app quietly uses Open-Meteo
  for all 12 hours; it shows "no connection" only when both sources fail.
- **Refresh:** fetches when the app opens, then every 5 minutes while it's open.
  The last forecast is cached, so it shows something instantly. While a
  forecast is loading the center icon is animated (for up to 30 seconds), and
  right after launch the footer says how old the cached forecast is (if it's
  more than 5 minutes old) until the fresh one arrives.
- **Center icon:** current intensity while it's raining, otherwise the average
  over the next 2 hours.
- **Intensity:** light < 1 mm/h, medium 1–5 mm/h, heavy ≥ 5 mm/h (shades of
  blue on colour watches, dithering on black-and-white ones).
- **Settings** (gear icon in the Pebble phone app):
  - **Theme:** Auto (the default: dark between sunset and sunrise, worked out
    on the phone from your location), Light (orange ring, white card) or Dark
    (navy card).
  - **Location:** your phone's current location, or a fixed place. A fixed
    place can be a town name (looked up once with Open-Meteo's free geocoder)
    or coordinates like `52.37, 4.89`.
- **Bezel:** ring, pips and "now" sun follow Halcyon's geometry: positions are
  measured along the card's edges, with a pip every hour.
  A corner square belongs to the side that starts
  there, so a shower that starts or stops exactly on a corner gets its edge in
  line with the card's outline.
- **Platforms:** aplite, basalt, chalk, diorite, emery, flint, gabbro.

## Download
Available at the Pebble Appstore: https://apps.repebble.com/f6f8936b747d47f0bc9a195b

## Build

```bash
pebble build && pebble install --emulator basalt
```

To try the UI states without real rain, set `DEMO_SCENARIO` in
`src/pkjs/index.js` to `'soon'`, `'raining'`, `'later'` or `'clear'`.
`'corners'` puts the edges of showers exactly on the corners of the dial.
Set `DEBUG` to `true` to log routine progress (failures are always logged).
Keep both off for a release.

Weather icons are Pebble's timeline icons (MIT / Apache-2.0); the moon is
original. Their loading animations are ported from the PebbleOS weather app's animated forecast icons
([coredevices/pebbleos](https://github.com/coredevices/pebbleos), Apache-2.0)
in `src/c/icon_anim.c`. Bezel geometry
ported from [Halcyon](https://github.com/freakified/halcyon) by freakified
(MIT). Settings page built with [Clay](https://github.com/pebble/clay) (MIT),
vendored in `src/pkjs/vendor/`. Weather data by
[Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0). Full credits and
licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Licence

MIT, see [LICENSE](LICENSE). Adapted third-party parts keep their own licences.
