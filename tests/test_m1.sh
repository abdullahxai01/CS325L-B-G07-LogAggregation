#!/bin/sh
set -eu
export LC_ALL=C
unset M1_FAIL_FORK
tmp=$(mktemp -d build/test-m1.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT

fail() {
    echo "FAIL $module: $1" >&2
    cat "$tmp/output" >&2
    exit 1
}

expect() {
    grep -Fq "$1" "$tmp/output" || fail "missing $1"
}

# Use copies so failure tests never replace the actual worker binaries.
expect_failure() {
    if "$tmp/$module" >"$tmp/output" 2>&1; then
        fail "expected failure"
    fi
    expect "$1"
    expect "Verified EINTR retry and reaping"
}

for module in collector parser storage; do
    case "$module" in collector) srcdir=module1-zohaib;; parser) srcdir=module2-yasir;; esac
    if [ "$module" = storage ]; then srcdir="module3-242788"; fi
    "build/$module" >"$tmp/output" 2>&1 || fail "normal run"
    child=$(awk '/parent PID/ {print $7}' "$tmp/output")
    awk '/parent PID/ {if ($4+0 > 0 && $7+0 > 0 && $4+0 != $7+0) ok=1}
         END {exit !ok}' "$tmp/output" || fail "invalid parent or child PID"
    expect "worker PID $child,"
    expect "worker exited with status 0"

    # Only the test parent links the simulated system call failures.
    $CXX $CPPFLAGS $CXXFLAGS "$srcdir/$module.cpp" build/process.o build/ipc.o build/signals.o build/threads.o build/queue.o build/sync.o build/scheduling.o tests/process_checks.cpp \
        -Wl,--wrap=fork,--wrap=waitpid -o "$tmp/$module"
    if M1_FAIL_FORK=1 "$tmp/$module" >"$tmp/output" 2>&1; then
        fail "fork failure ignored"
    fi
    expect "fork:"

    worker="$tmp/${module}_worker"
    expect_failure "worker exited with status 127"
    expect "${module}_worker: No such file or directory"

    printf '%s\n' '#!/bin/sh' 'exit 42' >"$worker"
    chmod +x "$worker"
    expect_failure "worker exited with status 42"

    printf '%s\n' '#!/bin/sh' 'kill -TERM $$' >"$worker"
    expect_failure "worker terminated by signal 15"

    cp "build/${module}_worker" "$worker"
    "$tmp/$module" >"$tmp/output" 2>&1 || fail "interrupted wait"
    expect "Verified EINTR retry and reaping"
    expect "worker exited with status 0"
    echo "PASS $module: PIDs, success, fork failure, exec failure, exit 42, SIGTERM, EINTR retry, reaping"
done
