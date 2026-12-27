#!/bin/bash
# tools/survey.sh FIRST LAST ARGS...: those missions (15 at most) for 24 s, with ARGS
cd "$(dirname "$0")/.." || exit 1
a=$1 b=$2; shift 2; c=(); for t in $(seq 4000 1500 20000); do c+=(--key ESCAPE@$t --click 600,300@$((t+700))); done
for m in $(seq $a $b); do STATES=work/m1 tools/run.sh v$m --state -2@2000 --mission $m@2500 "${c[@]}" "$@" --quit 27000 2>&1 | grep -v "exit 0" & done; wait
