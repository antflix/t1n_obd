# Automatically generated fault-to-measurement mappings

Built locally on `feat/dtc-metric-mapping-20261102`. No deployment, ECU request,
polling change, event capture or dashboard integration is included in this stage.

## Result

The original four-manual package (254 procedures) and the existing fault catalogs
produce 743 code indexes across 16 reference families. Seventy codes have related
primary/supporting readings, and five more have context-only associations. These
counts mean at least one documented condition is associated; they do not imply
all sub-faults of each code are covered. Current metric groups target engine CR2
and EGS only; other reference families are explicitly unsupported by the mapping.

Procedure-level results:

| State | Procedures |
| --- | ---: |
| Primary/supporting readings associated | 76 |
| Context only | 6 |
| Explicitly lacks a supported reading | 2 |
| Source boundary requires review | 1 |
| Unmapped | 31 |
| Other modules not yet covered by metric vocabulary | 138 |

The generated plans use the 85 literal CR2/EGS sensor IDs/labels extracted directly
from the canonical firmware visitor. Dynamic raw-byte fields and variant-dependent
sensor arrays are not inferred. Being listed in firmware does not prove a current
reading or SD record exists; consumers must apply the normal validity/age checks.
Textual states may have no numeric history. No diagnostic service is enabled by
a mapping.

## Extraction and provenance

`data/dtc_metric_rules.json` is a shared vocabulary of component phrases and
related-reading groups, not one manually authored entry per DTC. Literal aliases
are normalized for punctuation/case/layout. Explicit exclusions prevent a low-side
fuel-pressure sensor from also matching the generic rail-pressure sensor phrase.

Fault/procedure headings and catalog descriptions establish component associations.
Explicit scan-tool read/monitor instructions supply additional supporting readings.
Incidental mentions and possible causes become review candidates, not automatic
measurements. Meter, resistance and scope instructions are recorded separately;
no battery-voltage measurement is fabricated from an unspecified voltage test.
Ambiguous bare fuel-pressure references remain candidates unless a more specific
reviewed vocabulary phrase identifies the signal.

Every metric preserves a source concept and title/catalog/step location; step
references retain procedure IDs, and catalog references retain PDF pages. Each code
index binds its rule revision, original guide/catalog hashes, procedure file/hash,
and existing reviewed sub-fault selectors. Procedure instructions and original
content hashes remain unchanged. No new numeric code associations or subtype
interpretations are inferred from text.

Known extraction-boundary errors (including the excluded P1105 procedure link)
produce review-required plans with no usable metrics. Independent code-catalog
information remains separately identified. Generated associations are not verified
repairs, diagnostic thresholds, proof of a failed component or ECU freeze frames.

## Shared resolver

`T1NData.faultMetrics(fault, mapping)` is a pure function: it performs no HTTP,
sensor collection, storage writes or ECU commands. It accepts the enriched fault
already used by both interfaces and a generated code mapping.

- Exact, reviewed CR2 bit flags or EGS enum selectors choose corresponding plans.
- Multiple reported CR2 flags combine/deduplicate their readings, with at most
  eight results and primary/supporting/context priority.
- Unmapped mask bits are explicitly reported as partial coverage.
- Unknown or unmatched subtypes get only measurements common to every documented
  condition of that code, labeled general-code; the least-specific role is kept.
- Conflicting source information remains review-required. Unrelated conditions
  are never substituted. Context-only results remain context-only.

This resolver selects readings, not a troubleshooting procedure. For P2009,
context readings do not distinguish water contamination from a sensor fault.

Offline examples using previously documented masks:

| Code | Result |
| --- | --- |
| P1187, mask 48 | Rail actual/target; low-side pressure supporting; RPM/load context |
| P1403, mask 8 | EGR duty, airflow and target; boost supporting; RPM/coolant context |
| P1481, mask 9 | Voltage/coolant/RPM context; no invented glow-channel measurement |
| P1330, mask 8 | Voltage/RPM context; no invented starter-contact voltage |
| P1630, mask 16 | Voltage/RPM context; no invented authorization state |
| P2009, mask 128 | Fuel-system context; no invented water-level value |

These examples are offline lookups, not current vehicle measurements.

## Rebuild

Generate from existing private SD references:

```sh
python3 scripts/build_dtc_metrics.py \
  --references dist/dtc-all-manuals --output dist/dtc-metric-mappings
```

A complete package rebuild also generates its `metric-mappings` subdirectory:

```sh
python3 scripts/import_dtc_package.py \
  /home/ant/t1n-dtc-reference-20261102/sprinter_dtc_webapp_package.zip \
  --reviewed data/dtc_package_reviewed.json \
  --catalogs dist/dtc-all-manuals \
  --output dist/dtc-metric-package-check
```

Both tools accept a custom metric rules path. Mapping output remains separate
from original reference files and current provisioning. `dtc-metrics-<family>-<code>.json`
is fetched per code by the future UI integration; library mappings support manual
reference browsing. The current firmware filename allowlist and provisioning
script do not install these files yet.

Private deliverables: `dist/dtc-metric-mappings/`, `metric-coverage.csv`,
`metric-review-report.json`, and `dist/dtc-metric-mappings.zip`. Full source text,
extracted catalogs and generated private references are not committed.

## Validation

Eleven extraction tests cover real sensor identities, scanner versus meter tests,
weak mentions, context-only faults, specificity, module isolation, exact subtype
selectors, unchanged source hashes, blocked boundaries, deterministic generation
and eight-series bounds. Shared resolver tests cover combined/unknown mask bits,
EGS enums, conflicts, common-only fallback, role priority and module identity.
The normal offline regression suite also passes.

The full package was regenerated: all original procedure/library/guide files were
byte-identical to the previous import. A separate audit checked 1,556 plans for
canonical sensor identity, uniqueness and the eight-series limit. All 755 mapping
assets are below the existing 128 KiB response ceiling; the largest is 99,448 bytes.
This validates generated metadata and selection behavior, not new vehicle reads.

Next integration: install the bounded metadata files and show related live/SD
readings in fault details. Persistent scanner evidence and ECU freeze-frame display
remain separate implementation steps.
