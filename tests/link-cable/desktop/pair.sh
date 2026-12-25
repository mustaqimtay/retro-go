#!/bin/bash
# pair.sh <build dir> <out dir> <rom> <red.sram> <blue.sram> <script> [port] [loss %]
# Runs two consoles against each other in real time. Logs and screenshots go to <out dir>.
bin=$(cd "$1" && pwd)/retro-go-link; mkdir -p "$2"; out=$(cd "$2" && pwd); port=${7:-41000}
script=$(cd "$(dirname "$6")" && pwd)/$(basename "$6")
if [ -e "$out/RED.log" ]; then echo "$out was already used, pick a new folder"; exit 1; fi
start() { # name save own-port peer-port
    d=$out/$1/sd; mkdir -p "$d/roms/gbc" "$d/retro-go/config" "$d/retro-go/saves/gbc"
    cp "$3" "$d/roms/gbc/game.gbc"; cp "$2" "$d/retro-go/saves/gbc/game.gbc.sram"
    echo '{"BootName":"gbc","BootArgs":"./sd/roms/gbc/game.gbc"}' > "$d/retro-go/config/boot.json"
    (cd "$out/$1" && LINK_NAME=$1 LINK_PORT=$4 LINK_PEER=$5 LINK_LOSS=$6 LINK_OUT="$out/" LINK_SCRIPT="$script" \
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$bin" > "$out/$1.log" 2>&1) &
}
start RED "$4" "$3" "$port" "$((port + 1))" "${8:-0}"
start BLUE "$5" "$3" "$((port + 1))" "$port" "${8:-0}"
wait
for n in RED BLUE; do cat "$out/$n/stdout.txt" "$out/$n/stderr.txt" >> "$out/$n.log"; done
grep -hE "FAILED|TIMED OUT|ERROR|runtime error|PANIC|script done" "$out"/{RED,BLUE}.log
