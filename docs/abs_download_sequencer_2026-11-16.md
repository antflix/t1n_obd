# ABS download continuation-table analysis — 2026-11-16

Update: [factory runner analysis](abs_drb_factory_runner_2026-11-16.md) now
identifies the exact download in the manufacturer's DRB software and links it
to pump-on/off/status packets and the host controller. This supersedes the
earlier missing-factory-parameters boundary below; ECU loss-of-communication
release remains unverified.

This is offline analysis of the same pinned ABSBR901.cbf. No firmware change,
vehicle session, actuator command or memory read was performed. Pump control
remains disabled. The ECU's calling convention and processor still lack
independent confirmation.

## What changed

Replaced the arbitrary entry-offset scan with one header-based hypothesis.
Starting at request offset 5, byte values appear to be continuation entry
offsets relative to request offset 2 (the download payload). The first value
also identifies the earliest code entry and bounds the table. Some tables have
a zero terminator before code; the single-entry Input/Output routine instead
ends its table at the code boundary. It decrements R40, consistent with moving
back to the preceding zero byte.

Request byte 4, when nonzero, points to an additional aligned entry using the
same relative base. It is a **candidate finalization/cleanup entry**. Which
events invoke it, and the register/parameter state at that time, are not known.
Request byte 3 remains unexplained. Byte 2 correlates with an initial result
size, but the ECU caller has not been recovered to confirm that meaning.

The hypothesis produces mutually consistent MCS-96 instruction graphs for all
ten downloads. Internal targets and entry points land on instruction starts;
graphs from different entries have no operand overlaps. This provides stronger
evidence than choosing arbitrary offsets that happen to disassemble. It does
not independently prove the CPU or caller ABI. External calls are recorded as
dependencies, and their return paths are traced assuming those calls return.

Offsets below are relative to the **request**, not ECU memory addresses.

| Download | Continuation entries | Auxiliary | Instructions | Candidate instruction bytes |
| --- | --- | --- | ---: | ---: |
| Abschaltkodierung | 0x0B, 0x44 | none | 38 | 96 |
| Drehzahlfuehler Ansprechschwelle | 0x08, 0x31 | 0x76 | 40 | 122 |
| Drehzahlfuehlerpruefung Aller Raeder | 0x08, 0x1B | none | 28 | 81 |
| Dynamischer Test | 0x0C, 0x6E, 0x25, 0x6E, 0x0C | 0x0C | 35 | 108 |
| InputOutput Diagnose | 0x06 | none | 43 | 122 |
| Prozesskontrollbyte LesenSetzen | 0x0A, 0x3A | none | 45 | 118 |
| Statischer Test | 0x08, 0x10 | 0x1F | 10 | 27 |
| Stellglied Diagnose | 0x09, 0x66, 0x09 | 0x09 | 35 | 103 |
| UVZ Abschaltkodierung | 0x0B, 0x44 | none | 38 | 96 |
| Variantencodierung | 0x0B, 0x44 | none | 38 | 96 |
| **Total** | | | **350** | **969** |

These are unique instructions/bytes within each request; shared paths and
repeated table entries count once. The ten requests total 1063 bytes. The
remaining 94 bytes are protocol/header/table/prefix bytes, some unexplained.
The source ledger classifies all 969 instruction bytes as **candidate native**,
excluded from the fully decoded encoding count. Their executable status is
still conditional on the CPU/header interpretation.

## Actuator routine: likely two-stage execution

The actuator table's entries are 0x09, 0x66, 0x09, followed by a zero byte.
The CBF function parameters contain two command/selector pairs, a 16-bit wait,
then two more command/selector pairs.

Under the continuation-table interpretation:

1. Entry 0x09 processes two command/selector pairs from the parameter pointer
   R78. Each pair goes through the descriptor/output-address lookup already
   documented. It then increments R40, the candidate continuation-table cursor.
2. If the next state byte is zero, it returns without consuming another wait.
3. Otherwise it loads the wait into R7C, advancing R78 beyond that field.
   A zero wait can advance to the following action state immediately.
4. For a nonzero wait, it subtracts the word at memory address 0x20A6 from R7C.
   The subtraction **updates the remaining wait**, rather than merely comparing
   the original request to a clock. The conditional branch either returns in
   the wait state or advances R40.
5. Entry 0x66 lands directly on that subtract/branch sequence. This explains
   how subsequent scheduler invocations could continue the countdown without
   rereading the field or repeating the first actions.
6. Returning to entry 0x09 consumes the second pair of actions. The following
   table byte is zero, so the routine returns without reading beyond the
   supplied parameter list.

This explains a mechanism capable of **actions, wait, follow-up actions**.
It does not establish which physical action each command value produces.
Supplying a verified turn-off action in the second stage could implement a
normal timed pump test. The actual factory pump parameters are not present as
a named ready-to-run job in the material decoded so far.

The auxiliary entry is also 0x09. That does **not** prove a safe asynchronous
Stop: dispatching it with arbitrary R40/R78 values could consume the wrong
parameters. The ECU caller must establish the correct context. No guaranteed
release on disconnect, reset, rejected request or operator Stop is claimed.

## Independent supporting patterns

* Wheel min/max testing has separate initialization and updating entries.
* The threshold-test auxiliary entry finishes writing a result and clears a
  flag that its initialization path sets.
* The static-test auxiliary entry at 0x1F contains an additional flag operation
  and return. The previous single-entry traversal left that fragment raw.
* The dynamic test's five entries fit its parameters: first four actions,
  wait, two actions, wait, final four actions, with wheel-sample paths.
  Its final action path still executes a wait load after advancing to the
  terminating table slot. Whether the caller supplies a padded parameter word
  is unresolved; no out-of-range-safe dynamic-test execution is claimed.
* Input/Output's backward R40 movement is consistent with its one-entry table.

These correlations support the hypothesis across unrelated routines. They
still do not reveal every rule followed by the ECU caller.

## Timing-label correction

The wait parameter's native presentation is `PREP_Zeit_1ms`, unit ms, scale
1.0. Its label says waits use 20-ms steps. These need not conflict: a value in
milliseconds can be constrained to multiples of 20. Earlier notes overstated
the apparent discrepancy. That is a plausible interpretation of the metadata;
the actual decrement at 0x20A6 and scheduler timing are not measured/verified.

## Source integrity and remaining boundary

Two checksum relationships were calculated and matched on the actual source:

* The PAL record's final four bytes equal standard CRC32 of the preceding PAL
  bytes (stored little-endian, value 0xBCEAB860).
* The file's final four bytes equal the bitwise complement of standard CRC32
  of the preceding file bytes (little-endian, value 0x153256AB).

The PAL header word at +8 is 10565, one less than its CRC's relative position
10566. Its precise meaning stays unresolved; it is not blindly treated as a
CRC pointer. These integrity rules are verified for this pinned file, not
asserted universally for all CBF versions.

We do not necessarily need to reproduce the ECU's complete output table to
use its lookup routine: the CBF already names pump selector 0x22. We still
need a verified command/polarity mapping and the normal/Stop/error dispatch
contract. An ECU firmware image or factory job/trace could establish those.
The existing 35-instruction actuator listing alone has not done so.

## Reproduction and validation

```sh
python3 scripts/cbf_download_audit.py \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --opcodes dist/abs-pump-guide/research/mcs96ops.lst \
  --output dist/abs-pump-guide/research/ABSBR901.download-audit.json
python3 tests/cbf_executables.py
python3 tests/cbf_coverage.py
```

21 executable-decoder and 14 coverage tests passed. New fixtures cover
continuation bounds, repeated entries, single-step tables without an inline
zero sentinel, graphs overlapping operands, CRC subranges, inverted CRC and
corruption. Actual-source checks produced the table above with no instruction
overlap. The private reference/viewer now uses one canonical control-flow
record per download; the old arbitrary-offset scan fields/code were removed.
No proprietary payload or factory runtime is added to Git.
