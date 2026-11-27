#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Renders the launcher/store icons and the update-count badge variants from
# assets/images/updoit-icon-skull.svg. Needs rsvg-convert (librsvg2-bin).
# The PNGs are committed, so a normal build does not need this script.
#
#   scripts/render-icons.sh

set -eu
cd "$(dirname "$0")/.."
src=assets/images/updoit-icon-skull.svg
out=assets/images
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

rsvg-convert -w 100 -h 100 "$src" -o "$out/updoit-for-cardputer-zero_100.png"
rsvg-convert -w 80 -h 80 "$src" -o "$out/updoit-for-cardputer-zero_80.png"
cp "$out/updoit-for-cardputer-zero_100.png" "$out/updoit-for-cardputer-zero.png"
rsvg-convert -w 256 -h 256 "$src" -o "$out/updoit-store-icon.png"

# Badge variants for the launcher: 0 (no badge), then 1+, 4+, 9+, 14+, 19+ ...
# in steps of 5 up to 99+. updoit-check picks the highest threshold <= count.
badge() { # $1 = label, $2 = output name
    # Squircle sized to the label, anchored at the bottom-right corner.
    size=48 w=96
    [ "${#1}" -gt 2 ] && size=42 w=124
    # Baseline = centre + half the DejaVu Sans Bold cap height (0.73em), so the
    # digits sit optically centred; rsvg ignores dominant-baseline unevenly.
    h=84 right=244 bottom=244
    x=$((right - w)) y=$((bottom - h)) cx=$((right - w / 2)) cy=$((bottom - h / 2))
    sed "s#</svg>#<g><rect x=\"$x\" y=\"$y\" width=\"$w\" height=\"$h\" rx=\"32\" fill=\"\#e5383b\" stroke=\"\#ffffff\" stroke-width=\"7\"/><text x=\"$cx\" y=\"$((cy + size * 73 / 200))\" font-family=\"DejaVu Sans, sans-serif\" font-weight=\"bold\" font-size=\"$size\" fill=\"\#ffffff\" text-anchor=\"middle\">$1</text></g></svg>#" \
        "$src" >"$tmp/$2.svg"
    rsvg-convert -w 100 -h 100 "$tmp/$2.svg" -o "$out/badge/$2.png"
}
mkdir -p "$out/badge"
cp "$out/updoit-for-cardputer-zero_100.png" "$out/badge/updoit-badge-0.png"
rm -f "$out"/badge/updoit-badge-[1-9]*.png
for n in 1 4 $(seq 9 5 99); do
    badge "$n+" "updoit-badge-${n}plus"
done
echo "rendered icons into $out"
