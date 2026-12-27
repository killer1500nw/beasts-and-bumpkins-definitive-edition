#!/bin/bash
# tools/sweep.sh FIRST LAST: those missions at once (15 at most), each started
# from the state in work/m1 slot 2, videos and briefing clicked away, at 4x
cd "$(dirname "$0")/.." || exit 1
export STATES=work/m1
c=(); for t in $(seq 4000 1500 34000); do c+=(--key ESCAPE@$t --click 600,300@$((t+700))); done
for m in $(seq $1 $2); do
  tools/run.sh m$m ${SWEEP:-} --state -2@2000 --mission $m@2500 "${c[@]}" --speed 400 --shot SHOT/1.bmp@36000 --shot SHOT/2.bmp@43000 --shot SHOT/3.bmp@50000 --quit 50100 &
done; wait
