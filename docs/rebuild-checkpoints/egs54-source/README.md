# EGS52 Transmission Solenoids (#54): reconstruction sources

These are reference-only fragments and are not built, dispatched, or installed.

- `factory-table.json`: archived read of `docs/output-parity/tcm-solenoids-source.json`. Rows 13–16 are prerequisites, row 18 is the one-shot. Row 19 is a distinct incline option and is not part of this test.
- `runner-fragment.txt`: exact same method in two independent archived source reads. The prior scanner required zero engine RPM (stricter than the factory table), D, no current fault, zero rear speed, and freshness.
- `route-*.txt`: prior adapter selected the EGS-specific factory tester address and restored the scanner's original address without an extra ECU command. The recovered excerpts are not an endorsement of the old guard coverage.
- `guide.json`: original operator procedure and result language. No physical outcome was verified.

Use the current EGS52 identified session, target/address and exact request allowlist; exercise wrong identity/address, short/missing/current-fault responses, stationarity and stale timing, fixed one-shot only, config restoration on every exit, no repeat on missing acknowledgement, and both UI contracts offline before publishing firmware changes. Do not add the incline option. This is not a release.
