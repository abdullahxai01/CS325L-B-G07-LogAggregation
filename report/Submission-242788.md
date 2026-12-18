# Abdullah 242788 — submission checklist

## Files and verification

- [x] [Six-page A4 chapter](Abdullah-242788.pdf) with two measured graphs and separate manual and automated evidence. [Markdown source](Abdullah-242788.md).
- [x] [Module inventory](../module3-242788/README.md) and [M1–M7 regression log](testing/regression.txt).
- [x] [Storage CSV](../experiments/storage_results.csv), [Storage graph](../experiments/graphs/storage.svg), [pause CSV](../experiments/pause_results.csv) and [pause graph](../experiments/graphs/pause.svg).
- [x] [Individual submission patch](../patches/member3.patch) targets the repository root at 92a49f7. All ten paths start with xv6/. [Mailbox, index, source comparison and runtime results](testing/member3-mailbox.txt).
- [x] [Upstream variant](../xv6/getruntime-242788.patch) targets a clean MIT xv6 root at fa2ddcb. [Runtime results](testing/runtime-mailbox.txt). The [combined team patch](../xv6/combined.patch) is an alternative for the upstream tree. Apply only one of these three options to its matching clean baseline.
- [x] The extraction preserves the recorded team source author and date. Its zero envelope ID follows Git’s zero-commit convention. No standalone implementation commit was created.
- [ ] If the instructor requires a separate authored implementation commit, obtain explicit permission before creating one. The available B7 specification asks for individual and combined Git patches without stating that extra condition.

The first comparison in member3-initial.txt used a nested directory that Git treated as part of the parent repository. The corrected comparison used separate temporary repositories. Both the original files and upstream output matched in the final run.

## Missing visual evidence

No image captures were present in report/screenshots. The available specification does not establish a mandatory count. Use the [capture guide](screenshots/README.md) for setup. Keep actual captures in that directory. If repeating a run, use the new values and label it as a separate run.

- [ ] Running Storage dashboard with a CRITICAL alert and the Flush Archive acknowledgment.
- [ ] Paused Storage with queue, PGID and pause latency visible.
- [ ] Resume with the same PGID, then automatic completion with final counters.
- [ ] Stop after Pause with zero pending, empty queue and worker exit.
- [ ] Search after a restarted GUI and completed sample run showing B-3, ERROR and one match.
- [ ] Search in the same session immediately after Stop. This manual check is outstanding. Type an ID known to exist in that archive, press Enter and show the result alongside Stopped. [WSLg](testing/search-wsl-after.txt) and [offscreen](testing/search-regression.txt) automate this case.
- [ ] Storage and Pause experiment tabs if GUI captures are requested. Both original graphs are already in the PDF.
- [ ] QEMU terminal with testruntime PASS on one and three CPUs if a screenshot is requested.
