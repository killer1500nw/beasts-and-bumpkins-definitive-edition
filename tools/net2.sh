#!/bin/bash
# tools/net2.sh NAME PORT MODE SECONDS "HOST ARGS" "JOIN ARGS": two copies on this
# PC, the second joins from its title screen; then their sums are compared.
cd "$(dirname "$0")/.." || exit 1
n=$1 port=$2 mode=$3 s=$4
export STATES=${STATES:-$PWD/work/ws}
tools/run.sh $n-a --net-host $port --net-mode $mode --net-name Ann --net-log ${DUMP:+--net-dump SHOT/w.bin} --state -2@2000 $5 --shot SHOT/9.bmp@$((s*1000-1500)) --quit $((s*1000)) &
tools/run.sh $n-b --net-join 127.0.0.1:${VIA:-$port} --net-name Bob --net-log ${DUMP:+--net-dump SHOT/w.bin} $6 --shot SHOT/9.bmp@$((s*1000-2500)) --quit $((s*1000-1000)) &
wait
grep '^\[sum\]' work/runs/$n-a/run.log > work/runs/$n-a.sum; grep '^\[sum\]' work/runs/$n-b/run.log > work/runs/$n-b.sum
python - work/runs/$n-a.sum work/runs/$n-b.sum <<'P'
import sys
a,b=[{tuple(l.split()[1:3]):l.split()[3] for l in open(f)} for f in sys.argv[1:]]
c=[k for k in a if k in b]; bad=[k for k in c if a[k]!=b[k]]
print('sums: %d and %d, %d in common, %d differ%s'%(len(a),len(b),len(c),len(bad),' first '+str(min(bad,key=lambda k:(int(k[0]),int(k[1])))) if bad else ''))
P
diff <(grep '^\[order\]' work/runs/$n-a/run.log) <(grep '^\[order\]' work/runs/$n-b/run.log) | head -5; echo "orders: $(grep -c '^\[order\]' work/runs/$n-a/run.log) $(grep -c '^\[order\]' work/runs/$n-b/run.log)"
grep -h "^\[net\]\|fault\|watchdog" work/runs/$n-a/run.log | head -20; echo --; grep -h "^\[net\]\|fault\|watchdog" work/runs/$n-b/run.log | head -20
