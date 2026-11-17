# ABSBR901 byte coverage

Source: 176,340 bytes, SHA256 `3c9518b96ec61d6b43373147c7d13902b511214d6340cc94049ab4c303aa35fa`.

**This measures decoded encodings, not verified ECU behavior.**

| State | Bytes | File percentage |
| --- | ---: | ---: |
| unprocessed | 2,504 | 1.42% |
| raw_unexplained | 28,427 | 16.12% |
| candidate_native | 969 | 0.55% |
| decoded_instruction | 1,385 | 0.79% |
| decoded_structure | 143,055 | 81.12% |

Decoded structure + supported instructions: **144,440 bytes (81.91%)**.

Every byte belongs to exactly one state; overlapping claims are counted once.

| Region | Size | Decoded | Candidate | Raw | Unprocessed |
| --- | ---: | ---: | ---: | ---: | ---: |
| translator_stub | 1,040 | 162 | 0 | 0 | 878 |
| headers_ecu_interface_metadata | 7,240 | 7,175 | 0 | 47 | 18 |
| string_pool | 33,194 | 23,694 | 0 | 9,500 | 0 |
| variants | 5,868 | 5,692 | 0 | 104 | 72 |
| services | 110,622 | 96,847 | 969 | 11,466 | 1,340 |
| dtcs | 1,008 | 864 | 0 | 144 | 0 |
| vc_domain | 2,580 | 2,335 | 0 | 154 | 91 |
| presentations | 2,908 | 2,683 | 0 | 128 | 97 |
| internal_presentations | 1,298 | 1,267 | 0 | 23 | 8 |
| dsc_pool | 10,578 | 3,717 | 0 | 6,861 | 0 |
| trailer | 4 | 4 | 0 | 0 | 0 |

## Counting rules

* The archive/base64 copy earns no coverage credit.
* Unknown numerical values and opaque payloads remain raw/unexplained.
* Candidate native instructions are excluded from decoded totals.
* Record envelopes and zero-filled gaps earn no coverage credit.
* A decoded field/instruction encoding does not establish a safe ECU command.

## Reproduction and evidence

```sh
python3 scripts/cbf_coverage.py \
  --source dist/abs-pump-guide/research/ABSBR901.cbf \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --output dist/abs-pump-guide/research/ABSBR901.coverage.json \
  --markdown dist/abs-pump-guide/research/ABSBR901.coverage.md
python3 tests/cbf_coverage.py
python3 tests/cbf_executables.py
```

The private JSON ledger records every claim with its start/end byte offsets,
classification and reason, plus a disjoint partition of the entire source.
The source, reference and analysis tool are fingerprinted. Claims overlap
where fields, strings or payloads are shared; the total counts each source byte
once. Conflicting structure/instruction claims fail the report. Matching
schema fields are checked against the existing reference export, and decoded
instruction bytes must match the original source. This is encoding coverage;
it is not a claim of complete semantic understanding.

The source binary, raw ledger and consolidated JSON/HTML remain private and
ignored by Git. This document contains counts and format observations.

Newly resolved this pass:

* Two identical, well-formed selection XML documents at source offsets 1676
  and 5036, 3244 bytes each including their terminators. Both are factory
  build/selection metadata. They contain no actuator command sequence.
  CFF's twelfth presence field selects its XML string; CTF's eighth field
  points to the matching XML copy in this source.
* The previously opaque service `v` arrays contain request-preparation
  indices. Every one of the 137 services agrees with the same relationship:
  the indices select nonconstant preparations with `system_param == -1`.
  There are 44 nonempty arrays, containing 281 integers (1124 bytes).
  System-provided dump parameters are excluded. This is an observed and
  cross-checked relationship, not a claim about a particular factory UI.

The supported PAL instruction total excludes six bytes belonging to three
upstream `Unk1`/`Unk2` instructions. Their widths were previously included in
the 1391-byte syntax listing, but their semantics are unresolved. The ledger
retains those six bytes as raw/unexplained. No instruction was lost or changed.

The secondary 9500-byte TEXT-ID pool remains raw/unexplained. It contains
mostly zero entries; slot/null semantics have not been established. Reading
zeros does not earn decoding credit. The upstream language reader inspected
here loads the primary string table and does not apply the secondary offset:
[CaesarSuite CTFLanguage](https://github.com/jglim/CaesarSuite/blob/main/Caesar/Caesar/CTFLanguage.cs).

14 coverage tests and 21 executable-decoder tests passed. The
actual CBF produced the totals above, with no structure/instruction overlap.
No firmware, ECU session, monitoring configuration or vehicle state changed.

## Remaining work

31,900 bytes are outside the decoded total: 28,427 raw/unexplained, 969
candidate native instruction bytes, and 2504 unprocessed. Much of this is metadata,
constant payloads and language-table storage; it is not all executable code.
The ledger now identifies the exact remaining ranges, so further passes can
target them without treating copied records as completed decoding.

The [continuation-table follow-up](abs_download_sequencer_2026-11-16.md)
now provides one consistent hypothesis for entry points across all ten
downloads. It replaces the former arbitrary-offset scan. File and PAL CRC32
relationships were also verified, accounting for eight additional decoded
checksum bytes. Native instruction graphs remain candidates, excluded from
the decoded percentage.

The pump test still requires verification of the native caller/ABI, physical
command mapping, timebase and normal/Stop/error release behavior. Four
unsupported PAL opcodes remain in wheel-speed/coding paths. Resolving those
opcodes alone would not establish a pump test.
