# Read-only journal export for pressure analysis

Installed firmware: 1.10.47-history-export-test. The existing chart API deliberately
returns recent points only for the past hour, 15-minute data for the past day,
and daily summaries beyond that. Its 200-record cap and age filter cannot export
all the older detailed/quarter records still retained in the SD rings.

`GET /api/history/export?tier=recent|15m|daily&offset=N` reads a maximum of 64
physical records (2 KB) per request. It uses the existing 512-byte history scratch
buffer, streamed through the SDK WebServer in at most 512-byte chunks. The main
loop serializes the export handler and history-query work, so the scratch buffer
is not used concurrently. No new static RAM, tasks, transport, store, ECU command
or mode override is introduced. Diagnostic busy returns HTTP 503. Invalid tier
or offsets return HTTP 400; unavailable storage returns HTTP 503. A short read
closes the partial response so clients cannot accept a truncated page as complete.

The binary schema is the existing little-endian 32-byte HistoryRecord, including
its FNV-1a checksum, which permits exact offline validation without JSON float
rounding. Headers provide format (`fnv1a-le32-v1`), total physical records, page
offset and next serial. Corrupt records are exported verbatim, never repaired or
dropped by the export handler. Offline consumers must validate each record.

Run `python3 scripts/export_history.py --output dist/private-history-export`.
The client serializes requests, pauses between pages, validates page lengths and
writes SHA256/stability metadata. If logging changes a journal during retrieval,
its serial metadata can show that the download is not an atomic snapshot. This
endpoint does not pause logging to create a snapshot.

Verification: `tests/history_export.cpp` compiles the actual handler with an SD
and HTTP fake, checking exact bytes, read-only storage, empty/tail pages, 64-record
limit, 512-byte read/send bounds, corrupt bytes, invalid offsets, diagnostic busy,
missing storage and truncated reads. It is included in `scripts/checks.py`.
Existing offline regressions passed. Firmware uses 1,389,036 / 1,966,080 app bytes;
static RAM remains 124,272 bytes. Firmware and all six assets were SHA256-verified
on installation. A complete download validated all 42,269 SD records with zero
integrity failures and stable serial metadata throughout each journal download.
The scanner HTTP server and SD remained responsive; the ECU was already
unconnected before installation and its autonomous retry policy was unchanged.
The final status check showed autonomous CR2 connection/polling restored, 81,180
free heap bytes and zero SD read/write errors.

Private analysis artifacts are in `dist/rail-pressure-review-20261105` (ignored
by Git), including original journals, manifest, raw aligned-pair CSV, all quarter
context, window comparisons, analysis scripts, report and SVG. No flash image,
credentials or private measurement dataset was committed or pushed.
