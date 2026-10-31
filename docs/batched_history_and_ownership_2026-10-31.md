# Batched history and explicit UART ownership — 2026-10-31

Baseline is installed `1.10.24-history-read-test`. Before this change, a GET-only
check observed uptime 37,591,411 ms, engine connected/polling, 13,210 successful
SD writes and zero SD errors. Its saved poll interval is 300 ms after a completed
transaction; this work preserves that value and all initialization/wiring.

## One history query contract

`GET /api/history/data?module=0&ids=rail,railTarget&range=1h`

The old `id` request and single-series response are removed. The sole successful
response has `schemaVersion:2`, `ok:true`, `storage:"microSD"`, `module`, `range`,
`clockValid`, `corruptRecordsSkipped`, `recording`, and ordered `series` entries:

```
{id, points:[{t,min,avg,max,count,tier}], count, truncated}
```

Requests accept one or two distinct IDs of up to 50 letters, digits, underscores
or hyphens. Invalid selections return HTTP 400 `INVALID_SENSOR_SELECTION`.
Loading and competing-query responses retain HTTP 202 `HISTORY_LOADING` and
HTTP 503 `HISTORY_QUERY_BUSY`, respectively. Errors contain `series:[]` and
never substitute samples. History status remains its separate schema version 1.

Each pair shares one SD scan and retains at most 200 records per metric. Fixed
result memory is 14,400 bytes, plus the existing 512-byte SD buffer. The two-pass
bounded JSON sender remains unchanged: no response-sized allocation, a 1,436-byte
encoder buffer, and one 250 ms socket-output budget. Native tests cover a paired
payload exceeding 40 KB, exact Content-Length and a stall partway through it.

The reader keeps the existing 128-record maximum and two-millisecond slice
target; individual SD calls may exceed that target. One-hour requests scan only
recent records; 24-hour requests add quarter-hour records; longer ranges add
daily records. FNV-1a integrity checks, out-of-order timestamps, independent
truncation, original UTC samples, missing intervals and journal layout remain.

Both displays call the same shared client with up to eight selected IDs. It
partitions them into serialized pairs and validates every response. The bounded
15-second cache contains server results only. Obsolete queued selections are
skipped before starting SD searches; current consumers of an identical pending
pair still share it. A search already started is consumed so it does not leave
the server's single query slot abandoned. There is no browser measurement
database, legacy response decoder, fallback data source or Pi backend.

## Explicit operating mode

Automatic monitoring owns the UART whenever enabled, including disconnected
backoff. The five-minute hold and indefinite yield to manual sessions are
removed. Pausing explicitly releases the automatic session; resuming releases a
manual session and schedules engine acquisition. Repeated mode requests preserve
the running session. The enabled preference still persists across boots.

All 24 manual UART entry routes, including old aliases, now return HTTP 409
`AUTO_MONITOR_OWNS_UART` until monitoring is paused. In manual mode, busy or queued
connection work returns HTTP 409 `DIAGNOSTIC_BUSY`. Existing flags are held across
disconnect and connection verification because transport waits can serve nested
HTTP requests. Browsing pages, historical queries and module selection for
display remain read-only. Firmware updates remain separate authorized operations.

Unattended ABS visits are removed and a qualification gate also excludes ABS at
the automatic connection entry point. Existing engine/EGS/HZR scheduling and
retry delays are retained; this does not qualify secondary hardware or change
K-line transport. Detailed evidence and remaining scheduler limits are in
`autonomous_baseline_audit_2026-10-31.md`.

Advanced provides explicit pause/resume controls with inline errors. Merely
opening the page sends no mode changes. The normal mobile page identifies
automatic ownership separately from the diagnostic connection; Pi remains a
read-only display.

## Verification and release state

Native tests compare batched results with separate searches across every range,
including corruption, read failure, rollover, independent truncation and invalid
time. A full 32,000-record recent journal requires 2,000 sector reads for a pair
instead of 4,000 for separate queries. The normal 400-point fixture is 28,427
bytes; this is a host fixture, not an on-device speed claim.

The actual production autonomous scheduler is compiled into a native harness
covering startup, persistence, pause/resume, nested HTTP exclusion, engine/EGS
visits, existing retry timing and ABS exclusion. Native policy/history tests also
pass ASan/UBSan. Shared-client, mobile/Pi and real Chromium/WebKit fixture tests
cover reloads, missing storage/data, offline recovery and read-only navigation.

Candidate `1.10.25-batched-owner-test` is being integrated. Final build checks,
artifact checksum, device installation, actual paired timings, healthy/stalled
response checks and explicit mode transitions will be recorded after completion.
No active tests, DTC clearing, ECU coding, SD formatting or private backup upload
are part of qualification. The installed 1.10.24 image remains the rollback.
