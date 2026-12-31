#!/usr/bin/env bash
# Build AOL Setup + Launcher for Windows x64 and x86 with Zig's C++ frontend.
# No third-party runtime dependencies are linked; only Windows system DLLs.
set -euo pipefail

cd "$(dirname "$0")"
ZIG="${ZIG:-zig}"
command -v "$ZIG" >/dev/null || { echo "zig not found (set ZIG=/path/to/zig)"; exit 1; }

rm -rf dist build
mkdir -p dist build
LIBS=(-lwinhttp -lgdi32 -luser32 -lgdiplus -lshell32 -lole32 -luuid -lcomctl32)

for pair in "x86_64-windows-gnu x64" "x86-windows-gnu x86"; do
  set -- $pair
  target="$1"; suffix="$2"

  "$ZIG" rc src/launcher.rc "build/launcher-$suffix.res"
  "$ZIG" c++ -target "$target" -O2 -std=c++17 -Wl,--subsystem,windows \
    src/main.cpp "build/launcher-$suffix.res" \
    -o "dist/AOL-Launcher-$suffix.exe" "${LIBS[@]}"

  sed -e 's/Adventure of Liberty Launcher/Adventure of Liberty Setup/' \
      -e 's/AOL-Launcher/AOL-Setup/g' src/launcher.rc > "build/setup-$suffix.rc"
  # The Setup embeds the Launcher built above (same architecture, resource 203).
  echo "203 RCDATA \"../dist/AOL-Launcher-$suffix.exe\"" >> "build/setup-$suffix.rc"
  # Resource paths in launcher.rc are relative to src/; compile from there.
  cp "build/setup-$suffix.rc" src/.setup-tmp.rc
  "$ZIG" rc src/.setup-tmp.rc "build/setup-$suffix.res"
  rm -f src/.setup-tmp.rc
  "$ZIG" c++ -target "$target" -O2 -std=c++17 -DAOL_SETUP \
    -Wl,--subsystem,windows src/main.cpp "build/setup-$suffix.res" \
    -o "dist/AOL-Setup-$suffix.exe" "${LIBS[@]}"
done

cp dist/AOL-Setup-x64.exe dist/AOL-Setup.exe
cp dist/AOL-Launcher-x64.exe dist/AOL-Launcher.exe
rm -f dist/*.pdb dist/*.lib
(cd dist && sha256sum *.exe > SHA256SUMS.txt)
ls -la dist
