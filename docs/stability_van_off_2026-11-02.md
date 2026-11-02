# Van-off stability check — 2026-11-02

Installed firmware: `1.10.37-log-memory-test`. The user confirmed the van was turned
OFF. The Pi dashboard remained running throughout. No firmware edits, uploads,
resets, manual diagnostic commands or POST requests were performed during this
check. Existing firmware automatic connection retries continued; no ECU response
is expected with the vehicle off.

## Measured result

- Duration: 301.46 seconds; 100 uptime/memory samples.
- 319 measured HTTP GETs, 0 failed requests,
  zero observed resets and 0 Wi-Fi disconnects.
- Uptime advanced continuously from 262980 to
  563834 milliseconds.
- Free heap: 88684 bytes initially, 89072 finally.
  First/last ten-sample medians: 89772 / 89060.
  No progressive memory loss was observed over the test.
- Minimum heap since boot: 55344 bytes; largest available block at
  completion: 49140 bytes; minimum loop stack: 5116.
- Longest observed HTTP GET: 3145 ms. Sensor sender's maximum
  recorded time: 379 ms; 0 encoding failures.
- SD remained mounted with no reported storage error.

The repeated requests covered status, valid sensor JSON, saved fault JSON,
history status, recent raw/activity log tails and DTC text. Both RAM log
responses stayed within 2 KB. These GETs ran alongside normal Pi polling.
Fresh shared-client instances additionally loaded all seven saved engine codes,
seven known sub-fault fields and their catalog descriptions without errors.
A read-only inspection of the actual Pi browser showed engine data unavailable,
SD ready and seven saved faults; it did not falsely report scanner offline or
show missing engine readings as fresh.

Saved SD queries through the production shared client:

| Measurement | Range | Records | Load time |
| --- | --- | ---: | ---: |
| rail | 1h | 11 | 1.505 s |
| railTarget | 24h | 16 | 1.977 s |
| rail | all | 17 | 1.773 s |

Queries were forced to read server-provided history, rather than returning a
client cache hit. All responses identified microSD as their source. No query
was truncated in this check.

## Scope

This passes the five-minute van-off web/SD load check. It does not establish
long-term stability with an active ECU session, fresh live measurements, new
DTC detail transactions or ongoing measurement writes. Those require a separate
parked ignition-on observation. No cause for the earlier outage was proven by
this test. The observed HTTP maximum is reported rather than implying every
response was instantaneous.

Raw measurements are retained locally under `dist/stability-1.10.37/` and
`dist/stability-1.10.37.log`; the repeatable read-only test is
`dist/stability-1.10.37.cjs`. These private runtime artifacts are not committed.
