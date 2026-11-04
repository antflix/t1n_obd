# Clear-code action feedback — 2026-11-03

Version: `1.10.43-clear-feedback-test`.

Both interfaces keep the prerequisites next to Clear engine codes: stationary,
engine stopped, ignition on. A disabled button also shows the current API reason
(scanner unreachable, missing/fresh data, ECU connection or scan in progress).
The existing ECU-side checks and clear command are unchanged.

The normal WebUI shows cancellation explicitly. After confirmation, both layouts
disable repeat submissions, change the button to Clearing, and show a persistent
live status panel. The shared client sends exactly one clear POST, reports ECU
acceptance, then uses read-only fault requests for up to 30 seconds to wait for
a newer successful engine snapshot. A verified result reports remaining engine
codes, including zero, without assuming that acceptance alone emptied the list.
A rejected request, failed readback or verification timeout has a distinct visible
message; acceptance is preserved if subsequent readback fails. Other modules are
never cleared by this action. Results remain visible during normal UI refreshes.

Tests: `tests/clear_feedback.cjs` covers single submission, progress, verified
empty/nonempty readback, rejection, readback loss and timeout. The repeatable
check runner includes it. Chromium and WebKit fault-workflow fixtures passed
for progress/button states, cancellation, disabled reasons, server rejection,
verified results and retained codes. These tests use fixtures only; no vehicle
fault memory was cleared. Firmware builds at 1,365,564 / 1,966,080 application
bytes (69%) with static RAM unchanged at 122,888 bytes.

Artifacts and installation evidence: `dist/clear-feedback/`.

Installed over the existing OTA and SD upload endpoints, with SHA256 readback
verification for all six matching assets. Read-only Chromium checks loaded both
deployed layouts, confirmed the disabled reason and permanent prerequisites,
and sent no POST requests. The scanner returned as version .43 with CR2
connected, polling enabled and zero sensor-JSON transmission failures. Actual
clear operations were exercised only with local fixtures; vehicle DTCs were
not cleared as part of installation or verification.
