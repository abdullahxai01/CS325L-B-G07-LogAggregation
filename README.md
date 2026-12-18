# B7 · Log Aggregation Pipeline

Run from the repository root on Linux with GNU Make, g++ (C++17), POSIX threads, Python 3 and coreutils. The desktop and full suite also need CMake 3.16+, Qt 6 Widgets, Concurrent and Test, and Qt SVG or librsvg with Cairo and GObject. On Ubuntu use build-essential, cmake, python3, qt6-base-dev, qt6-svg-dev and libxkbcommon-dev. Use a graphical session for interactive checks.

```sh
make clean
make check
make
make run
sh run.sh samples/a.log samples/b.log
make gui
make run-gui
```

Each run uses a private logs/run.* directory. Read the printed archive path. Input lines must be nonempty and newline terminated. See [IPC](docs/m2.md), [policy controls](docs/m6.md), [desktop](docs/m7.md) and [Pause/Resume](docs/extra-feature.md).

The shared qmake project builds the same dashboard. Build the Linux processes with make first.

```sh
make
mkdir -p build/qmake
(cd build/qmake && qmake6 ../../app/B7.pro && make)
./build/qmake/dashboard
```

Run `make test-extra` sequentially for M1–M7 and Pause/Resume including offscreen Qt. Use a disposable source copy to preserve measurements. The graph targets update experiments/graphs and graphs. The pause benchmark replaces the recorded timing CSV. Keep new runs separate from the submitted measurements.

## Kernel verification

The in-place xv6 tree preserves Abdullah’s runtime work. Use `bash tests/verify_combined.sh` for the full kernel with Git history available. The script extracts 92a49f7 in temporary directories, compares the two patch routes, builds and boots QEMU with 1 and 3 CPUs. Pass a local MIT xv6 Git repository as argument to check upstream too. Requires Perl, bc, GCC, RISC-V Linux cross GCC/binutils and qemu-system-riscv64. See [patch order](patches/README.md) and [kernel notes](xv6/README.md).

[Group report](report/B7.pdf) · [Submission checklist](report/Submission.md) · [Testing](report/testing/)

To regenerate the A4 report, use Python 3 with ReportLab and PyMuPDF, DejaVu Sans fonts, librsvg and Cairo. Review report/testing/summary.txt and the fixed observations in report/render.py before running `python3 report/render.py`. Keep report/Abdullah-242788.pdf in place. The renderer inserts it unchanged as pages 7–12.
