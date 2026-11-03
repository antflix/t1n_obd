# Shared visual theme and interactive history charts — 2026-11-03

## Scope

The Pi remains an 800×480 vehicle-health dashboard; the normal WebUI retains
its responsive monitoring, diagnostics, reference, and advanced views. This
change shares appearance and chart behavior without adding screens to the Pi.

- `firmware/sdcard/t1n-ui.css` owns colors, font stack, focus styles, primary
  controls, chart colors, and chart control styles. Both layouts load this exact
  stylesheet. The advanced page and troubleshooting viewer also use it.
- `history-chart.js` is the single ECharts renderer. `t1n-ui.js` registers the
  existing pinned ECharts components and reads chart colors/fonts from CSS.
- `pi_live.js` delegates chart construction and zoom to the shared renderer.
  `50_scanner_ui.ino` delegates to it too; its handwritten SVG renderer and the
  obsolete `T1NData.renderHistorySvg` implementation were deleted.
- `t1n-data.js` remains the shared sensor/SD history client, validation, gap
  rules, and CSV exporter. Chart data consists only of returned SD records.

## Display behavior

Both interfaces support actual/target overlays, touch tooltips, panning/zoom,
reset zoom, and exporting the displayed SVG. CSV exports the server records.
Different units have separate stacked axes with a common UTC time extent.
Minimum/maximum envelopes use saved record bounds; major missing intervals
contain explicit null breaks. No additional history requests are sent by zoom,
SVG export, or rendering. Existing eight-series and 200-record-per-series
limits remain in force.

Layout dimensions and the Pi's navigation, health cards, and native list swipes
remain screen-specific. The mobile chart can scroll vertically when several
unit panels are selected. Loading, empty, and failed history remain explicit;
there is no browser-recorded history fallback.

## Delivery and recovery

The build creates one `t1n-ui.bundle.js`, delivered as `/www/t1n-ui.js.gz` on
microSD. Both pages request it at `/t1n-ui.js`; ECharts is no longer duplicated
inside the Pi bundle. The shared stylesheet and data client are embedded in
flash and served from program memory, so live readings/recovery styling do not
require a healthy SD card. Missing chart assets produce an explicit chart error.
No CDN or new external service is used.

Storage/server changes add the exact runtime filename to the existing asset
allowlist/status/package and use the existing SDK file stream with the JavaScript
MIME type. Deployment also removed the obsolete requirement to disconnect an
established ECU session before an explicit SD asset upload. The upload still
rejects busy diagnostic transactions; HTTP handlers execute between those
transactions on the main loop. There is no new manual monitoring override.
K-line initialization, polling, logger, UART ownership, JSON streaming, and
SD history formats are unchanged.

Install the matching firmware and SD bundle together. Provisioning writes the
runtime before the pages and the manifest last, verifying each file as before.
The firmware version is `1.10.41-shared-ui-test`; it is a development build.
Firmware and all six matching SD assets were installed over the scanner HTTP
update endpoints on 2026-11-03. Each asset passed SHA256 readback verification.
The scanner returned with CR2 connected and live polling active; the SD card
remained mounted with no storage error. Existing journals and NVS were preserved.
The user explicitly authorized installation while the van was moving.

## Verification

- Shared chart tests cover exact timestamps, missing intervals, saved bounds,
  separate unit axes, target styling, tooltip escaping, limits, zoom state,
  displayed SVG export, and unchanged input records.
- Existing offline regression suite passes, including sensor streaming, SD
  recovery, single-owner diagnostics, persistent faults, and shared data flow.
- Chromium and WebKit browser fixtures exercise mobile 375px and Pi 800×480,
  saved history/reloads/errors/empty/offline recovery, touch list scrolling,
  CSV/SVG controls, and navigation without diagnostic writes.
- Additional mobile checks cover missing shared library assets while live
  readings remain visible. Troubleshooting browser checks retain fullscreen
  procedures, branching, module/subfault selection and storage-error states.
- Screenshots and firmware/SD build outputs are under `dist/shared-ui/`.

Final ESP32 build: 1,359,244 / 1,966,080 application bytes (69%); static
RAM 122,888 / 327,680 bytes (37%). The SDK file-stream path is retained.
The matching SD ZIP is about 328 KiB. `dist/shared-ui/SHA256SUMS` records
the firmware and SD archive checksums. Chromium/WebKit chart fixtures also
verify real runtime loading, zoom/reset, SVG export, and finger scrolling
through stacked unit panels. Fault acknowledgment/clearing and guided procedure
browser regressions pass in both engines; all vehicle actions in these tests
use local fixtures. Deployment is verified by installed version, SD asset checksum readbacks and
post-install scanner status. Long-duration stability and subjective physical
display review remain separate from these installation checks.

## Post-install browser checks

The deployed mobile page loaded the shared theme/runtime without JavaScript
errors and rendered the saved rail-pressure chart with 200 actual and 200
target records. The deployed Pi page loaded at 800×480 with the same shared
chart runtime and theme color, also without JavaScript errors. Browser evidence
is in `dist/shared-ui/hardware-browser-check.log`, `pi-page-check.log` and
`screenshots/deployed-pi-health.png`. Direct SSH to the physical Pi timed out,
so its kiosk could not be refreshed or visually checked remotely. Its dashboard
assets are installed on the ESP32 and will be used on the next page reload.
Post-install monitoring reported CR2 connected, polling active, 141 persisted
records, one connection and zero connection failures since this restart.
