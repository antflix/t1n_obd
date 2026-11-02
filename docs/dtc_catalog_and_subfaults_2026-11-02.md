# DTC catalogs and sub-fault pipeline

Prepared version: `1.10.36-subfault-test`, on
`feat/dtc-guided-troubleshooting-20261101`. This supersedes the schema and
engine-only lookup described in `dtc_guides_2026-11-01.md`.

## Implemented

- The reviewed guide import produces 16 module catalogs: 743 module/code pairs
  and 1,118 code/sub-fault description entries. These are the codes covered by
  this guide, not a claim to cover every ECU software variant ever produced.
  Catalogs live on SD and are loaded by both interfaces through `t1n-data.js`.
  The incomplete firmware description tables were removed.
- Service-18 raw status remains separate from service-17 detailed failure data.
  The parser validates response service, echoed code, count and length. CR2 uses
  the CBF-defined failure mask at payload byte 11; EGS52 uses the symptom byte
  at byte 5 in its verified 50-byte environment response. CR2 parsing still needs
  confirmation against an actual response from this van. EGS has capture-based
  fixtures. Unsupported and failed reads never become an invented subtype.
- Detailed reads use one bounded pending scan, spaced between normal polling
  slots. No HTTP GET initiates a diagnostic transaction. An unsupported service
  is skipped for the rest of that session. Only engine and EGS read paths are
  enabled; other modules are references, not newly enabled diagnostic services.
- Snapshot persistence and fault-event API carry module, code, raw status and
  typed sub-fault end to end. `SUBFAULT_CHANGED` supplements the existing
  BASELINE/NEW/STATUS_CHANGED/NOT_REPORTED events. Failed scans preserve the
  baseline. Reordered or unchanged scans do not cause snapshot rewrites.
- API schema is 2. Snapshot format is version 2. Older snapshots establish a
  fresh baseline on the next successful scan; old event rows are reported as
  skipped rather than interpreted as detailed failures. Measurement history
  journals and their format are unchanged.
- Both interfaces show matching module descriptions, numeric sub-faults and
  separate reference warnings. The mobile interface also has a searchable
  reference browser for all 16 catalog families.
- Troubleshooting files are namespaced by module. Lookup uses the selected
  current or historical fault's actual sub-fault, never a URL-supplied subtype
  or a similarly worded condition from another module. Progress is scoped to
  module, code, subtype and source revision.

## Reference limits

The existing user extraction has 355 variants across 186 engine codes and 55
deduplicated procedures. Six variant-to-numeric-condition associations have
been reviewed so far. Multiple matching variants still require user selection;
known sub-faults without a reviewed association display an unavailable message.
Unknown sub-faults allow an explicitly confirmed manual reference selection.
Imported procedures retain source-review warnings and are not declared verified
repair instructions. Additional module steps can use the same importer with
`--family`; they must include reviewed numeric selectors before automatic matching.

Guide/CBF disagreements for P1482 mask 8 and P1187 mask 64 are explicit and
block automatic procedure matching. P2009 mask 128 does not prove water
contamination: it can also describe the sensor signal. P1481 cylinder-specific
interpretation depends on the installed glow controller's capabilities.

Raw books, private converted procedures and capture files remain outside git.
Only import tools and reviewed identity/selector metadata are committed.

## Rebuild and verification

Private catalog inputs are under `dist/fault-catalog-work/`; the source guide is
`dist/dtc-code-coverage-20261101/complete-sprinter-guide.pdf`. Run
`scripts/import_fault_catalog.py --help` for the required XML, page-image,
secondary OCR, checked-row and reviewed-correction arguments. Publishing checks
the source PDF hash and rejects unresolved extraction ambiguities.

```sh
python3 scripts/import_dtc_guides.py \
  /home/ant/t1n-dtc-reference-20261101/2-dtc_troubleshooting_by_code.jsonl \
  --family cr2 --selectors data/dtc_guide_selectors_cr2.json \
  --output dist/dtc-references-v2
node design/pi-health-preview/build-live.mjs
python3 scripts/package_web.py --zip dist/sdcard-1.10.36.zip
python3 scripts/checks.py
NODE_PATH=/tmp/t1n-browser-tests/node_modules node tests/troubleshooting_browser.cjs
```

The offline suite covers the production queue/persistence functions, malformed
responses, raw-status separation, subtype transitions, SD failure, reboot,
unknown time, module namespace and catalog errors. Chromium and WebKit cover
variant gating, historical selection, source review, steps/back/resume and
800×480 / 375-pixel layouts. Existing transport, bounded sensor JSON, history
and single-owner regressions remain enabled.

Deployment is separate: install the application, matching SD UI assets and
reference JSON as one version. The reference provisioner verifies readback and
requires diagnostics to be inactive; it does not pause them automatically.
Do not erase flash, format SD or replace measurement journals. Keep the known
good .34 rollback image. No deployment or new live ECU session was performed
while preparing this change. Parked testing of CR2 detailed responses remains
required before calling the new decoding hardware-verified.

Final local checks passed on 2026-11-02: the complete offline suite, Chromium
and WebKit troubleshooting tests, and Arduino ESP32 core 3.3.12 compilation.
The application file is 1,375,408 bytes, below the 1,966,080-byte OTA partition.
Prepared files are `dist/t1n-1.10.36-subfault-test.bin`,
`dist/sdcard-1.10.36.zip`, and `dist/dtc-references-1.10.36.zip`.
`dist/release-1.10.36-manifest.json` records their SHA256 hashes and explicitly
marks deployment and hardware verification as false.

## Installation, 2026-11-02

With parked conditions confirmed, installed the same prepared application over
USB on the CP2102-connected ESP32 (20:50:0d:d2:9c:a4). Wi-Fi OTA attempts had
closed partway through without changing the installed .34 version. The existing
partition table and active app0 selection were checked; only the application at
0x10000 was written. Esptool verified its flash hash. NVS, partition layout and
SD journals were preserved.

The running API now reports `1.10.36-subfault-test`. All five matching SD UI
assets and all 257 reference JSON files passed SHA256 readback verification.
SD is mounted with no reported storage error; the fault API reports schema 2.
The scanner currently has no ECU session, so actual vehicle sub-fault decoding
remains unverified. Older fault-event rows are explicitly counted as skipped;
the next successful scan establishes the new snapshot baseline. The local
release manifest now records deployment and asset verification as complete,
with vehicle decoding verification still false.
