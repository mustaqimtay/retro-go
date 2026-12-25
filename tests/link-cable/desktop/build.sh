#!/bin/bash
# build.sh <build dir>   Needs SDL2.
set -e
cd "$(dirname "$0")/../../.."; mkdir -p "$1/obj"; o=$(cd "$1" && pwd)
flags="-O1 -g -w -fsanitize=address,undefined -fno-sanitize=alignment,shift,bounds,pointer-overflow -DRG_TARGET_SDL2 -DRETRO_GO -DCJSON_HIDE_SYMBOLS -DSDL_MAIN_HANDLED=1 -DRG_BUILD_INFO=\"SDL2\" -DGB_LINK
 $(sdl2-config --cflags) -I$(sdl2-config --prefix)/include -include stdlib.h -Icomponents/retro-go -Icomponents/retro-go/libs/cJSON -Icomponents/retro-go/libs/lodepng -Icomponents/retro-go/libs/miniz -Iretro-core/components/gnuboy -Iretro-core/main -Itests/link-cable/sim"
for f in components/retro-go/*.c components/retro-go/drivers/audio/*.c components/retro-go/fonts/*.c components/retro-go/libs/{cJSON,lodepng,miniz}/*.c \
    retro-core/components/gnuboy/*.c retro-core/main/{main_gbc,link_cable,link_radio}.c tests/link-cable/desktop/desktop.c; do
    x=""
    case $f in
        */rg_input.c) x="-DSDL_GetKeyboardState=desktop_keys -include SDL2/SDL.h" ;;
        */rg_display.c) x="-DSDL_UpdateWindowSurface=desktop_present -include SDL2/SDL.h" ;;
        */rg_system.c) x="-O0" ;; # its desktop message queue spins on a plain variable, which the optimizer breaks
        */audio/sdl2.c) x="-Drg_usleep=desktop_sleep" ;;
        */main_gbc.c) x="-Dgnuboy_run=desktop_gnuboy_run" ;;
    esac
    echo "$x -c $f -o $o/obj/$(echo "$f" | tr / _).o"
done | xargs -P 8 -L 1 clang $flags
clang -fsanitize=address,undefined "$o"/obj/*.o $(sdl2-config --libs) -o "$o/retro-go-link"
# Homebrew's SDL2 loads SDL3 at run time and can't find it under the address sanitizer unless it's next to us
sdl3=$(sdl2-config --prefix)/lib/libSDL3.dylib; if [ -e "$sdl3" ]; then ln -sf "$sdl3" "$o/"; fi
echo "built $o/retro-go-link"
