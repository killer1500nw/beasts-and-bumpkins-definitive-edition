#!/bin/bash
# tools/st.sh NAME WIDTH ARGS...: tools/run.sh from the test save state
n=$1 w=$2; shift 2; cd "$(dirname "$0")/.."; STATES="$PWD/work/ws" timeout 55 tools/run.sh $n --width $w --state -2@2000 "$@"
