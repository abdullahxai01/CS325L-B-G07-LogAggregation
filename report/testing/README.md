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
