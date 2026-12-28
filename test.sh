#!/usr/bin/env bash
# Every check of the mod, side by side: its three tests, the build with HellForge's own flags, and the shipped DLL's text.
# `./test.sh all` also builds and tests the modified editor (build-editor.sh). It deletes nothing.
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
out="$(mktemp -d "${TMPDIR:-/tmp}/editor-sync.XXXXXX")"
src=install/mods/editor-sync/src
plain="$src/preset.cpp $src/merge.cpp $src/lobby.cpp $src/wire.cpp"
c="c++ -std=c++17 -Wall -Werror -fsanitize=address,undefined"

lobby() { $c test/editor_sync_test.cpp $plain -o "$out/lobby" && "$out/lobby"; }
panel() { $c "-D__declspec(x)=" -I../native/mod-sdk -I$src test/panel_test.cpp $src/panel*.cpp $src/ui.cpp $plain -o "$out/panel" && "$out/panel"; }
link() { $c "-D__declspec(x)=" -Itest/stand-in -I../native/mod-sdk -I$src test/link_test.cpp $src/editor_link.cpp $src/preset.cpp -o "$out/link" && "$out/link"; }
mod()
{
  ../tools/zig-linux/zig c++ -std=c++17 -target x86_64-windows-gnu -shared -O2 -Wall -Werror -Wno-unused-parameter -s \
    -I../native/mod-sdk $src/*.cpp -o "$out/editor_sync.dll" || return 1
  ! grep -aqiE '/home/|\\users\\' "$out/editor_sync.dll" install/app/bundled-mods/hellforge-editor/hellforge_editor.dll || { echo "FAIL a DLL holds a home path"; return 1; }
}
header() { cmp ../native/mod-sdk/hellforge_editor.h $src/hellforge_editor.h; }
editor() { ./build-editor.sh; }

checks=(lobby panel link mod header)
[ "${1:-}" = all ] && checks+=(editor)
declare -A pids
for check in "${checks[@]}"; do $check > "$out/$check.log" 2>&1 & pids[$check]=$!; done
failed=0
for check in "${checks[@]}"; do
  if wait "${pids[$check]}"; then echo "ok   $check ($(grep -cE '^ *ok ' "$out/$check.log") checks)"
  else failed=1; echo "FAIL $check"; grep -vE '^ *ok ' "$out/$check.log" | head -60; fi
done
echo "Logs: $out"
exit $failed
