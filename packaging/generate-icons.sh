#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SVG_FILE="$ROOT_DIR/assets/win11-task-manager.svg"
ICON_ROOT="$ROOT_DIR/assets/icons/hicolor"
SIZES=(16 32 48 64 128 256)

if [[ ! -f "$SVG_FILE" ]]; then
    echo "Error: SVG source not found: $SVG_FILE" >&2
    exit 1
fi

render_png() {
    local size="$1"
    local out_file="$2"
    if command -v rsvg-convert >/dev/null 2>&1; then
        rsvg-convert -w "$size" -h "$size" "$SVG_FILE" -o "$out_file"
    elif command -v inkscape >/dev/null 2>&1; then
        if inkscape --version 2>/dev/null | grep -qE 'Inkscape 0\.'; then
            inkscape -z -e "$out_file" -w "$size" -h "$size" "$SVG_FILE" >/dev/null 2>&1
        else
            inkscape "$SVG_FILE" --export-type=png --export-filename="$out_file" -w "$size" -h "$size" >/dev/null 2>&1
        fi
    elif command -v convert >/dev/null 2>&1; then
        convert -background none -resize "${size}x${size}" "$SVG_FILE" "$out_file"
    else
        echo "Error: need rsvg-convert, inkscape, or ImageMagick convert to render PNG icons." >&2
        exit 1
    fi
}

for size in "${SIZES[@]}"; do
    out_dir="$ICON_ROOT/${size}x${size}/apps"
    mkdir -p "$out_dir"
    out_file="$out_dir/win11-task-manager.png"
    render_png "$size" "$out_file"
    echo "Generated $out_file"
done
