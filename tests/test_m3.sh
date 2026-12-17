#!/bin/sh
set -eu
root=$(pwd)
tmp=$(mktemp -d "$root/build/m3.XXXXXXXX")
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
cp "$root"/build/collector "$root"/build/parser "$root"/build/storage build/
cp "$root"/build/*_worker build/
cp "$root/config/severity.conf" filter
export B7_FILTER="$tmp/filter"
: > empty
# Feed real workers one batch at a time. Only the test workspace uses a FIFO
# in place of the first file. Keep its writer open until we want EOF.
mkfifo feed
export B7_FEED="$tmp/feed" B7_WORKER="$root/build/collector_worker"
cat > build/collector_worker <<'WORKER'
#!/bin/sh
export B7_SOURCE_A="$B7_FEED"
exec "$B7_WORKER" "$@"
WORKER

until_true() {
    attempts=0
    until "$@"; do
        attempts=$((attempts+1))
        if test "$attempts" -ge 150; then echo "Timeout: $*" >&2; exit 1; fi
        sleep 0.02
    done
}
start() {
    exec 9<>feed
    sh "$root/run.sh" "${1:-empty}" empty 9>&- >out 2>&1 &
    launcher=$!
    for name in Collector Parser Storage; do
        until_true grep -q "^$name parent PID" out
    done
    parser=$(awk '/^Parser parent/{print $4+0}' out)
    storage=$(awk '/^Storage parent/{print $4+0}' out)
    worker=$(awk '/^Collector parent/{print $7}' out)
    archive=$(awk '/^Archive:/{print $2}' out)
    pids=$(awk '/parent PID/{print $4+0, $7}' out)
}
finish() {
    exec 9>&-
    rc=0
    wait "$launcher" || rc=$?
    launcher=
    test "$rc" = "$1"
    for pid in $pids; do test ! -e "/proc/$pid"; done
    test "$(grep -c "Collector SIGCHLD for PID $worker" out)" = 1
    test -z "$(find logs -type p)"
    test -f "$archive"
}
flush_until() {
    kill -USR2 "$storage"
    grep -qx "Storage flushed=$1" out
}

start
# All six live threads must coexist during the controlled signal workload.
for role in Reader Forwarder Parser Filter Alert Archive; do
    until_true grep -q "^Thread $role " out
    pid=$(awk -v r="$role" '$2==r {print substr($3,5)}' out)
    tid=$(awk -v r="$role" '$2==r {print substr($4,5)}' out)
    test "$pid" != "$tid"
    grep -qx "$role" "/proc/$pid/task/$tid/comm"
done
echo "PASS verified all six concurrent named pthreads in /proc"
printf 'INFO before\nWARN before\nERROR before\nCRITICAL before\nother before\n' >&9
until_true flush_until 5
test "$(wc -l < "$archive")" = 5
grep -Fq '|CRITICAL|CRITICAL before' "$archive"
grep -Fq '|UNKNOWN|other before' "$archive"
kill -0 "$launcher"
cp "$archive" before
echo ERROR > filter
kill -USR1 "$parser"
until_true grep -q 'Parser filter reloaded' out
printf 'INFO excluded\nERROR after\n' >&9
until_true flush_until 6
echo 'WARN INVALID' > filter
kill -USR1 "$parser"
until_true grep -q 'reload failed' out
printf 'WARN excluded\nERROR retained\n' >&9
until_true flush_until 7
kill -USR2 "$storage"
kill -USR2 "$storage"
test "$(wc -l < "$archive")" = 7
head -5 "$archive" | cmp before -
grep -Fq '|ERROR|ERROR after' "$archive"
grep -Fq '|ERROR|ERROR retained' "$archive"
if grep -q 'excluded' "$archive"; then exit 1; fi
kill -0 "$launcher"
finish 0
test "$(wc -l < "$archive")" = 7
grep -Fx 'Collector sent=9 filtered=2 pending=0' out
cat "$archive"
echo "PASS SIGUSR1 live ERROR-only reload and invalid rollback, SIGUSR2 live flush 5/6/7, SIGCHLD and cleanup"

cp "$root/build/flush_failure" build/storage
start
kill -USR2 "$storage"
until_true grep -q 'Storage flush failed' out
printf 'ERROR recovered\n' >&9
until_true flush_until 1
finish 1
grep -q 'error=storage failed' out
test "$(wc -l < "$archive")" = 1
cp "$root/build/storage" build/
echo "PASS injected fsync failure, continued processing and failure status"

start
kill -TERM "$worker"
finish 1
grep -q 'Collector worker terminated by signal 15' out
echo "PASS unexpected Collector exit and reaping"

# No input is available. Interrupt while all stages are waiting for IPC.
start
kill -INT "$launcher"
kill -INT "$launcher"
until_true grep -q 'unprocessed' out
finish 0
test ! -s "$archive"
echo "PASS repeated SIGINT during blocked reads, archive preserved"

start
storage_worker=$(awk '/^Storage parent/{print $7}' out)
kill -INT "$storage_worker"
until_true grep -q 'unprocessed' out
finish 0
echo "PASS worker-directed SIGINT relayed through launcher"

# Use regular files and stop only after data has crossed all three stages.
cp "$root/build/collector_worker" build/
cp "$root/config/severity.conf" filter
awk 'BEGIN {for(i=1;i<=200000;i++) print "INFO active",i}' > workload
start workload
until_true test -s "$archive"
kill -INT "$launcher"
finish 0
count=$(wc -l < "$archive")
test "$count" -gt 0 && test "$count" -lt 200000
grep -F "Collector sent=$count filtered=0 pending=0" out
grep -F "after $count records, remaining input unprocessed" out
awk -F'|' '$1 != "A-" NR || $4 != "INFO active " NR {exit 1}' "$archive"
echo "PASS active SIGINT, exact accepted prefix archived, no remaining PIDs or FIFOs"

mkdir -m 700 startup
cd startup
../build/parser --pipeline >../out 2>&1 &
launcher=$!
until_true test -p raw_logs
kill -INT "$launcher"
wait "$launcher"
launcher=
test ! -e raw_logs
grep -q 'startup interrupted' ../out
cd ..
echo "PASS SIGINT during FIFO startup"

# Hold the raw FIFO open without reading. Wait for actual queued data,
# then interrupt the Collector with no Parser to drain the pipe.
mkdir -m 700 blocked
cd blocked
mkfifo -m 600 raw_logs
exec 8<>raw_logs
B7_SOURCE_A="$tmp/workload" B7_SOURCE_B="$tmp/empty" ../build/collector --pipeline 8>&- >../out 2>&1 &
launcher=$!
until_true grep -q 'Collector parent PID' ../out
worker=$(awk '/Collector parent PID/{print $7}' ../out)
until_true awk '/^wchar:/ {ok=($2 >= 4096)} END {exit !ok}' "/proc/$launcher/io"
kill -INT "$launcher"
rc=0
wait "$launcher" || rc=$?
launcher=
exec 8>&-
test "$rc" = 1
test ! -e "/proc/$worker"
test ! -e pipeline_status
grep -q 'pending records unconfirmed' ../out
cd ..
echo "PASS interrupted full FIFO, bounded failure and child cleanup"

# Fault injection: a non-cooperative producer keeps stdout open indefinitely.
printf '#!/bin/sh\nexec sleep 30\n' > build/collector_worker
start
kill -INT "$launcher"
finish 1
grep -q 'pending records unconfirmed' out
echo "PASS bounded shutdown fallback and unconfirmed pending report"
: > out
