#!/usr/bin/env bash
# Builds the modified F8 editor on WSL or Linux into install/app, and on WSL runs its test:
#     ./build-editor.sh <HellForge checkout, on the branch with the editor API>
# It does what scripts/Build-Editor.ps1 does on Windows. It deletes nothing: objects go to the checkout's artifacts/editor-wsl.
# Needs, in the checkout, tools/zig-linux (Zig 0.17.0; or set ZIG) and tools/imgui/imgui-1.91.9b (the version Build-Editor.ps1 pins).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project="$(cd "${1:?Name the HellForge checkout: ./build-editor.sh <path>}" && pwd)"
[ -f "$project/native/editor/app_link.cpp" ] || { echo "$project has no editor API: check out its branch" >&2; exit 1; }
zig="${ZIG:-$project/tools/zig-linux/zig}"
imgui="$project/tools/imgui/imgui-1.91.9b"
out="$project/artifacts/editor-wsl/$(date +%Y%m%d-%H%M%S)"
[ -x "$zig" ] || { echo "Zig 0.17.0 not found at $zig" >&2; exit 1; }
[ -f "$imgui/imgui.cpp" ] || { echo "Dear ImGui 1.91.9b not found at $imgui" >&2; exit 1; }
mkdir -p "$out/test"
export ZIG_GLOBAL_CACHE_DIR="$project/artifacts/zig-cache" ZIG_LOCAL_CACHE_DIR="$project/artifacts/zig-cache"
base=(-target x86_64-windows-gnu -std=c++17 -I "$project/native/mod-sdk" -I "$imgui" -I "$imgui/backends"
  -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS "-ffile-prefix-map=$project=.")
common=("${base[@]}" -O2 -fno-exceptions -fno-rtti)
libs=(-ld3d11 -ld3d12 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -lole32 -luser32)

line='static const char* pixelShader ='
hook='extern const char* g_hellforgePixelShader; const char* pixelShader = g_hellforgePixelShader != nullptr ? g_hellforgePixelShader :'
jobs=()
for api in dx11 dx12; do
  [ "$(grep -cF "$line" "$imgui/backends/imgui_impl_$api.cpp")" = 1 ] || { echo "The HDR shader hook does not fit $api." >&2; exit 1; }
  sed "s|$line|$hook|" "$imgui/backends/imgui_impl_$api.cpp" > "$out/imgui_impl_$api.cpp"
  "$zig" c++ "${common[@]}" -w -c "$out/imgui_impl_$api.cpp" -o "$out/gfx_$api.o" & jobs+=($!)
done
"$zig" c++ "${common[@]}" -w -c "$imgui/backends/imgui_impl_win32.cpp" -o "$out/gfx_win32.o" & jobs+=($!)
for name in imgui imgui_draw imgui_tables imgui_widgets imgui_demo; do
  "$zig" c++ "${common[@]}" -w -c "$imgui/$name.cpp" -o "$out/ui_$name.o" & jobs+=($!)
done
for name in $(grep '^\$editorSources' "$project/scripts/Build-Editor.ps1" | grep -o "'[a-z_]*\.cpp'" | tr -d "'"); do
  object="ed_${name%.cpp}.o"
  [ "$name" = editor.cpp ] && object=main_editor.o
  "$zig" c++ "${common[@]}" -Wall -Werror -Wno-unused-parameter -c "$project/native/editor/$name" -o "$out/$object" & jobs+=($!)
done
for job in "${jobs[@]}"; do wait "$job" || { echo "The editor did not compile." >&2; exit 1; }; done
"$zig" c++ "${common[@]}" -shared -s "$out"/*.o "${libs[@]}" -o "$out/hellforge_editor.dll"

if command -v wslpath > /dev/null; then
  "$zig" c++ "${base[@]}" -O1 -Wall -Werror -Wno-unused-parameter "$project/native/editor/test/link_test.cpp" \
    "$out"/ed_*.o "$out"/ui_*.o "${libs[@]}" -o "$out/link_test.exe"
  (cd "$out/test" && "$out/link_test.exe" "$(wslpath -w "$out/test")")
else
  echo "Not on WSL: link_test was not run."
fi
mkdir -p "$here/install/app/bundled-mods/hellforge-editor"
cp "$out/hellforge_editor.dll" "$here/install/app/bundled-mods/hellforge-editor/hellforge_editor.dll"
echo "Built and copied into install/app."
