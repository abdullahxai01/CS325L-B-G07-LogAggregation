#!/bin/sh
set -eu
export LC_ALL=C
root=$(pwd)
tmp=$(mktemp -d "$root/build/m2.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir logs
mkdir build
for module in collector parser storage; do
    cp "$root/build/$module" "$root/build/${module}_worker" build/
done
ln -s "$root/samples" samples

# Verify the actual descriptor used for stdout, then exceed pipe capacity.
for module in collector parser storage; do
    cp "build/$module" .
    cat > "${module}_worker" <<'WORKER'
#!/bin/sh
case $(readlink /proc/$$/fd/1) in pipe:*) ;; *) exit 2;; esac
awk 'BEGIN {for(i=1;i<=20000;i++) print "worker output", i}'
WORKER
    chmod +x "${module}_worker"
    timeout 10 "./$module" > out
    test "$(grep -c '^worker output ' out)" = 20000
done
echo "PASS three anonymous pipes and drain before wait"

pipeline() {
    timeout 15 sh "$root/run.sh" "$@" > out
    archive=$(awk '/^Archive:/ {print $2}' out)
    test "$(stat -c %a "$(dirname "$archive")")" = 700
    test "$(stat -c %a "$archive")" = 600
    test -z "$(find logs -type p)"
}
pipeline
grep -Fx 'Status queue=0 stored=4 error=none' out
test "$(wc -l < "$archive")" = 4
sed -E 's/\|[0-9]+\|/|/' "$archive" > actual
cat > expected <<'DATA'
A-1|INFO|INFO service started
A-2|WARN|WARN disk \| cache
B-3|ERROR|ERROR read failed
B-4|INFO|INFO path C:\\data
DATA
diff -u expected actual
echo "PASS raw_logs, parsed_logs, pipeline_status, two sources, archive and cleanup"

: > empty
pipeline empty empty
test ! -s "$archive"
grep -Fx 'Status queue=0 stored=0 error=none' out
awk 'BEGIN {for(i=1;i<=500;i++) printf "INFO %03500d\n", i}' > large
pipeline large large
test "$(wc -l < "$archive")" = 1000
grep -Fx 'Status queue=0 stored=1000 error=none' out
echo "PASS empty EOF, long valid records and FIFO backpressure"

expect_error() {
    pattern=$1
    shift
    status=0
    timeout 12 "$@" > out 2>&1 || status=$?
    test "$status" = 1
    grep -Fq "$pattern" out
}
awk 'BEGIN {printf "%05000d\n", 1}' > huge
expect_error 'record too long' sh "$root/run.sh" huge empty
printf 'A|1|bad\\z\n' > malformed
expect_error 'bad escape' build/parser_worker --pipeline < malformed
printf 'no newline' > truncated
expect_error 'truncated record' build/storage_worker --pipeline < truncated
test -z "$(find logs -type p)"
echo "PASS oversized, malformed and truncated records"

# Inspect each incoming FIFO while its owner is running, before forwarding
# execution to the real worker. Only temporary copies are modified.
for module in collector parser storage; do
    cat > "build/${module}_worker" <<'WORKER'
#!/bin/sh
set -eu
case "$0" in
    *collector_worker) fifo=pipeline_status ;;
    *parser_worker) fifo=raw_logs ;;
    *storage_worker) fifo=parsed_logs ;;
esac
test -p "$fifo"
test "$(stat -c %a "$fifo")" = 600
exec "$REAL_BUILD/$(basename "$0")" "$@"
WORKER
done
export REAL_BUILD="$root/build"
pipeline
grep -Fx 'Status queue=0 stored=4 error=none' out
cat > build/storage_worker <<'WORKER'
#!/bin/sh
"$REAL_BUILD/storage_worker" "$@"
exit 42
WORKER
expect_error 'error=storage failed' sh "$root/run.sh"
test -z "$(find logs -type p)"
echo "PASS live FIFO names, permissions and storage error feedback"

mkdir -m 700 private
cd private
ln -s ../expected parsed_logs
expect_error 'unsafe IPC path' "$root/build/parser" --pipeline
test -L parsed_logs && test ! -e raw_logs
echo keep > raw_logs
expect_error 'File exists' "$root/build/parser" --pipeline
grep -qx keep raw_logs
mkdir -m 700 isolated
cd isolated
expect_error 'FIFO startup timeout' "$root/build/collector" --pipeline 2>/dev/null || exit 1
test ! -e pipeline_status
echo "PASS unsafe paths, existing file preservation and bounded missing peer"
