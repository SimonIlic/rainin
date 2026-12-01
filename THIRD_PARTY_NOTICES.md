# Third-party notices

Rainin's own code is under the MIT licence (see `LICENSE`). It also contains
or adapts the following, which keep their own licences.

## Weather icons

`resources/Pebble_50x50_Sunny_day.pdc`, `Pebble_50x50_Light_rain.pdc`,
`Pebble_50x50_Heavy_rain.pdc` and `Pebble_50x50_Generic_weather.pdc` are
Pebble's timeline weather icons:

- © 2015 Pebble Technology, MIT licence, as distributed in
  [pebble-examples/cards-example](https://github.com/pebble-examples/cards-example)
  (obtained via [Instaweather](https://github.com/drkitt/instaweather), MIT).
- The same artwork is in PebbleOS
  ([coredevices/pebbleos](https://github.com/coredevices/pebbleos),
  `resources/normal/base/images/`), © Google LLC, Apache-2.0. The sun was
  re-converted from that SVG.

`resources/Pebble_50x50_Moon.pdc` is original to Rainin (MIT).

## Icon loading animations: PebbleOS (Apache-2.0)

`src/c/icon_anim.c` adapts the animated forecast icons from the PebbleOS
weather app (`pebble/apps/system/weather/forecast_list.c`), © 2026 Core Devices
LLC, Apache License 2.0. The changes are described at the top of the file.
Full licence text: `licenses/Apache-2.0.txt`.

## Bezel geometry: Halcyon (MIT)

The ring, pips and "now" marker geometry in `src/c/draw.c` follow
[Halcyon](https://github.com/freakified/halcyon) by freakified, MIT licence.
Full licence text: `licenses/Halcyon-MIT.txt`.

## Settings page: Clay (MIT)

`src/pkjs/vendor/clay.js` is [Clay](https://github.com/pebble/clay) 1.0.4,
© 2016 Pebble Technology, MIT licence. Full licence text:
`src/pkjs/vendor/CLAY-LICENSE`.

## Data

- Forecast and place search: [Open-Meteo](https://open-meteo.com/), data under
  CC BY 4.0. "Weather data by Open-Meteo.com."
- Radar nowcast (Europe): [Buienalarm](https://www.buienalarm.nl) (Infoplaza).
  The endpoint is the one Buienalarm's website uses, not a documented public API.

"Pebble" is a trademark of its owner. Rainin is an independent app and is not
affiliated with or endorsed by Core Devices or Rebble.
