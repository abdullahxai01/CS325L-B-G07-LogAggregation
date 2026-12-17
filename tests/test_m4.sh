#!/bin/sh
set -eu
root=$(pwd)
tmp=$(mktemp -d "$root/build/m4.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir logs build
cp "$root"/build/*_worker "$root"/build/collector "$root"/build/parser "$root"/build/storage build/
: > empty
awk 'BEGIN {for (i=1;i<=6000;i++) print (i==200 ? "CRITICAL" : "INFO"),"sourceA",i}' > first
awk 'BEGIN {for (i=1;i<=6000;i++) print "WARN sourceB",i}' > second

cleanup_check() {
    test -z "$(find logs -type p)"
    for pid in $(awk '/parent PID/{print $4+0, $7}' out); do
        test ! -e "/proc/$pid"
    done
}
pipeline() {
    timeout 20 sh "$root/run.sh" "$1" "$2" >out 2>alerts || {
        cat out alerts
        exit 1
    }
    archive=$(awk '/^Archive:/ {print $2}' out)
    test -f "$archive"
    test "$(grep -c 'joined=2 capacity=32' out)" = 3
    test "$(grep -c 'permits records=0 slots=32 .*pending=0' out)" = 3
    for role in Reader Forwarder Parser Filter Alert Archive; do
        test "$(grep -c "^Thread $role .*stack=1048576$" out)" = 1
    done
    test "$(awk '/^Thread /{print $4}' out | sort -u | wc -l)" = 6
    cleanup_check
}
pipeline empty empty
test ! -s "$archive"
test ! -s alerts
echo "PASS six roles, distinct Linux TIDs, 1048576-byte stacks, joins and empty input"

large() {
    pipeline first second
    awk -F'|' '
        NR<=6000 { source="A"; i=NR; severity=(i==200 ? "CRITICAL" : "INFO") }
        NR>6000 { source="B"; i=NR-6000; severity="WARN" }
        NF!=4 || $1 != source "-" NR || $2 !~ /^[0-9]+$/ || $3!=severity ||
            $4 != severity " source" source " " i {exit 1}
        END {if (NR != 12000) exit 1}' "$archive"
    test "$(wc -l < alerts)" = 1
    grep -E '^ALERT CRITICAL id=A-200 timestamp=[0-9]+ message=CRITICAL sourceA 200$' alerts
    grep -Fx 'Collector sent=12000 filtered=0 pending=0' out
    grep -Fx 'Status queue=0 stored=12000 error=none' out
    grep -Fx 'Storage cache size=64 capacity=64' out
    grep 'joined=2 capacity=32' out
    test "$(grep -c ' processed=12000$' out)" = 3
    awk -F'peak=' '/joined=2/ {if ($2+0>32 || $2+0<1) exit 1}' out
}
for round in 1 2 3; do
    large
    echo "PASS run $round: 12000 ordered records, exact IDs/messages, one CRITICAL alert"
done
cp "$root/build/thread_injection" build/collector
large
grep -E '^Collector joined=2 capacity=32 peak=32 waits=[1-9]' out
echo "PASS slow Forwarder produced backpressure without loss"
for n in 1 2; do
    rc=0
    FAIL_CREATE=$n timeout 15 sh "$root/run.sh" first second >out 2>errors || rc=$?
    test "$rc" = 1
    grep -q "pthread_create:" errors
    grep -q "^Collector joined=$((n-1)) " out
    cleanup_check
    echo "PASS pthread_create failure $n, joined $((n-1)), children and FIFOs cleaned"
done
