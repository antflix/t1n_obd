# Factory DRB ABS pump implementation recovered — 2026-11-16

Follow-up: [current pump information and qualification boundary](abs_test_information_2026-11-16.md)
adds the actual Bosch `73` routine reply found in the archived capture and the
63-byte encoder limit. [Other factory tests](factory_test_inventory_2026-11-16.md)
records additional ABS procedures and module-specific candidates.

## Result and boundary

The public manufacturer DRB emulator package contains a Sprinter executable
with the **exact complete 112-byte actuator download from ABSBR901.cbf**. Its
ABS table supplies pump-on, pump-off and pump-status entries. Its generic
actuator controller supplies the host cyclic test and an operator-stop path.
These were missing from the earlier CBF-only analysis.

This is static evidence. No installer, vendor executable or DLL was run. No
vehicle connection, routine download, activation, clear, firmware update or
reboot was performed. The WebUI guide remains read-only. An active pump test
is **not delivered or hardware-verified**.

## Source and integrity

FCA identifies CH9087 Sprinter support and points aftermarket users to the
manufacturer, Controller Technologies:

* https://kb.fcawitech.com/article/enhanced-drb-iii-emulator-675.html
* https://kb.fcawitech.com/article/enhanced-drb-iii-emulator-aftermarket-fleet-only-843.html
* Public download page: https://www.controllertech.com/software-downloads

The page labels its installer **1.21**; this is not a claim about the embedded
Sprinter application's internal version. Signed download query tokens are not
stored in Git. The original installer and extracted binaries remain private.

| Artifact | Bytes | SHA256 |
| --- | ---: | --- |
| drbemulatorsetup.exe | 89,061,555 | `7812198cbb77cc752b560e92e30f64abe3622ada715a0f996ff13162ada469c0` |
| DRB III Pass-Thru Emulator.msi | 24,347,496 | `21c4593f5225b371205d9e5808e391133aa5aacc98cce606b5f512688c2c5e59` |
| Data1.cab | 23,201,606 | `a6a56ced09b294b3be9324364693f1dada05e386082ffe9ee582373f4d9c7710` |
| sprinter.exe | 1,823,744 | `be85cf4f9ed4db685942cad956bb8d5a84c91162bb0029ecf7d34bcd2d6e46ad` |

InstallShield entries were statically deobfuscated and zlib-decompressed using
the layout documented by the Apache-2.0 implementation at
https://github.com/pawstas80/Unpacker/blob/master/Unpacker/InstallShield.cs
(blob `09b26484c93304ffb6c6f2ac4e082c7e368aa539`). No implementation from that
project is copied into the tracked inspector.

MSI extraction reports an end warning: its declared sector extent is 152 bytes
larger than the decompressed file. We did not pad or repair it. The extracted
cabinet has exactly its declared length and independently passes `7z t` with
**Everything is Ok** (247 files, 53,000,287 uncompressed bytes). Do not report
that the entire MSI passed validation.

## Exact bindings

Addresses are virtual addresses in the pinned PE32, image base `0x400000`.
The text and data sections have **different raw-file offsets**; use PE sections.

* Startup at `0x4322E8` assigns pointer global `0x554980` to module-table slot
  `0x513A18` (module index 15). The pointer targets `0x554518`.
* Module metadata labels index 15 `ABS`, OBD pin `9`.
* Its count function `0x462D44` returns 36 descriptors of 30 bytes each. The
  following data is a string pointer table, not more command descriptors.
* Label table `0x554950`, ID 11, reads `RETURN PUMP`.
* Descriptor words +0 and +6 are logical command ID and packet index. The
  variant mask at +12..+19 is **big-endian**, unlike the surrounding words.
* The packet table begins at `0x4F547C`, stride 24. Byte 0 is payload length,
  followed by up to 16 inline bytes, then response/flag metadata.

| Descriptor | Logical ID | Category | Packet | Meaning |
| --- | --- | --- | ---: | --- |
| row 22, `0x5547AC` | `0x000B` | 1, actuation | 659 | Four FF/22 actions; zero wait |
| row 23, `0x5547CA` | `0x8013` | 0, associated command | 660 | Four 00/22 actions; zero wait |
| row 24, `0x5547E8` | `0x000B` | 0, associated data | 657 | Read `2A 01 03` |

Rows 22 and 24 share logical ID 11 and the **same** mask (vendor indices 0..10).
Row 24 is associated status, not another variant's activation command. Group
field +24 is 2 on both rows. Lookup `0x409648` finds associated status rows in
that group. The scanner already reads ABS group 03. Vendor indices must not
be equated with CBF variant indices without tracing their selection.

That selection is now traced for the module menu: dispatcher `0x41E40C` first
sets context field 1 to zero (call at `0x41E42A`), then its ABS choice sets
module field 2 to 15. Vendor index zero is covered by all three pump records.
Independently, the CBF explicitly lists services 8 and 81 for
`ABSR_5_7_KM20`. A scanner implementation can retain its existing KM20
identification gate; it does not need to invent a correspondence between the
vendor's eleven mask bits and the CBF's five variant records.

The CBF names selector `0x22` as `Pumpenmotorrelais (MRA)`. The factory packets
use function prefix `31 23 00`, two command/selector pairs, a zero wait, then
two identical pairs. **Zero wait is not a two-second ECU-enforced timeout.**

### Exact routine match

CBF service 8 appears at vendor VA `0x514E68`: all 112 bytes, including `3B 00`.
Loader `0x433F14` copies `0x70` bytes into dynamic buffer `0x570F90`, sets the
length to `0x70`, and invokes logical command `0x8010` for module 15. Dispatcher
`0x41D4D8` calls the loader on entering that module's actuation menu.

This independently matches the actual downloaded program. It does not by itself
prove the ECU caller ABI or every earlier MCS-96 interpretation.

## Controller, timing and stop

Menu builder `0x409D08` filters descriptors through `0x431780`. Selection
callback `0x409C6C` launches shared controller `0x4088B4` with a descriptor index.
Pump descriptor +10 is `0x29`:

* Low nibble 9 selects alternating adjacent rows: 22 (on), 23 (off), repeatedly.
* High nibble 2 supplies the interval. Assembly at `0x420208` constructs
  seconds-of-day; `0x420298` compares elapsed time. Subsequent intervals are
  nominally two seconds, subject to transaction duration and host scheduling.
* The first iteration sends on and renders status before the timed-wait branch.
  The next off can therefore follow promptly. Do not claim every pulse,
  especially the first, physically lasts exactly two seconds.
* Related data is read during waits via `0x4099AC` and the group lookup above.
* On an operator-key exit, mode 9 finishes the current interval and invokes
  adjacent row 23 (off) before offering restart. This is a factory stop path,
  not a guessed routine-stop service.
* Request wrapper `0x42E7A4` has bounded retries. Argument 3 allows up to four
  sends, not three. Generic retry/reinitialization behavior needs review before
  reuse with an active actuator.

Host watchdog thread `0x409B80` compares against 300 seconds and clears host run
state through `0x409ADC`/`0x409B70`. An explicit off send has **not** been
established on the traced timeout branch. Neither that watchdog nor the
operator-stop branch proves release after communication loss.

Ghidra's initial global analysis reached its configured 180-second timeout.
Selected functions were subsequently disassembled/decompiled from its saved
project. Borland/x87 return-value inference is imperfect: timing and bindings
were checked against assembly/data. Exported functions are not counted as fully
understood simply because decompiler output exists.

## Scanner implications

Vendor dispatch `0x413628` selects `0x414D54` for module 15, ECU `0x34`, tester
`0xF3`, with the explicit ABS payload-length byte. `sendKwpPayload` already
supports that framing. Preserve its proven initialization and framing.

The scanner's transmit array is 80 bytes. A 112-byte download needs a deliberate
bounded increase for its 117-byte ABS frame. It cannot work through the current
array. This is a request-size constraint, not evidence that initialization
should change. Receive-loop HTTP isolation and single UART ownership stay intact.

The generic vendor sender validates frame addressing/checksum and handles
pending replies. That alone does not establish actuator acceptance or physical
motor operation. Download/function acceptance, negative replies, completion,
readback, and unconfirmed stop must have explicit outcomes.

## Reproduction

`scripts/drb_abs_inspect.py` pins the executable/original CBF hashes, checks the
module assignment/count/labels, verifies the whole download match, extracts all
36 ABS descriptors, and checks pump on/off/status bindings. It never executes
the PE or contacts hardware. Its output is private, ignored research data.

```sh
PYTHONPATH=/home/ant/.cache/t1n-abs-python python3 scripts/drb_abs_inspect.py \
  --exe /home/ant/.cache/t1n-abs-sources/drb121-files/sprinter.exe \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --output dist/abs-pump-guide/research/DRB121.abs-definitions.json
python3 tests/drb_abs.py
```

Host-only optional dependency: `pefile==2024.8.26`. The actual-source check and
six synthetic parser tests passed. Tests cover mixed endian masks, high bits,
explicit bypass, truncation, unsigned payloads/metadata, and both action stages.
They do not verify hardware or the entire test controller.

Next: resolve accepted response/status semantics and timeout/error release, then
implement a bounded test controller with explicit off/error handling and bench
validation before a supervised stationary vehicle test. Pump activation remains
disabled while that contract is incomplete.
