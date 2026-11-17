# ABSBR901 executable decoding — 2026-11-16

This is additional offline decoding, not a completed ABS pump test. No ECU
session, memory read, actuator command, flash operation, or firmware upload was
performed. The working scanner application and deployed guide were unchanged.

## Inputs and reproducibility

ABSBR901.cbf, 176340 bytes, SHA256
`3c9518b96ec61d6b43373147c7d13902b511214d6340cc94049ab4c303aa35fa`.
The input and decoded diagnostics remain in the ignored private research folder.

The new standard-library Python tools are offline utilities, not firmware:

```sh
python3 scripts/cbf_pal_decode.py \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --sources /home/ant/.cache/t1n-caesarsuite-offline/Caesar/Interpreter \
  --output dist/abs-pump-guide/research/ABSBR901.pal-decoded.json

python3 scripts/cbf_actuator_decode.py \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --opcodes dist/abs-pump-guide/research/mcs96ops.lst \
  --output dist/abs-pump-guide/research/ABSBR901.actuator-decoded.json \
  --listing dist/abs-pump-guide/research/ABSBR901.actuator.asm.txt

python3 tests/cbf_executables.py
```

## Diagnostic-software PAL script

Used the actual opcode dispatch and operand handling from CaesarSuite v2,
including instruction prefixes, address modes, conditional/unconditional
branches, and function entries. No PAL instruction or diagnostic host function
is executed by this decoder. Unknown encodings stop their path immediately;
their length is not guessed. Static branches are followed on both paths.

Source: https://github.com/jglim/CaesarSuite/tree/v2/Caesar/Interpreter
The output records hashes for the 31 source files read. License notices are in
`docs/cbf_analysis_licenses.md`.

Decoded 589 instructions covering 1391 instruction bytes, plus five global
declarations/initialization layouts. The global names are `HexDump`,
`ResultDump`, `code`, `v`, and `z`. The script contains 11 named functions.
Their identities cover wheel-speed processing and coding; no pump-specific
function was identified. The coding-read paths explicitly reference a download
service followed by a routine service and include error handling paths. These
are descriptions of file contents, not commands to run on the vehicle.

Four opcode values are absent from the upstream dispatch implementation:

| Opcode | PAL offsets where decoding stops |
| --- | --- |
| `0x2D4` | 138, 548, 1198, 1664 |
| `0x364` | 5524, 6350, 7204 |
| `0x388` | 2627 |
| `0x3B4` | 2822 |

Offsets are relative to the PAL script beginning at file offset 165766.
These are nine stopped paths, not proof that only nine instructions remain.
Known instructions preceding a stopped path do not establish what lies beyond
it. Even supported upstream handlers named `Unk1`/`Unk2` have incomplete
high-level semantics. This is partial disassembly, not complete decompilation.

## ECU-side actuator routine

The 112-byte `DL_RT_Stellglied_Diagnose` request contains a coherent candidate
103-byte MCS-96 routine after its nine-byte prefix. Decoded 35 instructions.
All 103 candidate bytes round-trip through the listing, and every relative
branch targets an instruction boundary. The byte coverage applies only to this
candidate code region; the prefix's complete format and runtime ABI are not
established. ECU processor identity is not independently confirmed.

Instruction references:
https://github.com/mamedev/mame/blob/master/src/devices/cpu/mcs96/mcs96d.cpp
https://github.com/mamedev/mame/blob/master/src/devices/cpu/mcs96/mcs96ops.lst

Candidate data flow:

1. Read two command/selector pairs from the parameter pointer.
2. Search an output-descriptor table, matching the selector after masking the
   descriptor's low bit. A zero descriptor ends the search.
3. Resolve an output address via another pointer table.
4. If descriptor bit 0 is set, store the command byte directly.
5. Otherwise modify one bit of the existing output byte. Command bit 2 chooses
   set versus clear; all other output bits are preserved.
6. After two actions, inspect the continuation byte addressed by R40. The code
   can return, process another pair immediately for a zero wait, or compare a
   nonzero wait against a value loaded from address `0x20A6`.

For the bit-mapped path, the write is equivalent to:

```text
mask = 1 << (descriptor_high_byte & 7)
new_output = old_output | mask
if command bit 2 is clear:
    new_output ^= mask
```

This means bit 2 controls the register bit, not that command `0x04` has been
verified to turn the physical pump on. The actual output descriptor and
electrical polarity still matter. The direct-byte path is different.

The loads at `0x20A2` and `0x20AC` supply pointers/base addresses; `0x20A6`
supplies a value used by the time comparison. Their placement in ROM versus RAM
is unverified. Earlier notes calling all three "ROM tables" were corrected.
The R40 continuation mechanism and caller remain unresolved; the wait field
alone does not prove an automatic pump deadline or disconnect/reset release.

## Validation and remaining work

Ten synthetic regression tests passed: operand widths, literal addressing,
conditional branches, bounded back edges, explicit unknown stops, store
padding, source case groups, native bit numbers, invalid branch rejection, and
native byte round-trip. The actual source decoded reproducibly with no
overlapping decoded PAL instructions. These checks test decoding consistency,
not hardware behavior or actuator safety.

The reference JSON/HTML now includes the decoded PAL instructions, explicit
stopped paths, and candidate actuator listing. Source bytes remain private.
It is still a partial decode.
The other nine downloaded ECU routines now have candidate control-flow audits
as described below. Their entry points are not verified. Unknown structural
fields also remain unresolved.

Next evidence needed: an implementation/specification for the four missing PAL
opcodes, plus the actual ECU output descriptors and the actuator caller/timebase.
The missing PAL opcodes belong to wheel-speed/coding paths; resolving them alone
will not establish physical pump polarity or release behavior. No verified
public pump-only start/stop implementation has been identified so far.

## Further pass: native dependencies and entry ambiguity

Added `scripts/cbf_download_audit.py` and extended the native decoder to trace
reachable instructions, follow internal calls/conditional paths, distinguish
external dependencies, and leave bytes after returns unclassified. External
calls retain a possible return path; an external jump ends its path. A return
does not establish what its caller does. Targets outside a download are
relative offsets modulo 65536, **not known ECU addresses**: the load address
and relocation rules remain unknown. Unsupported or overlapping instructions
reject a candidate.

```sh
python3 scripts/cbf_download_audit.py \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --opcodes dist/abs-pump-guide/research/mcs96ops.lst \
  --output dist/abs-pump-guide/research/ABSBR901.download-audit.json
```

The audit scans request offsets 2 through 16 for each of the ten downloads.
This is an exploratory window, not an established download-header format.
Every download admits multiple candidate entry points. Some merely enter a
short suffix or interpret header bytes as instructions. The tool preserves
these alternatives rather than selecting one by instruction coverage. Valid
instruction boundaries and byte round-trip do not resolve this ambiguity.

Specific candidate observations, subject to the CPU/entry/ABI assumptions:

* `DL_RT_Statischer_Test`, entry at request offset 8: calls outside its
  download at offsets 8 and 24, with relative targets `0x1C93` and `0x1C8A`.
  Its early return leaves a separate trailing fragment unclassified. This is
  not a complete stand-alone pump control implementation.
* Three coding downloads and the process-control-byte download have tail
  jumps to the same request-relative target `0x1C8D`. Their destination bodies
  are not in the corresponding download payloads. No runtime destination is
  inferred from that match.
* `DL_RT_Dynamischer_Test`, candidate entry 12, again reads memory at
  `0x20A2`, `0x20AC` and `0x20A6`. It does not supply the contents of those
  locations. At this entry it processes four actions and uses command bit 2
  for the register-bit operation. It is not a verified alternative pump test.
* `DL_RT_InputOutput_Diagnose`, candidate entry 6, includes both reads and
  writes. The second helper call can lead to a store through R1E, and the
  routine also writes a returned-byte count through R28. Despite its name and
  returned measurements, it must not be used as a read-only discovery probe.

Checked the five recently updated CaesarSuite forks listed in the local
research log. Their default branches do not contain an interpreter; the
available Mattwmaster58 v2 interpreter still lacks all four missing opcode
values. Four other v2 raw-source paths returned HTTP 404. This check did not
find a replacement opcode implementation and is not a review of all forks.
Upstream also explicitly describes its interpreter as partially functional:
https://github.com/jglim/CaesarSuite/issues/68 .

No local `c32s.dll`, DAS/Vediamo runtime, or ABS firmware image was found in
the searched `/home/ant` files. Such a runtime can help resolve host PAL
instructions; ECU firmware/output descriptors or a verified factory trace
are still needed for physical output mapping and release behavior.

Validation: 17 focused synthetic tests passed, including external call return
paths, external jump termination, unclassified bytes after return, overlap
rejection, truncated/fallthrough rejection, and download-service filtering.
The existing actuator listing remains 35 instructions / 103 candidate bytes.
All ten real download payloads were audited offline. No vehicle I/O occurred.

## Byte accounting follow-up

The complete non-overlapping byte ledger is now implemented in
`scripts/cbf_coverage.py`; see
[the measured coverage report](abs_cbf_byte_coverage_2026-11-16.md).
It measures file-format interpretation, not the percentage of a working pump
test. It also resolved the embedded selection XML documents and the service
argument-preparation index arrays. The consolidated private reference now
includes those results and the coverage summary.

The arbitrary entry-offset scan described above has since been replaced by a
[continuation-table hypothesis](abs_download_sequencer_2026-11-16.md) consistent
across all ten downloads. It identifies 350 candidate instructions / 969 bytes
and explains likely two-stage actuator execution. CPU/caller and cleanup
behavior remain unverified; it does not enable the pump test.
