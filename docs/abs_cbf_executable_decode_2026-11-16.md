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
The other nine downloaded ECU routines are still raw request payloads; they
have not been disassembled. Unknown structural fields also remain unresolved.

Next evidence needed: an implementation/specification for the four missing PAL
opcodes, plus the actual ECU output descriptors and the actuator caller/timebase.
The missing PAL opcodes belong to wheel-speed/coding paths; resolving them alone
will not establish physical pump polarity or release behavior. No verified
public pump-only start/stop implementation has been identified so far.
