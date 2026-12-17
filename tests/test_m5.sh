#!/bin/sh
set -eu
root=$(pwd)
tmp=$(mktemp -d "$root/build/m5.XXXXXXXX")
cd "$tmp"
launcher=
cleanup() {
    if test -n "$launcher"; then
        kill -INT "$launcher" 2>/dev/null || :
        wait "$launcher" || :
    fi
    if test -f out; then cat out; fi
    rm -rf "$tmp"
}
trap cleanup EXIT
mkdir logs build
cp "$root"/build/*_worker "$root"/build/parser "$root"/build/storage build/
cp "$root/build/sync_injection" build/collector
: > empty
awk 'BEGIN {for(i=1;i<=100000;i++) print "INFO item",i}' > input

wait_for() {
    n=0
    until grep -q "$1" out; do
        n=$((n+1))
        if test "$n" -gt 300; then echo "Missing $1"; exit 1; fi
        sleep 0.01
    done
}
start() {
    : >out # Clear the previous archive path before starting the background job.
    M5_TEST=$1 sh "$root/run.sh" "$2" empty 9>&- >out 2>&1 &
    launcher=$!
    wait_for '^Archive:'
    archive=$(awk '/^Archive:/ {print $2}' out)
}
finish() {
    rc=0
    wait "$launcher" || rc=$?
    launcher=
    test "$rc" = "$1"
    grep -Fx "cleanup sem=$2/$2 mutex=$3/$3" out
    for pid in $(awk '/parent PID/{print $4+0, $7}' out); do
        test ! -e "/proc/$pid"
    done
    test -z "$(find logs -type p)"
    test -f "$archive"
}
verify_drained() {
    test "$(grep -c 'permits records=0 slots=32 .*pending=0' out)" = 3
    test "$(grep -c 'joined=2 ' out)" = 3
    test "$(grep -c 'sem_init private=1 initial=0$' out)" = 2
    grep -qx 'sem_init private=1 initial=32' out
    grep 'permits records=' out
}

for mode in mutex records slots gate; do
    start "$mode" empty
    case "$mode" in
        mutex) finish 1 0 0; grep -q 'pthread_mutex_init' out ;;
        records) finish 1 0 1 ;;
        slots) finish 1 1 1 ;;
        gate) finish 1 2 1 ;;
    esac
    if test "$mode" != mutex; then grep -q 'sem_init:' out; fi
    echo "PASS $mode initialization failure rollback and worker cleanup"
done

start full input
wait_for 'blocked on slots'
kill -INT "$launcher"
wait_for 'interrupt relayed'
touch "$(dirname "$archive")/release"
finish 0 3 1
verify_drained
grep -E '^Collector joined=2 capacity=32 peak=32 waits=[1-9]' out
count=$(wc -l < "$archive")
test "$count" -gt 32 && test "$count" -lt 100000
grep -Fx "Collector sent=$count filtered=0 pending=0" out
awk -F'|' '$1!="A-" NR || $4!="INFO item " NR {exit 1}' "$archive"
echo "PASS SIGINT with producer waiting for slots, exact accepted prefix archived"

mkfifo feed
exec 9<>feed
export FEED="$tmp/feed" WORKER="$root/build/collector_worker"
cat > build/collector_worker <<'WORKER'
#!/bin/sh
export B7_SOURCE_A="$FEED"
exec "$WORKER" "$@"
WORKER
start empty empty
wait_for 'blocked on records'
kill -INT "$launcher"
wait_for 'unprocessed'
finish 0 3 1
verify_drained
test ! -s "$archive"
echo "PASS SIGINT with consumer waiting for records, EOF and zero pending"

# Force a known cache hit while the pipeline is live.
start context empty
wait_for 'Storage parent PID'
storage=$(awk '/Storage parent PID/{print $4+0}' out)
printf 'INFO prior\n' >&9
for n in $(seq 1 100); do
    kill -USR2 "$storage"
    if grep -q 'Storage flushed=1' out; then break; fi
    sleep 0.02
done
grep -q 'Storage flushed=1' out
printf 'CRITICAL next\n' >&9
exec 9>&-
finish 0 3 1
grep -Fx 'Alert context previous_id=A-1 severity=INFO' out
grep -q 'ALERT CRITICAL id=A-2' out
test "$(wc -l < "$archive")" = 2
echo "PASS live cache lookup by Alert after Archive insert"
: >out
