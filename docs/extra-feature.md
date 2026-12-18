# B7 • Pipeline Pause and Resume

The project author confirmed instructor approval for this extension.
It uses Linux process groups. No xv6 modifications are involved.

## Demonstration

From the repository root on WSL 2 with WSLg, run

```sh
make -j4 gui
awk 'BEGIN {for(i=1;i<=500000;i++) print "INFO item",i}' > build/long.log
make run-gui
```

Replace one sample source with build/long.log. Start the pipeline, then
click Pause while all six processes are present. Check the PGID, last
live pause time, worker states and queue snapshots across the module
tabs. Wait over five seconds and resume. The same PIDs continue. Repeat
and try Stop or close. The Pause experiment tab displays the offline
benchmark. Click the graph to enlarge it. Refresh Graphs rereads the files.

For a terminal demonstration use `B7_CONTROL=1 sh run.sh build/long.log samples/b.log`.
Type uppercase P then Enter to pause, C then Enter to continue, or Ctrl+C
to stop. The default command-line mode leaves stdin alone. The dashboard
sends single bytes asynchronously through the launcher's QProcess stdin.
The existing reload and sync commands are disabled while stopped.

## Who stops

The GUI and launcher remain outside the new group. The launcher and its
children call setpgid before exec to close the parent/child startup race.
Collector leads the group, so its PID becomes the PGID. Parser and Storage
join the same group. Each child waits for a start token on a pipe until
the launcher verifies all three memberships with getpgid. On failure
the gate closes without tokens. Workers inherit membership across fork
and exec. No command accepts an arbitrary PGID.

A Linux memfd backed shared page carries the three worker PIDs, published
queue sizes, shutdown flag and cumulative paused nanoseconds. These are
lock-free atomics. Each module publishes its worker PID and updates its
queue count inside the existing mutex. The launcher can read the latest
published values even if a process stopped while holding a mutex.

1. Pause enters Pausing. The launcher checks all six PIDs and their group,
   rejecting missing, exited, invalid, terminal and caller groups. It calls
   killpg with SIGSTOP once. SIGSTOP cannot be caught or ignored.
2. On Linux the launcher checks the T state of every task under each
   /proc/PID/task directory, including the six pipeline pthreads. Only
   after confirmation does it emit `paused PGID milliseconds A B C` where
   A, B and C are Collector, Parser and Storage queue counts. Confirmation
   has a one-second limit. A failed attempt requests continuation or shutdown.
3. The dashboard drains older preview data and marks the queue values as
   paused snapshots. Qt continues processing events. Already buffered
   preview rows may arrive during the transition.
4. Resume enters Resuming. Before killpg with SIGCONT, the launcher adds
   elapsed pause time to the shared clock offset. A successful dispatch
   emits `resumed PGID`. The workers keep their file offsets, CPU state,
   buffers and file descriptors. The kernel preserves pipes, queued FIFO
   data, semaphore permits and mutex ownership. No records are replayed.
   IPC deadlines, worker waits and the thread watchdog use monotonic time
   minus the offset. Short semaphore waits already retry after expiration.
5. SIGINT, Stop and close set a shutdown flag checked by the Collector.
   The launcher queues SIGINT and sends SIGCONT to wake a suspended group.
   Accepted work drains, the archive syncs, threads join and parents reap
   workers. The launcher remains a subreaper. Its four-second real-time
   shutdown deadline begins on shutdown, independent of paused duration.
   A failed worker while paused triggers recovery. Forced cleanup reports
   failure and unconfirmed pending work. Closing waits asynchronously.

The live latency includes Linux task inspection. The experiment uses direct
child waitpid notifications instead. The two timings have different scopes.

## Measurement

`make pause-experiment` reruns the benchmark and replaces the measured
[CSV](../experiments/pause_results.csv) and [graph](../experiments/graphs/pause.svg).
`make graphs` can redraw the saved comparison without repeating the trials.

For every size, both methods use newly forked children in a dedicated
group waiting on the same kind of pipe. Readiness and membership checks
finish before timing. The order alternates over 20 paired rounds per size.
The C++ steady clock records the start, end of dispatch and end of
confirmation. Individual dispatch uses one kill per PID. Group dispatch
uses one killpg. Each child must report WIFSTOPPED and SIGSTOP to
waitpid with WUNTRACED. Every trial resumes the children, releases the
pipe and reaps them before creating the next group.

## Testing and limits

Run `make -j4 check test-extra` for M1–M7, group guards, actual signals,
queue preservation, accounting, cleanup and graph checks. Run
`QT_QPA_PLATFORM=offscreen build/gui/dashboard_test` for the GUI alone.
The tests use isolated temporary files. An input FIFO holds the pipeline
idle for the empty-queue case and a temporarily stopped Storage parent
creates backpressure in the full-queue case.

The implementation targets Linux with procfs and memfd. A job that finishes
before Pause may already be draining. Pausing requires all three parents
and all three workers. Shutdown with a failed module cannot guarantee
recovery of records that were still in that process. Only launcher-managed
pauses are credited to the active clock. External stop/continue commands
are outside this protocol.


See [Abdullah’s chapter](../report/Abdullah-242788.md) for the measured results and test evidence.
