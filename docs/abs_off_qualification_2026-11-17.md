# ABS pump reply qualification — 2026-11-17

This is the next evidence collection step for the pump test, not a released
actuator feature. No vehicle commands or installation have been performed for
this step. The regular dashboard's pump control remains disabled.

## Established information and the actual gaps

The factory program and ABSBR901 agree on the 112-byte actuator download,
selector 22, exact pump ON/OFF requests and associated group-03 feedback.
The factory controller alternates ON/OFF at nominal two-second intervals and
uses the adjacent OFF command for normal operator exit. See
[the source-backed contract](abs_test_information_2026-11-16.md).

The archived Autel recording contains a **different, coding** routine. It
proves neither the pump-specific reply nor safe pump release. It shows why
adding 40 to a request service ID is insufficient for this Bosch controller:
some captured 31 requests have 73 replies. A captured 7F 31 00 remains negative.

The outstanding evidence is:

1. Acceptance of the exact actuator download and the pump-specific OFF reply
   on this van, with fresh stopped feedback afterward.
2. A separately authorized, supervised short pump trial with physical observation,
   explicit OFF and fresh stopped feedback. An OFF-only exchange cannot prove ON.
3. Release on communication loss is not established. Neither the factory host's
   300-second watchdog nor a zero wait parameter proves automatic motor shutoff.
   Do not present a host timer as an ECU-enforced stop guarantee.

## Experimental collector

`T1N_ABS_OFF_QUALIFICATION` enables a distinct experimental firmware profile,
`1.10.47-abs-off-qualification`. The flag is absent from normal builds. The
experimental tool has **no ON request and no arbitrary-payload input**.

The explicit request plan is:

1. Connect ABS using the existing initialization and require identified KM20.
2. Read group 03 and require stopped pump feedback.
3. Read all four wheel speeds and require the verified stationary deadband.
4. Read ABS engine-speed data and require zero RPM.
5. Download the exact 112-byte factory actuator program and require 7B 00.
6. Send the fixed OFF request once, only while wheel/RPM evidence is fresh.
7. Read group 03 again and require fresh stopped feedback.

The operator must separately confirm parked, ignition ON, engine stopped and
OBD connected. Opening the research page or GET status never initiates a session.
The tool temporarily owns the single UART. Both autonomous entry points and
normal diagnostic scheduling are held while that ownership is active. Existing
manual command routes remain unavailable.

Reply collection uses a fixed 117-byte transmit buffer, bounded raw/decoded
records, a 1.4-second receive deadline, and a 20-second job deadline. Pending
replies do not retransmit or extend the receive deadline. A pending OFF timeout
sends no further command. HTTP remains outside the time-sensitive receive loop.
Evidence JSON uses the existing bounded streaming writer.

Capture storage is allocated once in the experimental profile. Allocation
failure returns HTTP 503 without changing diagnostics. An initial static-storage
version exceeded ESP32 static DRAM by 1,584 bytes and did not produce an image;
it was never installed. Normal builds allocate no collector storage.

After OFF may have been sent, missing or unknown stopped feedback retains UART
ownership and explicitly reports **stop unconfirmed**. Cancellation cannot
bypass that state. Release requires ignition OFF and physical confirmation
that the pump is stopped. Ignition OFF alone is not proof: the pump has a
constant battery feed. No configurable legacy disconnect command is sent.

## Research interface and host evidence

* `GET /abs-off-qualification`: dedicated research page, read-only on load.
* `GET /api/abs/off-qualification`: status and raw evidence.
* `POST /api/abs/off-qualification`: explicitly confirmed start.
* `POST /api/abs/off-qualification/cancel`: no further planned requests before
  OFF; after OFF still requires verification.
* `POST /api/abs/off-qualification/release`: physical confirmation only when
  stop is unconfirmed.

`scripts/collect_abs_off_qualification.py` performs only GET by default. It
rejects any other firmware profile or a contract advertising an ON command.
With `--run` and explicit physical confirmation, it sends one POST and polls
status. A lost POST acknowledgment is observed without retrying. It never
automatically cancels, releases ownership, resets or restarts the scanner.
Evidence belongs in ignored private `dist/` storage.

Example **read-only** collection after the experimental profile is installed:

```sh
python3 scripts/collect_abs_off_qualification.py \
  --url http://192.168.8.111 \
  --output dist/abs-pump-guide/research/off-qualification-status.json
```

Only after current parked conditions and installation/operation approval:

```sh
python3 scripts/collect_abs_off_qualification.py \
  --url http://192.168.8.111 --run \
  --confirm-parked-key-on-engine-off-obd-connected \
  --output dist/abs-pump-guide/research/off-qualification-run.json
```

No SD journal format, history files, Wi-Fi credentials or pin assignments change.
Keep an independently verified normal-profile rollback image before installation.
Neither an offline fixture nor a successful build is hardware qualification.

## Repeatable offline checks

```sh
python3 tests/abs_off_qualification.py
python3 tests/abs_off_collector.py
python3 tests/automatic_monitor.py
python3 tests/transport_isolation.py
PYTHONPATH=/home/ant/.cache/t1n-abs-python python3 scripts/drb_abs_inspect.py \
  --exe /home/ant/.cache/t1n-abs-sources/drb121-files/sprinter.exe \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --autel-transcript /home/ant/logic-captures/abs_live_uart.txt \
  --off-qualification-header firmware/t1n_obd/abs_off_qualification.h \
  --output dist/abs-pump-guide/research/DRB121.abs-definitions.json
```

The collector fixture executes the actual firmware implementation with a timed
recording UART: malformed/lost/negative/pending replies, stale/moving/running
prerequisites, wrong controller, cancellation, uptime rollover, unconfirmed stop,
allocation failure handling and bounded JSON. The host fixture checks GET-only
default, explicit confirmation, profile mismatch and no ambiguous POST retry.
The source inspector matches the complete download, OFF and feedback vectors
against the pinned CBF/manufacturer executable. These checks passed locally.

## Build verification

Arduino CLI 1.5.1 / ESP32 core 3.3.12 compiled the experimental profile using
`esp32:esp32:esp32:PartitionScheme=min_spiffs` and the extra flags
`-DT1N_USE_GZIP_PAGE -DT1N_ABS_OFF_QUALIFICATION`. Use different build/output
directories: this CLI truncates image files when copying them onto themselves.
Zero-length intermediate output was rejected and regenerated; it was not used.

The complete application image is **1,403,552 bytes**, below each 1,966,080-byte
OTA partition. Static globals are 124,304 bytes; that compiler figure is not a
runtime free-heap measurement. Esptool 5.3.1 validated the ESP32 application
checksum and embedded validation hash. SHA256 of the complete application:
`f557317c996d8948f600f7edd2f3e5b24950296615386118a3b5cb159f228fb4`.

The existing normal-profile `1.10.47-history-export-test` rollback application
is 1,389,184 bytes, has its version string embedded, and independently passed
esptool checksum/hash validation. SHA256:
`933bae28ece6db8eeb24d7a5cca85ceaf37bbd19e8623c7d7c89a99bee131eac`.
Both images remain private local artifacts. A valid image is not evidence of
successful installation or physical pump behavior. No deployment occurred.

## Coverage and other discovered tests

The existing [byte-offset coverage ledger](abs_cbf_byte_coverage_2026-11-16.md)
counts each byte once and distinguishes decoded encodings, candidate native
instructions, unexplained bytes and unprocessed ranges. It reports 144,440 /
176,340 bytes (81.91%) as decoded encodings. That is **not** 81.91% verified
vehicle behavior. Building this collector earns no additional decoding credit.

The [factory test inventory](factory_test_inventory_2026-11-16.md) retains the
other discoveries: ABS indicator, exceptional bleeding, staged solenoid tests,
wheel-sensor routines and variant-specific control entries in other modules.
None becomes enabled merely because its label or request has been extracted.
