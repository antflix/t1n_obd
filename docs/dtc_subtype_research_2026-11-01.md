# CR2 failure types and EGS52 symptoms

Investigation only. No firmware, SD assets, diagnostic mode or ECU state changed.
No new diagnostic requests were sent. Existing HTTP snapshots, original Autel
captures, the project MEMORY and ECU definition files were examined offline.

## Result

Both the decoding information and the software omissions have been located.

* Engine: the current service-18 summary contains code/status triplets. Its status
  byte is not the detailed failure-type mask. The CR2 definition has a separate
  debounced failure-type byte in a per-code detailed record. Firmware does not
  currently read that engine record.
* Transmission: firmware already reads the captured service-17 records and
  decodes their symptom IDs and environment into `dtcText`. Structured monitor
  snapshots, persistence and `/api/monitor/faults` retain code/status only. Those
  details therefore do not reach the dashboard's structured fault list.
* Missing broad engine descriptions are a separate dictionary omission in
  `engineKnownDtcDescription`: P1330, P1481, P1403 and P1187.

The immediate engineering work is to retain/expose the existing EGS details,
fill those dictionary entries, and qualify a CR2 detailed read before displaying
an exact engine failure type. A generic P-code lookup alone cannot supply the
failure type observed by the ECU.

## Evidence and provenance

Project MEMORY:
https://docs.google.com/document/d/1DX5D_iZ_oHyc3EOm5RvoYSOmNodyLRM02OCARsIFT_g/edit

Definition catalog:
https://mbtools.duckdns.org/?form=d892712a-597a-465c-b2bf-fa2eadf892c1

Recovered definition metadata matches the files described in MEMORY:

| File | GPD / date | Bytes | SHA256 |
| --- | --- | ---: | --- |
| CR2.cbf | 3.77 / 2013-05-03 | 971206 | `522196875e2821660ef4ce5a6f7a94447f41d30e5be861b025d090bbc3a04479` |
| EGS52.cbf | 3.77 / 2013-10-14 | 487892 | `26d1af9fe229a97befdd86083d3423d7fb1b833482d501975988a9fe736041c7` |

Offline extraction followed the binary structures in OpenVehicleDiag's
[CBFParser](https://github.com/rnd-ash/OpenVehicleDiag/tree/0d9a6bdf88e219a6b9375b45a638cc5acc2fbcf3/CBFParser),
particularly `diag/preparation.rs`, `diag/presentation.rs`,
`diag/pres_types/scale.rs`, and the variant DTC/environment cross references.
The extraction is a research reader, not a deployed diagnostic decoder.

Private artifacts, extracted definitions and checks are in
`dist/dtc-subtype-research-20261101/`. Full CBFs, raw vehicle captures, downloaded
temporary links and private reference content are not committed.

## Engine record definitions

For all seven currently recorded engine codes, the four commercial-vehicle
variants `NFZ_C46_C48`, `NFZ_C49_C4A`, `NFZ_C64_C90` and `NFZ_C91_C96` have
identical extracted failure-bit mappings. Their field
`ENV_Fehlerart_entprellt` starts at bit 88 (byte 11) in the diagnostic payload
layout. Individual `ENVTYPE_*_e` presentations select bits 88 through 95.
These are bit flags: multiple set bits must remain multiple conditions.

Examples translated from the definitions:

| Code | Detailed distinction available |
| --- | --- |
| P1187 | Excessive rail pressure, insufficient pressure/leakage, control deviation, actuator/regulator conditions |
| P1330 | Short circuit, open-load condition, starter activity without terminal-50 signal |
| P1403 | EGR actuator report, circuit conditions, excessive/insufficient EGR control deviation, flow check |
| P1481 | Glow-plug channels; definition explicitly qualifies individual identification when individual monitoring is absent |
| P1482 | Glow-controller communication, controller failure, overcurrent, wiring and response/sequence conditions |
| P1630 | Immobilizer communication, authentication and key authorization conditions |
| P2009 | Water level too high in the fuel filter **or** sensor range fault |

Do not narrow P2009 to confirmed water contamination from the code alone.
P1481 bits 1, 2, 4, 8 and 16 name cylinders 1-5 (R17, R16, R15, R14, R13):
the Sprinter code guide and the factory procedures ("Glow Plug Failure -
Cylinder #1" to "#5") are cylinder-specific, and a controller that reports
distinct channels is monitoring each plug. (Revised 2026-12-14; an earlier
note withheld this because the shared definition also covers controllers
without per-plug monitoring.) The shared definition includes a sixth glow
channel; that must not become a sixth cylinder on the five-cylinder OM612.

The snapshot's raw status `20`, `60` or `A0` cannot be used as this mask. For
example, a status of `20` does not prove failure-type mask `0x20`.

CR2 services in the definition explicitly use service 17 for code-specific
queries, including `17 20 09`, `17 20 06`, `17 11 89` and `17 16 64`.
The environment definitions identify the intended failure field, but this
investigation has no captured CR2 detailed response to validate the complete
wire layout against the van. Qualification must check positive service, echoed
code, response length and variant applicability before trusting any offset.
Do not infer that every CR2 shares an identical record from the EGS layout.

## Transmission capture validation

Re-decoded original `/home/ant/logic-captures/transmission.sr` at 1 MHz,
10400 baud, inverted UART, channel 3. All 171 selected EGS KWP frames passed
their checksum. The three detailed responses are 50-byte service payloads:

| DTC | Captured request | Symptom, decimal | CBF meaning, translated |
| --- | --- | ---: | --- |
| P2600 | `17 26 00` | 21 | Terminal-87 supply undervoltage |
| P2316 | `17 23 16` | 40 | CAN communication with air conditioning disturbed |
| P2315 | `17 23 15` | 35 | CAN communication with instrument cluster disturbed |

The payload begins `57 01 <code high> <code low> <status> <symptom>`.
CBF `ENV_SYMPTOM_ID` is at bit 40, matching byte 5 in all three captures and
the existing firmware decoder. These are historical capture results, not a new
scan or evidence that the same condition is currently active.

The adjacent loose `transmission.bin` does not match the original SR archive's
contents. It was not used as evidence and neither original was modified.

## Integration boundaries

1. Keep broad description, raw status, failure mask/symptom and environment as
   separate fields, with explicit unavailable/unverified states.
2. Preserve the latest complete summary if an optional detailed read fails.
   Never turn that failure into no faults or a fabricated failure subtype.
3. Match references by module, code and verified failure type; do not equate EGS
   symptom numbers, CR2 bit masks and a manual's printed suffix automatically.
4. Resolve and retain details during diagnostic scheduling. Fault-list GETs and
   chart/page navigation must remain read-only and must not initiate ECU reads.
5. Preserve bounded payloads and existing UART ownership. No HTTP/transport
   replacement or browser-side fault history is needed for this feature.

Verification: all seven engine mappings compared equal across the four NFZ
variants; all 171 EGS frame checksums passed; all three captured symptom IDs
matched the EGS52 definitions. CR2 detailed wire verification remains pending.
