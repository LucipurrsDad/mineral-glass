#!/usr/bin/env bash
# Copies the renderer, shader cores and game file the demo uses from a FabGUI
# checkout, so the demo shows exactly what FabGUI and the desktop render.
set -euo pipefail
fabgui="${1:?usage: sync-from-fabgui.sh /path/to/FabGUI}/static"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cp "$fabgui/liquidGL/fabgui-glass.js" "$here/liquidGL/"
cp "$fabgui/opalGL/opal.glsl" "$here/opalGL/"
for file in profiles.js slime-eyes.js riptide-settings.js retro-settings.js retro-games.js \
    mineral-detail-settings.js \
    mineral.glsl slime.glsl riptide.glsl retro.glsl; do
    cp "$fabgui/mineralGL/$file" "$here/mineralGL/"
done
