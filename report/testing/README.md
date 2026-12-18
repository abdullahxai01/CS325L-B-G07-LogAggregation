# Integrated verification

Run from the repository root. The group tests used a disposable Linux source copy with empty logs and placeholder directories for the independent xv6 and docs trees. The original measurements and evidence stayed in place. Check them with `sha256sum -c report/testing/preserved.sha256`.

| Record | Procedure |
| --- | --- |
| group-linux.log | First attempt, old M1 paths. |
| group-retest.log | Parallel retry, M1 timeout. Qt builds from both early attempts lost dependency paths when the scratch build was cleaned. |
| group-final.log | Sequential make clean, make check, make test-extra and make run. |
| group-qmake.log | qmake6 ../../app/B7.pro and make from build/qmake. |
| group-experiment.log | make graphs, compare with submitted SVGs, then make pause-experiment during the Qt build. The new CSV and SVG are group-pause.*. The extra tests used these refreshed timings. |
| group-xv6.log | bash tests/verify_combined.sh ../xv6-riscv with a local upstream repository. RWX linker warnings and script mode warnings are retained. |
| group-preserved.log | SHA-256 verification of 28 existing files. |

The original pause timings remain the basis for the report. The new measurements reflect a different host load and are separate evidence. Earlier files without the group prefix include exploratory failures and Abdullah’s corrected runs.

## Combined verification at 53745b0

[QEMU transcript](combined-53745b0.log) records all three tests passing on both CPU counts. The older group-xv6.log and the setup in tests/verify_combined.sh use the previous patch layout. For the current export, run from the project root. The last command reuses just the Python QEMU harness from that script.

```bash
set -eo pipefail
root=$PWD
work=$(mktemp -d)
git format-patch -1 7a532e0 --stdout -- xv6/Makefile xv6/kernel xv6/user | cmp - patches/member3.patch
git diff 92a49f7 97e5ec2 -- xv6 | cmp - patches/combined.patch
git archive 92a49f7 xv6 | tar -xC "$work"
git -C "$work" apply --check "$root/patches/combined.patch"
git -C "$work" apply "$root/patches/combined.patch"
git -C "$work" apply --reverse --check "$root/patches/combined.patch"
git apply --reverse --check patches/combined.patch
mkdir "$work/team"
git archive 92a49f7 xv6 | tar -xC "$work/team"
for i in 3 1 2; do
  git -C "$work/team" apply "$root/patches/member$i.patch"
done
for f in Makefile kernel user; do
  diff -qr "$work/team/xv6/$f" "$work/xv6/$f"
done
(
  cd "$work/xv6"
  make -s -j4 kernel/kernel fs.img
  sed -n '/^python3 -u/,$p' "$root/tests/verify_combined.sh" | bash
)
```

Both byte comparisons and the source comparisons passed. The forward and reverse compatibility checks passed. Git reported whitespace warnings in embedded patch text and mode warnings for user/usys.pl on the individual route. The linker reported RWX segments for the kernel and _forktest. The new run covered the three named tests only.
