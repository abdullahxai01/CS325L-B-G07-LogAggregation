#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
base=$(git rev-parse 92a49f7)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
echo "Isolated xv6 baseline $base"
git archive "$base:xv6" | tar -x -C "$work"
patch="$PWD/xv6/getruntime-242788.patch"
sha256sum "$patch"
git -C "$work" apply --check "$patch"
git -C "$work" apply "$patch"
for file in $(awk '/^diff --git / {print substr($4,3)}' "$patch"); do
    cmp "$work/$file" "xv6/$file"
    echo "Matches applied source $file"
done
cd "$work"
make -s -j4 kernel/kernel fs.img
# Wait for the shell prompt even on a busy host.
python3 -u - <<'PY'
import subprocess
import sys

for n in (1, 3):
    print(f"CPUS={n}")
    with subprocess.Popen(["timeout", "120", "make", "-s", "qemu", f"CPUS={n}"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as vm:
        output = bytearray()
        while chunk := vm.stdout.read(1):
            sys.stdout.buffer.write(chunk)
            output.extend(chunk)
            if output.endswith(b"$ "):
                if b"testruntime" in output:
                    vm.stdin.write(b"\x01x")
                else:
                    vm.stdin.write(b"testruntime\n")
                vm.stdin.flush()
        if vm.wait() or b"testruntime PASS" not in output or b"panic:" in output:
            sys.exit("runtime verification failed")
PY
