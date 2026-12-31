#!/bin/sh
# Puts MPFever into this user's application menu (no root). Run it again after moving the folder; --remove takes it out.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
entry="$apps/mpfever.desktop"
if [ "${1:-}" = "--remove" ]; then rm -f "$entry"; echo "Removed: $entry"; exit 0; fi
case "$here" in *[\"\\\`\$%\|\&]*) echo "add-to-menu.sh: this folder's name has a character a menu entry cannot hold: $here" >&2; exit 1 ;; esac
mkdir -p "$apps"
sed -e "s|@EXEC@|\"$here/MPFever\"|" -e "s|@ICON@|$here/mpfever.png|" "$here/mpfever.desktop" > "$entry"
echo "Added: $entry"
