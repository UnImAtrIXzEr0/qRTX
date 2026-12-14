#!/bin/sh
# Renders the qRTX artwork from the SVG sources in this directory.
# Needs rsvg-convert (librsvg2-bin), ImageMagick (convert) and the DejaVu Sans font.
# The PNG/ICO results are committed, so a normal build (Linux, Windows) does not need these tools.
set -e
cd "$(dirname "$0")"
for s in 16 24 32 48 64 128 256 512; do
  rsvg-convert -w $s -h $s qrtx.svg -o qrtx-$s.png
done
convert qrtx-16.png qrtx-24.png qrtx-32.png qrtx-48.png qrtx-64.png qrtx-128.png qrtx-256.png qrtx.ico
rsvg-convert -w 640  -h 400 splash.svg -o splash.png
rsvg-convert -w 1280 -h 800 splash.svg -o splash@2x.png
rsvg-convert -w 620  -h 150 about-banner.svg -o about-banner.png
rsvg-convert -w 1240 -h 300 about-banner.svg -o about-banner@2x.png
# Line icons: one 48 px mask per icon, qRTX colours them at runtime (src/qrtxui.cc).
for f in icons/*.svg; do
  case "$f" in icons/check.svg|icons/chev-*.svg) continue;; esac
  rsvg-convert -w 48 -h 48 "$f" -o "${f%.svg}.png"
done
# Check box tick, used as is by the style sheet.
rsvg-convert -w 16 -h 16 icons/check.svg -o icons/check.png
# Spin box arrows, used as is by the style sheet.
for d in up down; do rsvg-convert -w 12 -h 12 icons/chev-$d.svg -o icons/chev-$d.png; done
