# B7 Phase 9 • xv6 scheduling and CPU accounting

These patches target [MIT xv6-riscv](https://github.com/mit-pdos/xv6-riscv.git)
at `fa2ddcb7ca87a77af579380a6eafd5aff163b44f`. Keep the upstream
LICENSE and attribution with xv6. The Linux pipeline builds separately.
OpenAI Codex assisted with implementation, tests and documentation.

## Reproduce on Ubuntu 24.04

Use Git, GNU Make, host GCC, Perl, bc, RISC-V GCC and binutils, and
QEMU with RISC-V system emulation. Tested with GCC 13.3.0 and QEMU 8.2.2.

```sh
sudo apt install git build-essential perl bc gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu qemu-system-misc
# Start in the main project's xv6 directory.
patches="$PWD"
git clone https://github.com/mit-pdos/xv6-riscv.git ~/xv6-b7
cd ~/xv6-b7
git checkout --detach fa2ddcb7ca87a77af579380a6eafd5aff163b44f
git apply --check "$patches/combined.patch" && git apply "$patches/combined.patch"
```

Alternatively, start at the same clean commit and apply the three incremental
patches in this order. Choose one installation method.

```sh
for name in getruntime setlogquantum setlogpriority; do
  git apply --check "$patches/$name.patch" && git apply "$patches/$name.patch" || break
done
```

The first patch adds runtime accounting and a common timer helper. The second
uses both, adds the test harness and controls slice expiry. The third changes
the dispatch loop and uses both earlier calls in its test.

```sh
make clean
make -j6 kernel/kernel fs.img
make CPUS=1 qemu
```

At the xv6 shell run these commands individually.

```text
testquantum single
testpriority single
testruntime
usertests
```

Exit QEMU with Ctrl-A then x. Boot with `make CPUS=3 qemu` and repeat,
omitting `single` from both commands. Use a fresh image after interrupted
filesystem tests. See [TEST_RESULTS.txt](TEST_RESULTS.txt) for captured runs.

## System calls and viva notes

Each new process starts at priority 5, quantum 1 and zero consumed and
runtime ticks. A forked child receives fresh defaults. Exec keeps the
process. Both setters operate on the caller and return 0 on success or
-1 before any change for an out-of-range argument.

| Number | Call | Meaning |
| --- | --- | --- |
| 23 | uint64 getruntime(void) | How many local timer ticks has this process spent running since creation? |
| 24 | int setlogquantum(int ticks) | How many ticks can I run in one turn? Accepts 1–100. |
| 25 | int setlogpriority(int priority) | Who should run next? Accepts 0–10. Higher values win. |

A timer interrupt samples the process currently running on that CPU.
User and kernel traps call the same helper once. Idle CPUs have no current
process. A sleeping or queued process gets no credit. Sampling has tick
resolution (about 0.1 seconds here), so short bursts can register zero.
The timer updates both counters under the process lock, then releases it
before yield takes the lock. Dispatch clears only the slice counter.
Changing the quantum preserves ticks already used. The new limit is
checked on the next timer tick.

Each CPU scans from just after its previous winner and keeps the highest
runnable priority, taking the first tie. It locks one process at a time
and rechecks the winner's state and priority under lock before switching.
A stale selection causes a retry. Default peers rotate every tick.
Decisions occur at dispatch, so wakeups and priority changes do not force
instant preemption. Other CPUs may run lower priorities concurrently.
Strict priority can starve low-priority work if higher priorities keep
all CPUs occupied. There is no aging or restriction on raising priority.

## Reading the tests

Children configure themselves, signal readiness and wait for pipe EOF.
Each writes its letter at the start of each of six CPU ticks using
getruntime to pace the samples. The parent checks exit statuses and counts.
These are user-space samples, so an interrupt between sampling and writing
can affect the trace. Run in an otherwise idle shell.

* On one CPU, A uses the default slice and B uses three ticks. Expect
  alternating A and BBB groups until B finishes, then A alone.
* With unit slices, high-priority B and C alternate for twelve samples
  before low-priority A runs. This also exercises all three calls together.
* The single argument checks exact ordering, allowing either peer to start.
  With multiple CPUs the order varies, so the normal mode checks valid and
  invalid calls, completion and sample counts without asserting an order.
* testruntime expects an increase after CPU work, less than five ticks
  charged across a five-tick pause and a child reading below its parent's
  accumulated value. A tick near the measurement can change the numbers.
