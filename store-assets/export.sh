#!/bin/zsh
# Render the chosen store assets from mockups.html to PNG with headless Chrome.
# Usage: store-assets/export.sh   (serves the folder itself on a spare port)
set -e
cd "${0:A:h}"
CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
PORT=8735
python3 -m http.server $PORT --bind 127.0.0.1 >/dev/null 2>&1 &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT
sleep 1
mkdir -p final

render() { # id width height output
  "$CHROME" --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 \
    --default-background-color=00000000 --virtual-time-budget=3000 \
    --window-size=$2,$3 --screenshot="$PWD/final/$4" \
    "http://127.0.0.1:$PORT/mockups.html?export=$1" >/dev/null 2>&1
  echo "final/$4"
}

render icon-B-80 80 80 icon-small-80.png
render icon-B-144 144 144 icon-large-144.png
render banner-2 720 320 banner-720x320.png

# Store screenshots: up to 5 per platform, in listing order (the first is the
# one people see first). Named <platform>_<n>.png, as `pebble publish` expects.
rm -rf final/screenshots && mkdir -p final/screenshots
COLOUR_PICK=(light_soon dark_raining light_later dark_clear light_raining)
BW_PICK=(light_soon light_raining light_later light_clear)
for p in aplite basalt chalk diorite emery flint gabbro; do
  case $p in basalt|chalk|emery|gabbro) pick=($COLOUR_PICK) ;; *) pick=($BW_PICK) ;; esac
  n=1
  for s in $pick; do cp screenshots/${p}_${s}.png final/screenshots/${p}_$n.png; n=$((n+1)); done
done
echo "final/screenshots ($(ls final/screenshots | wc -l | tr -d ' ') files)"
