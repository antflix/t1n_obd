# History query latency — 2026-10-30

The user confirmed that the previous scanner-offline problem was resolved, but
saved charts still loaded slowly. Read-only requests against installed
`1.10.23-narrow-http-test`, with the engine session polling, measured:

| One-hour series | Total query time | Requests | Completed response | Records |
| --- | ---: | ---: | ---: | ---: |
| Rail actual | 7.224 s | 27 | 70 ms / 16,259 bytes | 200 |
| Rail target | 7.151 s | 27 | 71 ms / 16,343 bytes | 200 |

The two series are intentionally serialized, so the pair required approximately
14.4 seconds before browser rendering. The recent journal was full at 32,000
records, with 5,945 quarter-hour and 333 daily records. The query scanned every
journal using one 32-byte filesystem read per record. Rendering was not involved
in the measured wait.

## Narrow replacement in 1.10.24-history-read-test

Replace individual record reads with up to sixteen records per filesystem read,
using one static 512-byte buffer. Preserve the existing 128-record maximum and
two-millisecond cooperative slice target; check elapsed time after each batch.
An individual SD operation can exceed that target, as before. There is no new
history index, database, persistent format, browser recorder or fallback.

Only scan recent records for one-hour requests, recent and quarter-hour records
for 24-hour requests, and all tiers for longer requests. Existing per-record
window checks, checksum validation, bounded newest-200 selection, chronological
output and HTTP sender remain in use. Diagnostic transport, scheduler, logging
and browser code are unchanged. Static RAM increases by 512 bytes.

Native production-code tests verify 2,000 reads for a full recent journal rather
than 32,000, at most eight reads/128 records in one slice, unchanged transaction
ownership guards, partial final batches, rollover, corrupt records in later
batches, short-read errors and exclusion of irrelevant unreadable tiers. Existing
range, persistence, JSON, shared-client and display regressions also pass.

The earlier one-hour observer stopped after approximately eleven minutes and
did not produce a completion summary; no completed one-hour test is claimed.
A subsequent status request on the unchanged firmware showed continuous uptime
of approximately 36 minutes and an active engine session. Hardware timing and
installation evidence for the new candidate will be appended after verification.
