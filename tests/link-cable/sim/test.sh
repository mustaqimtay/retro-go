#!/bin/bash
# test.sh <build dir> <rom> <red.sram> <blue.sram>   Trades and battles under different radio conditions.
# Expects the two test saves (RED: #158 #251, BLUE: #155 #19). Output goes to <build dir>/out.
b=$1; rom=$2; red=$3; blue=$4; s=$(cd "$(dirname "$0")" && pwd)/scripts; mkdir -p "$b/out"
one() { # name script args...
    n=$1; k=$2; shift 2
    "$b/gblink-sim" "$rom" "$red" "$blue" "$s/$k.txt" "$b/out/$n-" limit=700 "$@" 2>&1 | grep -v gnuboy > "$b/out/$n.log"
    if [ $k = trade ]; then
        grep -q '^\[RED\] dcd7: 02 9e 13 ff' "$b/out/$n.log" && grep -q '^\[BLUE\] dcd7: 02 9b fb ff' "$b/out/$n.log" && r=PASS || r=FAIL
        d=""
    else
        # RED's view of each turn must equal BLUE's view with the sides swapped, and only one side may win
        sed -nE 's/^\[RED\] turn ([0-9]+) mine (.*) theirs (.*)/\1 \2 \3/p' "$b/out/$n.log" > "$b/out/$n.r"
        sed -nE 's/^\[BLUE\] turn ([0-9]+) mine (.*) theirs (.*)/\1 \3 \2/p' "$b/out/$n.log" > "$b/out/$n.b"
        w=$(sed -nE 's/.*battle over, result=([0-9]+).*/\1/p' "$b/out/$n.log" | sort | tr -d '\n')
        [ -s "$b/out/$n.r" ] && cmp -s "$b/out/$n.r" "$b/out/$n.b" && [ "$w" = 01 ] && r=PASS || r=FAIL
        d="$(wc -l < "$b/out/$n.r" | tr -d ' ') turns, "
    fi
    echo "$r $k $n [$*] ${d}$(sed -nE 's/^radio: ([0-9]+) packets, ([0-9]+) lost.*simulated ([0-9]+) s.*/\2 of \1 lost, \3 s/p' "$b/out/$n.log") $(grep -h 'bytes sent' "$b/out/$n.log" | tail -2 | sed -nE 's/.*timeouts=([0-9]+) avg=([0-9.]+)ms max=([0-9.]+)ms/\1 dropouts, avg \2 max \3 ms/p' | grep -v 'avg 0.0' | head -1)"
}
j=0; for k in trade battle; do while read -r n a; do
    one $k-$n $k $a & j=$((j+1)); [ $((j % 8)) = 0 ] && wait
done <<'L'
clean seed=1
loss1 loss=0.01 dup=0.01 seed=2
loss5 loss=0.05 dup=0.02 seed=3
loss10 loss=0.10 dup=0.05 seed=4
loss20 loss=0.20 dup=0.05 seed=5
loss30 loss=0.30 dup=0.05 seed=6
jitter loss=0.05 jitter=5000 seed=7
slow delay=8000 jitter=4000 seed=8
drift loss=0.05 skew=5000 seed=9
cut1s loss=0.02 cut=110 cutlen=1 seed=10
cut10s loss=0.02 cut=110 cutlen=10 seed=11
burst busy=0.1 loss=0.02 seed=12
busy busy=0.95 loss=0.05 seed=13
L
done; wait
