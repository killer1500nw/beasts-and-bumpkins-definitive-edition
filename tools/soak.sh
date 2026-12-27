#!/bin/bash
# tools/soak.sh SECONDS MODE:MISSION...: each played by two copies at 4x with random clicks
cd "$(dirname "$0")/.." || exit 1
s=$1; shift; export STATES=$PWD/work/m1
c=(); for t in $(seq 4500 1500 15000); do c+=(--key ESCAPE@$t --click 600,300@$((t+700))); done
for mm in "$@"; do mode=${mm%%:*} m=${mm##*:}
  tools/net2.sh k$m $((47800+m)) $mode $s "--speed 400 --mission $m@3000 ${c[*]} $(python tools/clicks.py ${SEED}${m}1 17000 $((s*1000-3000)))" "${c[*]} $(python tools/clicks.py ${SEED}${m}2 17000 $((s*1000-3000)))" > work/k$m.txt 2>&1 &
done; wait
for mm in "$@"; do m=${mm##*:}; echo "== mission $m: $(grep "^sums\|^orders" work/k$m.txt | tr '\n' ' ') drift $(grep -c 'out of step' work/k$m.txt) faults $(cat work/runs/k$m-?/run.log | grep -c 'fault\|watchdog\]')  $(grep -h '^\[wait' work/runs/k$m-b/run.log | tail -1)"; grep "^[<>]" work/k$m.txt | head -3; done
