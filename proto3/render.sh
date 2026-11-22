#!/bin/sh
# Renders every C7S-Loader screen mockup to a 1920x1080 PNG with headless Chrome.
cd "$(dirname "$0")"
CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
SCREENS="send send-empty send-countdown send-sending send-result \
live live-carry connect menu menu-settings \
ldn-1-start ldn-2-scanning ldn-3-lobbies ldn-4-joining ldn-5-payload ldn-5b-actions \
ldn-6-injecting ldn-7-done ldn-8-error ldn-9-leave \
js-1-noloader js-2-scanning js-3-ready js-4-sending js-5-done js-6-error js-7-empty \
00-controls"
for s in $SCREENS; do
  "$CHROME" --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 \
    --allow-file-access-from-files --window-size=1920,1080 --virtual-time-budget=1500 \
    --screenshot="$PWD/$s.png" "file://$PWD/src/app.html?s=$s" >/dev/null 2>&1
  echo "$s.png"
done
