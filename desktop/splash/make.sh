#!/bin/bash
set -euo pipefail
rm -rf "$2"; cp -r "$1" "$2"; cd "$2"
sed -i 's/ply_console_viewer_hide (display->console_viewer);/if (display->console_viewer != NULL) &/' script-lib-sprite.c
sed -i '/#include "config.h"/d' *.c
for s in *.script; do python3 generate_script_string_header.py "$s" > "$s.h"; done
