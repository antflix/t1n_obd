# Mobile sensor and fault layout — 2026-11-03

Development version: `1.10.42-mobile-layout-test`.

The normal WebUI now opens directly to Live Data. Overview, its duplicate key
cards, the orphan Modules navigation, and their unused rendering code were
removed. A module selector changes only the viewed module. It never sends ECU
connection commands or changes autonomous monitoring. Each module retains only
its most recent live snapshot in browser rendering state; measurement age keeps
increasing between autonomous visits. Refreshing the page discards these live
snapshots. No sensor history is recorded in the browser.

Measured sensor cards are grouped into actual/target comparisons, temperatures,
fuel/injection, air/boost, electrical, driving and module-specific categories.
Search filters the cards. Never-sampled fields are hidden, but valid zero values
and previously sampled stale/unavailable readings are preserved. An actual
reading still appears if its target has never been populated. Raw byte fields
and captured diagnostic responses are in a collapsed section. Raw group requests
are made only while that section is open. Compact cards preserve normal browser
pinch zoom and the existing SD-only interactive history charts.

Fault cards now separate the code/module heading, description, individual
conditions, technical details, last scan and actions. Every card has an external
Google search link with a magnifying-glass icon using the code, T1N OM612 and
module name. Links open separately with `noopener noreferrer`.

Both layouts use the shared client's `guideAvailability()` on existing SD guide
indexes. Matching uses the same reviewed subfault selector logic as the procedure
viewer. Missing indexes and unmatched conditions display an explanation instead
of a troubleshooting link. Storage/API failures have a different explicit
availability error. Immutable procedure metadata and confirmed 404s are cached
in bounded browser memory; storage errors are retryable. Mobile checks are lazy
until Fault Codes is opened; the Pi checks when an individual fault is opened.

Changed sources: `50_scanner_ui.ino`, `t1n-data.js`, `t1n-ui.css`, `pi_live.js`,
firmware version and the development-branch CI filter. Diagnostic transport,
UART scheduling, log journals and sensor validation were not changed.

Validation: shared fault client tests cover available/missing/unmatched guides,
storage errors, cached indexes and lookup URLs. Chromium and WebKit fixture
checks passed for grouped sensors, valid zero values, hidden never-read/raw
fields, target deduplication, module/history independence, charts and exports,
stale/offline/storage states, fault acknowledgment and clear confirmation.
The fault workflow had one WebKit navigation-time access-control exception on
the first run; a repeat completed without browser errors in either engine.
Read-only preview against actual scanner data showed 44 cards grouped from 49
measured values and ten fault cards without JavaScript errors.

The firmware compiles with 1,363,004 / 1,966,080 application bytes (69%) and
122,888 static RAM bytes. Build, checksums, browser logs, screenshots and install
records are in `dist/mobile-layout/` (untracked build artifacts).

## Installed verification

Firmware and all six matching dashboard assets were uploaded over the existing
HTTP endpoints; every asset passed SHA256 readback verification. No history
journals or NVS settings were changed. The deployed mobile page passed the live
375px browser check: seven sensor categories, ten faults with ten Google links,
six available procedure links and four explanatory notes, no browser errors,
no diagnostic writes from navigation, no horizontal overflow and a rendered
SD rail-pressure chart. CR2 reconnected with polling and autonomous recording
active. The exact post-install health counters are in
`dist/mobile-layout/post-install-status.json`. Physical Pi touchscreen review
and long-duration stability remain separate checks.
