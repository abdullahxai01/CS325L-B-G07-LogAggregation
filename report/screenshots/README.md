# Manual evidence for 242788

The local requirements do not specify a screenshot count or filename scheme. These are suggested captures for the report and viva. Use a visible Linux desktop or WSLg. Save PNGs here, in report/screenshots. Keep the state, counts and PGID visible.

From the project root run

```sh
make gui
awk 'BEGIN {for(i=1;i<=500000;i++) print (i%5000==1?"CRITICAL":"INFO"),"item",i}' > build/demo-242788.log
make run-gui
```

Choose build/demo-242788.log as source A in Collector, keep sample B, enable all severities and select LRU with capacity 64 in Alerting and Storage.

1. **01-storage.png** — Start, open Alerting and Storage, click Flush Archive and capture the flush acknowledgment, CRITICAL preview and cache while Running.
2. **02-paused.png** — Click Pause before EOF. Wait for Paused, then wait six seconds. Capture the Storage queue snapshot, process IDs, PGID, latency and enabled Resume. If the input finished, restart and pause earlier.
3. **03-resumed.png** — Click Resume. Capture Running once Archived increases with the same PGID.
4. **04-stopped.png** — Pause again, wait for Paused, click Stop and wait for Stopped. Show zero Pending and Collected equal to Filtered plus Archived. Stop drains accepted input only.
5. **05-search.png** — Search for A-1 after more than 64 records have been archived. Show the early record and archive path. The cache and latency SVGs can be embedded directly. For GUI evidence capture the Pause experiment tab as 06-latency.png after Refresh Graphs.
6. **07-runtime.png** — In a terminal at the repository root run `bash tests/verify_runtime.sh`. Capture both CPUS blocks with busy, sleep, child and PASS lines. Use a tall window or scroll back when the second VM exits.

For a live close demonstration start another run, pause and close the window. The automated Qt log records the resulting cleanup. A closed window cannot display the final counters.
