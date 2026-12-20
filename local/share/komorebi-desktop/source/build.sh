#!/bin/bash
set -eu
cd "$(dirname "$0")"
for layer in layer viewporter xdg; do
  case "$layer" in
    layer) xml=layer.xml;;
    viewporter) xml=/usr/share/wayland-protocols/stable/viewporter/viewporter.xml;;
    xdg) xml=/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml;;
  esac
  wayland-scanner client-header "$xml" "$layer.h"
  wayland-scanner private-code "$xml" "$layer.c"
  gcc -O2 -c "$layer.c"
done
sed -i "s/namespace/layer_namespace/g" layer.h
g++ -std=c++20 -Wall -Wno-misleading-indentation -O2 -o scenery.new scenery.cpp layer.o xdg.o viewporter.o $(pkg-config --libs --cflags cairo gio-unix-2.0 libpulse-mainloop-glib json-c wayland-client)
mv scenery.new scenery
