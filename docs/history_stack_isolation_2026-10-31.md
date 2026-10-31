# History stack isolation and recovery — 2026-10-31

After the user restarted the scanner, version25 responded with automatic engine
monitoring active. The power-on reset reason describes that restart and does not
identify the cause of the preceding outage. Automatic mode was explicitly paused
before recovery; no active tests or fault clearing were performed.

## Verified rollback

An initial page upload and paced firmware transfers were reset by the peer.
During these failures version25 stayed online with continuous uptime, monitoring
paused and Wi-Fi RSSI approximately -50 dBm. No explanatory HTTP error body was
returned. A continuous transfer of the exact retained version24 image succeeded
with HTTP200 `Firmware installed. Rebooting...`. This demonstrates a transfer
method dependency, not its underlying cause. No firmware upload parser was
patched and no unrelated USB device was opened or reset.

Verified installed `1.10.24-history-read-test`, restored its four matching SD
assets with SHA-256 readback and resumed the former manual engine session. All
49 sensor entries parsed. A saved one-hour rail query returned36 records in
4.891 seconds; eight new SD writes occurred during that query. The final check
showed131 successful writes and zero read/write errors. Automatic mode remained
disabled, as in the original working baseline. Existing history, SD contents,
NVS configuration and the saved 300 ms inter-request pause were preserved.

The private rollback helper now uses the successful continuous transfer and
restores firmware before its SD assets. It handles an automatic or manual session
explicitly and verifies the installed version before restoring engine polling.

## Isolated candidate

`1.10.26-history-stack-test` differs from version25 in one runtime instruction:
`writeHttpJson` is marked `__attribute__((noinline))`. Version metadata is also
updated. The history API, paired selection, SD reader/writer, UART ownership,
transport, scheduler, packet buffer size and250 ms output deadline are unchanged.
There is no extra history store, decoder, retry loop or fallback.

The preceding private experiment proved that preventing inlining removes encoder
storage from loading/error paths: `historyDataSend` shrinks from3,232 to544 bytes,
and the completed handler plus separate writer uses2,048 rather than3,232 bytes.
That is a measured resource improvement, not proof that stack exhaustion caused
the failed version25 test. Final version26 frame measurements are recorded with
its build artifacts before deployment.

The controlled device test starts with monitoring paused and diagnostics
disconnected. Test one metric, then its actual/target pair. Only after that passes,
connect the engine and compare active queries, followed by automatic ownership
and explicit mode transitions. Persist HTTP status and Content-Length before
reading bodies so any failure retains the evidence missing from the first
version25 test. Preserve the same SD data and transport timing throughout.

The full native/shared-client/dashboard regression suite passes for the isolated
source. Build, checksum, deployment and hardware results will be appended after
their actual completion. The retained version24 image remains the rollback.
