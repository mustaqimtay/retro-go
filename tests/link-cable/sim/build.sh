#!/bin/bash
# build.sh <build dir>   Builds the simulator from the emulator and link code in this repo.
set -e
here=$(cd "$(dirname "$0")" && pwd); gb="$here/../../../retro-core/components/gnuboy"; out=$1; mkdir -p "$out"
clang -O2 -w -dynamiclib -DGB_LINK -DGB_LINK_SIM -I"$gb" -I"$here" "$gb"/*.c "$here/core.c" -o "$out/core0.dylib"
cp "$out/core0.dylib" "$out/core1.dylib"
clang -O2 -Wall -I"$gb" -I"$here" "$here/main.c" -o "$out/gblink-sim"
echo "built $out/gblink-sim"
