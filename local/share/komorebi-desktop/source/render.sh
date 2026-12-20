#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p lighting
g++ -std=c++20 -O2 render.cpp -o render $(pkg-config --cflags --libs cairo)
./render "${1:-$HOME/.local/share/komorebi-desktop/sunset.png}"
for p in night day dawn sunset; do
 ffmpeg -y -loglevel error -threads 2 -i lighting/$p.png -vf 'gblur=sigma=17:steps=3,format=rgb24' -frames:v 1 -threads 2 lighting/lock-$p.png
 ffmpeg -y -loglevel error -threads 2 -i lighting/$p.png -vf 'crop=440:356:740:60,gblur=sigma=14:steps=2,format=rgb24' -frames:v 1 -threads 2 lighting/glass-$p.png
done
