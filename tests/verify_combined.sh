#!/bin/bash
set -euxo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work"/{team,up}
git archive 92a49f7 xv6 | tar -xC "$work/team"
if [[ -n ${1:-} ]]; then
 git -C "$1" archive fa2ddcb7ca87a77af579380a6eafd5aff163b44f | tar -xC "$work/up"
 diff -qr "$work/up" "$work/team/xv6" -x BASELINE.txt -x README.md -x TEST_RESULTS.txt -x '*.patch'
else
 git archive 92a49f7:xv6 | tar -xC "$work/up"
fi
sha256sum patches/*.patch
for i in 3 1 2; do
 git -C "$work/team" apply --check "$PWD/patches/member$i.patch"
 git -C "$work/team" apply "$PWD/patches/member$i.patch"
done
git -C "$work/up" apply --check "$PWD/patches/combined.patch"
git -C "$work/up" apply "$PWD/patches/combined.patch"
diff -qr "$work/up" "$work/team/xv6" -x BASELINE.txt -x README.md -x TEST_RESULTS.txt -x '*.patch'
cd "$work/up"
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
        commands = iter([b"testquantum", b"testpriority", b"testruntime"])
        while chunk := vm.stdout.read(1):
            sys.stdout.buffer.write(chunk)
            output.extend(chunk)
            if output.endswith(b"$ "):
                cmd = next(commands,None)
                vm.stdin.write(cmd + (b" single" if n==1 and cmd!=b"testruntime" else b"") + b"\n" if cmd else b"\x01x")
                vm.stdin.flush()
        if vm.wait() or any(t+b" PASS" not in output for t in (b"testpriority",b"testquantum",b"testruntime")) or b"panic:" in output:
            sys.exit("runtime verification failed")
PY
