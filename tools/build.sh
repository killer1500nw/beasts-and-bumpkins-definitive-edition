#!/bin/bash
# tools/build.sh: build.cmd from bash, errors only
cd "$(dirname "$0")/.." || exit 1
mkdir -p work
powershell -NoProfile -Command '& cmd /c ".\build.cmd > work\build.log 2>&1"; exit $LASTEXITCODE'; r=$?
grep -E "error|unresolved|warning C|LNK" work/build.log | grep -v "native32.c" | sort -u | head -30; echo "build $r"; exit $r
