# Report

## Design
See design.md.

## Benchmarks
Machine: Intel Xeon 2.30 GHz, 1 core visible (shared cloud container). g++ 13.3.0, `-std=c++20 -O3`.
Workload: 1,000,000 commands, seed 12345: 55% limit, 5% market, 5% IOC, 5% FOK, 20% cancel, 10% modify.
Method: throughput timed over the whole run; latency timed per command with `steady_clock`
(includes timer overhead). Rejected commands are excluded from latency. Two runs each.

| Engine | Baseline | Final (memory pool) |
|---|---|---|
| Commands/sec (millions) | 5.25, 4.25 | 6.58, 6.21 |
| Add p50 / p99 / p99.9 (ns) | 123 / 1107 / 2056 | 138 / 824 / 2000 |
| Cancel p50 / p99 / p99.9 (ns) | 118 / 232 / 573 | 129 / 259 / 636 |
| Match p50 / p99 / p99.9 (ns) | 121 / 805 / 1651 | 138 / 745 / 1740 |

(Latency rows are from the first run.)

Full replay (parse, match, write) of a separate 1,000,000-line file (seed 7), median of 5:
971 ms before, 505 ms after. Output was identical. Changes: memory pool, no per-line vector,
`to_chars` with output written in large chunks. Their separate effects were not measured.

## Trade-offs
The pool raised throughput and lowered add p99, but p50 became about 15 ns slower and cancel was
slightly slower. Depth and FOK add up individual orders; storing a total per price level would
speed them up at the cost of more bookkeeping. Array-indexed price levels were not tried.
