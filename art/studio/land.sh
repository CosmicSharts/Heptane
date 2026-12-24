#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
work=${1:-/build/studio/big} out=$(realpath ../../system/usr/share/heptane/wallpaper)
draw() { blender -b --factory-startup -P "$@"; }
g++ -O3 -march=native -ffast-math -std=c++20 -pthread clouds.cpp -o $work/clouds
draw skies.py -- $work 5200 $work/clouds 2 clouds clouds2
draw skies.py -- $work 0 $work/clouds 1 aurora
for n in lagoon:96 meadow:64 dunes:96 dawn:96 aurora:96; do
    draw land.py -- $work 3840 2400 ${n#*:} ${n%:*}
    python3 finish.py $work/${n%:*}.png $out/${n%:*}.jpg ${n%:*}
done
