# Module 3 • Storage and Alerting • 242788

Build from the project root with `make build/storage build/storage_worker`. Use `make run` for a sample pipeline or `make run-gui` for the dashboard.

| File | Responsibility |
|---|---|
| storage.cpp | Alert and Archive callbacks, private archive, SIGUSR2 flush, cache metrics and status |
| storage_worker.cpp | Validate, encode and relay records and filter summaries |
| cache.h | Mutex-protected FIFO and LRU cache |

Keep this directory alongside common, collector, parser, gui, config, experiments, logs, samples and tests. The root Makefile resolves the storage binaries here. The shared launcher and run.sh connect the stages. The folder alone cannot build the integrated project.

- [Report chapter](../report/Abdullah-242788.md) and [manual captures](../report/screenshots/README.md)
- [Storage results](../experiments/storage_results.csv) and [pause results](../experiments/pause_results.csv)
- [Individual xv6 patch](../xv6/getruntime-242788.patch) and [team patch](../xv6/combined.patch)

Run `make check`, `make test-extra` and `bash tests/verify_runtime.sh` from the root. The runtime check requires local Git history. In a source-only handoff, use the original MIT xv6 checkout specified in xv6/BASELINE.txt and apply the individual patch there with git apply. Run make qemu and type testruntime at the xv6 shell.
