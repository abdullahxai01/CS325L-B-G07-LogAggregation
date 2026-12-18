---
lang: en
papersize: a4
geometry: margin=22mm
fontsize: 11pt
---

# Storage and Alerting

**Muhammad Abdullah Akram (242788)**  
Log Aggregation Pipeline · B7 · Operating Systems Lab

## Contribution and scope

Abdullah’s assigned work covers the Storage worker, Alert and Archive threads, archive cache, FIFO/LRU experiment, Storage dashboard and xv6 runtime accounting. His shared responsibilities include coordinating Storage during Pause and Resume, integrating the dashboard controls and measuring pause latency.

The integration retained the existing Storage code and used the team’s pause implementation and tests from the Log-Aggregation-Pipeline working tree. The shared shutdown flag lets the Collector worker stop intake. Parser sources and scheduling policies remained unchanged. OpenAI Codex assisted with implementation, integration, automated testing and report preparation. The manual observations below were supplied by Abdullah.

## M1 — Process management

The Storage parent forks a child and uses `exec` to start `storage_worker`. The parent checks the worker’s exit status and reaps it with `waitpid`. Interrupted waits are retried so an interrupt cannot leave a child unreaped.

## M2 — Interprocess communication

Storage reads filtered records from the `parsed_logs` FIFO. The worker checks four nonempty fields, preserves escaped characters and handles the filter summary separately. Anonymous pipes connect parent and worker. Storage returns its count and error status to Collector through `pipeline_status`.

Archive writes accepted records to a private file created exclusively for the run. At successful shutdown, **collected = filtered + archived** and pending is zero.

## M3 — Signals and durable storage

The SIGUSR2 handler sets a flag. Normal code calls `fflush` to empty the application buffer, then `fsync` to synchronize the file. A sync failure is reported even when the record counts agree. SIGINT initiates shutdown so accepted records can drain before the archive closes.

**Manual observation.** Flush Archive reported **8,591 records**. The separate automated failure test checked the response to a failed sync.

## M4 — Alert and Archive threads

Each thread uses a 1 MiB stack. Alert checks severity and looks up the previous record for context when it sees CRITICAL. Because Archive may still be processing that record, a cache miss must never suppress the alert. The GUI samples previews. Archive writes every accepted record and updates the cache. Shutdown joins both threads before the final sync and close.

## M5 — Queue and cache synchronization

A mutex protects the queue. Two semaphores start with 32 free slots and zero records. Alert reserves a slot, inserts under the mutex and signals a record. Archive reserves a record, removes it under the mutex and returns a slot. Neither thread waits for capacity while holding the lock. A separate mutex protects cache entries and statistics.

## M6 — FIFO and LRU cache experiment

The front of the list is the eviction candidate. FIFO leaves a hit in place. LRU moves it to the back using list splice. Updating a duplicate key consumes no extra slot. Cache lookup costs O(capacity), eviction and moving a known entry cost O(1), and memory holds at most the configured number of records. Eviction removes only cached context. Dashboard search runs against the archive in the background.

With capacity three and references A B C A D A, FIFO evicts A when D arrives and scores one hit. LRU refreshes A, evicts B and scores two hits. The experiment uses identical seeded traces (702), 24 hot keys and 256 other keys, with four of five selector values choosing the hot set. Each policy starts empty at capacity 64. Hit rate is 100 × hits / lookups.

| Lookups | FIFO hit % | LRU hit % |
|---:|---:|---:|
|100|60.00|60.00|
|500|73.40|78.40|
|1,000|74.50|81.30|
|5,000|74.24|82.14|
|10,000|74.57|82.61|

Abdullah manually observed **FIFO 74.57% and LRU 82.61% at 10,000 lookups** on the Storage graph. The CSV confirms these rates. LRU produced 8,261 hits versus 7,457 for FIFO, an improvement of 8.04 percentage points. Repeated access keeps hot entries resident. Live alerts use a different reference sequence, so this result applies to the simulated workload.

![Figure 1. Cache hit rate by lookup count at capacity 64.](../experiments/graphs/storage.svg)

[Cache CSV](../experiments/storage_results.csv) · [Worked examples and methodology](../docs/m6.md)

## M7 — Dashboard and archive search

The Alerting and Storage tab displays CRITICAL previews, cache statistics, the archive path and a separate editable search field. Search reads the archive in the background, so an evicted record remains searchable. The focus fix transfers keyboard focus from the tab bar to the query field when the search page opens.

### Manual search after restart and completion

Abdullah restarted the GUI, completed a sample run and searched the archive. The dashboard returned **one match**.

| Record ID | Severity | Message |
|---|---|---|
| B-3 | ERROR | `ERROR read failed` |

### Automated search after Stop and completion

The [WSLg regression](testing/search-wsl-after.txt) and [offscreen regression](testing/search-regression.txt) each reported seven passes, zero failures and zero skips. In both environments, Qt clicked Stop during an active run, waited for Stopped, opened Archive search, typed `a-1` and pressed Enter. The result contained `A-1`. The automatic completion case also passed.

**Evidence limit.** Search after a user-initiated Stop is verified by automation. Manual search in the same stopped session remains unverified. The separate manual Stop observation below establishes final counters and worker exit only.

## Extra feature — Pause, Resume and Stop

The launcher verifies the three parents in a dedicated process group before releasing them. Their workers inherit the group. Qt and the launcher remain responsive outside it. Each parent publishes its worker PID and queue count in shared memory. The launcher reads atomics without acquiring a lock that a stopped thread might hold.

Pause sends SIGSTOP with killpg and confirms the stopped tasks through Linux procfs before publishing the PGID, elapsed time and three queue snapshots. Resume adjusts the active clock for elapsed pause time and sends SIGCONT. The same processes retain buffers, FIFO contents, semaphore counts and file offsets. Stop flags shutdown, interrupts the group and continues suspended processes so accepted work can drain. Unread input is intentionally excluded. Forced termination or a failed worker can leave unconfirmed records.

### Manual GUI observations

| Observation | Collected | Archived | Pending | Storage queue |
|---|---:|---:|---:|---:|
| Paused | 55,777 | 49,596 | 6,181 | 20/32 |
| Resumed to completion | 500,002 | 500,002 | 0 | — |
| Separate Stop after Pause | 31,081 | 31,081 | 0 | 0/32 |

The dash indicates an unreported queue value.

- **Pause.** The dashboard showed **2.211949 ms**. The difference between collected and archived was 6,181. Pending counts work across the pipeline, while 20/32 describes only the Storage queue.
- **Resume.** The run completed automatically with zero filtered records. The final counts account for all 500,002 collected records.
- **Stop after Pause.** The displayed pause latency was **2.039770 ms**. The Storage worker exited and the queue drained. The latency refers to the earlier pause operation.

### Pause latency experiment

Each size used 20 paired rounds, alternating which method ran first, for 240 trials total. Children waited on a pipe. Timing began after readiness. Dispatch ended after the last per-PID kill or the one killpg call. Confirmation ended after waitpid reported SIGSTOP for every child. Times are arithmetic means in milliseconds from [the final run](testing/latency.txt).

| Workers | PID dispatch | Group dispatch | PID confirmed | Group confirmed |
|---:|---:|---:|---:|---:|
|1|0.0292|0.0276|0.0798|0.0732|
|2|0.1303|0.0532|0.2292|0.1069|
|4|0.0930|0.1433|0.1430|0.1987|
|8|0.1828|0.2048|0.2549|0.2848|
|16|0.6094|0.6113|0.9298|0.6797|
|32|0.5931|0.6909|1.0669|1.3198|

Group confirmation was faster at 1, 2 and 16 workers. At 32 workers individual delivery was faster by about 0.253 ms. One system call simplifies coordinated control, but the kernel still schedules and stops each member. The [earlier run during the build](testing/pause-first.txt) shows substantial variation. These means do not establish a universal speed advantage. Live GUI latency includes procfs inspection of the pipeline threads.

![Figure 2. Mean confirmed pause latency by worker count.](../experiments/graphs/pause.svg)

[Pause CSV](../experiments/pause_results.csv) · [Control protocol](../docs/extra-feature.md)

## xv6 — CPU runtime accounting

System call 23 returns the calling process's 64-bit CPU timer tick count. Allocation initializes the field to zero. The timer helper increments it under the process lock on user and kernel timer traps before yielding. The syscall reads under the same lock. A sleeping process earns no running ticks. Sampling at tick boundaries means the first observation can already exceed zero.

### Independent QEMU test

`bash tests/verify_runtime.sh` extracts the committed 92a49f7 baseline to a temporary directory, applies only the individual patch, compares the ten affected files with the working tree, builds and boots QEMU. [Mailbox test results](testing/runtime-mailbox.txt) follow.

| CPUs | Before | After busy loop | After sleep | Child initial | Result |
|---:|---:|---:|---:|---:|---|
|1|1|6|6|0|PASS|
|3|0|5|5|0|PASS|

An [initial fixed-delay attempt](testing/runtime-initial.txt) exited before the shell was ready. The final harness waits for the shell prompt. The project baseline records user/usys.pl as 0644 while the upstream patch expects 0755. Git warned and both builds succeeded. [Upstream verification](testing/patches.txt) at fa2ddcb confirms the ordered and combined sources agree. These runs cover testruntime only. Earlier team usertests are separate historical evidence.

### Individual patch and submission format

The latest available B7 project specification (`B7_Specification_Editable.docx`, section 3) assigns `getruntime()` and `testruntime` to Abdullah. It requests an individual Git patch and a combined patch. The [team patch](../xv6/combined.patch) is a separate installation option.

The submission file [patches/member3.patch](../patches/member3.patch) applies at the project root on baseline `92a49f7`. The [xv6-only version](../xv6/getruntime-242788.patch) applies at the MIT xv6 root on `fa2ddcb`. Use one version per clean tree. The project version adjusts the path prefix and the recorded mode of `user/usys.pl`.

Both files passed `git mailsplit` and `git apply --check`. The [project-root test](testing/member3-mailbox.txt) also checked the index and matched all ten files to the upstream application and working sources. Independent QEMU runs passed on one and three CPUs for both versions. The table above records the [xv6-only run](testing/runtime-mailbox.txt).

**Provenance.** The source is `xv6/getruntime.patch` from team repository commit `c8f0c25`. The recorded author **Muhammad Abdullah** and date **12 December 2026** identify that commit. The zero mailbox ID marks an extraction without a standalone implementation commit. The available specification does not explicitly require a separate commit.

## Automated testing evidence

The [regression log](testing/regression.txt) records `make -j4 test-extra`. Its 72 PASS lines include repeated signal checks, Qt setup and cleanup.

| Stage | Observed result |
|---|---|
| M1 | All three parents passed normal execution, failed fork and exec, abnormal exits, interrupted waits and reaping. |
| M2 | Four sample records stored. Empty input, 1,000-record backpressure, malformed input, unsafe paths and FIFO cleanup passed. |
| M3 | Live flush and reload, invalid filter rollback, interrupted reads and failure reporting passed. Injected fsync failure produced failure status as intended. |
| M4 | Six distinct thread roles and stack sizes verified. Three runs each preserved 12,000 ordered records with one CRITICAL alert. |
| M5 | 50,000 ordered transfers. Each policy handled 32,000 inserts and 32,000 concurrent reader lookups with 31,936 evictions. |
| M6 | Independent CSV and graph checks, deterministic regeneration and alternate scheduling with LRU passed. |
| M7 | The original Qt offscreen suite reported five passes, zero failures or skips. Search recovered an evicted ID. Stop worked from Running, Pausing, Paused and Resuming. |

The first full pause test recorded queue counts (32, 0, 0) and then (0, 32, 31). All 60,000 IDs and messages survived in order without duplicates. Empty queues remained paused for 13 seconds and then accepted one record. Interrupt while paused, pausing and resuming preserved 3,257, 2,126 and 2,135 accepted records respectively. Qt Stop accounted for 12,112 collected = 9,840 filtered + 2,272 archived. Closing while paused archived all 3,980 accepted records. Both had zero pending. Killing a suspended worker caused detected failure and cleanup. The [repeat test](testing/pause-final.txt) checks the final graph and all six scenarios.

### Evidence index

The [module inventory](../module3-242788/README.md) identifies the source files. The [search test source](../tests/dashboard_test.cpp) documents how Qt simulates keyboard input. Manual results are transcribed from the supplied observations. Figures 1 and 2 are experiment graphs generated from CSV data.
