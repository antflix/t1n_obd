# Four-manual troubleshooting import

Prepared locally on `feat/dtc-all-manuals-20261102` as
`1.10.38-dtc-library-test`. Not installed. The scanner remains on .37.

The supplied `sprinter_dtc_webapp_package.zip` contains four diagnostic manuals:

| Manual | Procedures | Steps |
| --- | ---: | ---: |
| Chassis | 15 | 103 |
| Transmission | 59 | 268 |
| Powertrain | 66 | 446 |
| Body | 114 | 442 |
| Total | 254 | 1,259 |

The original archive is retained privately under
`/home/ant/t1n-dtc-reference-20261102/`. SHA256:
`0041e93f773a0af3277b36cb3bcc7e20ae527ac16d0e4a286b5f43e02c5f22ea`.
Supplied Python scripts were not executed. The importer reads the four JSON
exports directly; the original books and extracted procedure text are not
committed to git.

## Shared viewer and SD references

Both interfaces use the same viewer and bounded SD reference files. The new
searchable library groups procedures into 12 source-module families: engine,
transmission, shifter, ABS, airbag, HVAC, cluster, central locking, immobilizer,
alarm, cabin heater and heater booster. Modules with no numeric code mapping
remain accessible by their original diagnostic name. Module grouping does not
enable diagnostic services or certify compatibility with every ECU variant.

Reference schema 3 replaces the Yes/No-only runtime format with labeled
`choices`. Original labels, route targets, terminal results, entry step, source
file/pages and complete source text are preserved. The legacy JSONL importer
also emits this canonical format; there is no schema-2 runtime fallback.
Walkthrough progress uses the new reference revision and module identity.

The import includes 1,025 step routes and 1,339 terminal result routes. All
destinations resolve to the supplied step IDs/numbers. Three source steps still
have incomplete answers and display explicit review messages; no missing answer
was invented. Fifty-nine terminal-action steps retain their instructions and
get a Finish control rather than fabricated Yes/No controls.

Twenty airbag prerequisites occur after the answer choices in the supplied
source text. These notes are included in the visible instruction before the
user answers, as well as in the unchanged full source text.

The importer excludes one bad numeric association: powertrain-proc-001 carries
atmospheric-pressure P1105 headings followed by an ECM-internal-error flow.
P1105 does not link to that procedure. The manual library retains the flow with
an explicit source-heading review title and notes. Other imported procedures
remain marked machine-extracted and unverified; route integrity alone does not
verify repair instructions.

There are 53 directly source-coded indexes and 20 reviewed numeric condition
selectors. Named non-engine procedures are not automatically assigned numeric
codes by text similarity. Their additional code/sub-fault cross-references
require review against the actual module definitions.

## Previously saved engine snapshot

All seven saved codes have an imported code index. Checked using the stored
snapshot and the production shared-client matching functions:

| Code | Saved mask | Reviewed procedure condition |
| --- | ---: | --- |
| P1330 | 8 | Starter relay open circuit |
| P1482 | 4 | Glow module excess current |
| P1481 | 9 | Two channel conditions; explicit variant selection remains |
| P1403 | 8 | EGR open circuit |
| P1187 | 48 | Leakage detected; shared flow for both indicated conditions |
| P1630 | 16 | Immobilizer message missing |
| P2009 | 128 | Manual reference only; bit cannot distinguish water from sensor fault |

These are saved observations, not claims about currently active faults. Existing
glow-controller qualification notes and guide/CBF disagreements remain visible
before following a reference. Reviewed selector metadata establishes a numeric
condition association, not verification of the complete procedure.

## Scope, checks and artifacts

Firmware changes only extend the flat SD filename allowlist for library indexes
and change the version. ECU transport, scheduling, sensor responses, the .37 RAM
log limits, UART ownership and measurement history are unchanged. The full
2 MB reference collection is never built into firmware or served as one response.
One procedure is loaded on demand; the largest generated reference is 33,583
bytes, below the existing 128 KiB SD response limit.

The complete offline regression suite passed. Added tests cover graph targets,
source preservation, module separation, reviewed revision-bound selectors,
excluded code links, size limits and the actual firmware filename validator.
A full comparison against the supplied package confirmed all 254 procedures,
1,259 steps, choice labels and step/result targets, plus the three review steps
and twenty trailing notes. Chromium and WebKit checks passed for branching,
custom labels, terminal actions, library search, source pages, back/resume,
unresolved routes, 800x480 Pi and 375-pixel mobile layouts. No diagnostic POSTs
are issued by the viewer. All original transport/history/log regressions passed.

Arduino compilation passed: application file 1,376,000 bytes against the
1,966,080-byte OTA partition; global RAM remains 121,848 bytes, equal to .37.

Prepared private artifacts:

- `dist/t1n-1.10.38-dtc-library-test.bin`
- `dist/sdcard-1.10.38.zip`
- `dist/dtc-references-1.10.38.zip`: 336 JSON assets, including 16 existing catalogs
- `dist/release-1.10.38-manifest.json`: sizes/hashes, explicitly not deployed

Rebuild private references:

```sh
python3 scripts/import_dtc_package.py \
  /home/ant/t1n-dtc-reference-20261102/sprinter_dtc_webapp_package.zip \
  --reviewed data/dtc_package_reviewed.json --output dist/dtc-all-manuals
node design/pi-health-preview/build-live.mjs
python3 scripts/package_web.py --zip dist/sdcard-1.10.38.zip
```

Keep the 16 schema-1 `dtc-catalog-*.json` files alongside the new references.
Install the matching firmware, UI and schema-3 references together when an
installation is requested. Existing schema-2 references are not silently used
as substitutes. Provisioning uploads content before indexes, with library root
last, and verifies readback hashes; it refuses active diagnostic sessions.
No live firmware, Pi configuration or SD files were changed for this task.
