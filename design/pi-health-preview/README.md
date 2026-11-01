# Sprinter health dashboard — 800 × 480 design preview

An offline, interactive layout for the Pi's verified DSI screen. This is a
reviewable design prototype, not an installed dashboard or alert engine.
The running scanner and kiosk configuration are unchanged.

## Open / build

Open `build/preview.html` in Chromium. It contains all assets and makes no
HTTP requests. To rebuild:

```
npm ci --ignore-scripts
npm run build
```

Sources use Framework7 Core 9.3.0 (MIT; tabs/popups) and Apache ECharts 6.1.0
(Apache-2.0; line charts, zoom, tooltip and SVG renderer). Vendor license comments
are retained in the bundle. The current prototype is about 950 KiB including CSS;
production packaging and Pi performance have not been qualified. The current
512-KiB SD upload limit requires smaller or separately served production assets.
Do not embed the entire preview into scanner firmware.

## Interaction

- Health: coolant, oil, charging voltage, actual/requested rail and boost, and
  transmission temperature. RPM and road speed have no dashboard widgets.
- Tap a reading to open its trend. Charts use example saved-record timestamps,
  actual/requested overlays, and an explicit missing interval. Touch a chart to
  inspect a point; use zoom/reset or pan. The picker always has Done / Close.
- Alerts: example warning and new-DTC event. Acknowledgment does not remove or
  resolve the warning. The alert limit is illustrative and not vehicle guidance.
- Faults: new versus baseline, module/time evidence, verified-definition space
  and a future troubleshooting section. P0XXX is an obvious placeholder, not
  a real fault code, description or instruction to replace a component.
- System: scanner, monitoring, storage/history, UTC and module freshness stay
  independent. An old transmission value is explicitly a last sample, not current.
- The outer scenario selector is a preview tool. It exercises warning, fresh,
  stale and scanner-offline states. No sensor measurements are collected or saved.

Range controls demonstrate the layout but share one fixed example dataset;
production integration must request the actual selected range from the SD API.
This first design focuses one metric / actual-target pair per chart; it does
not remove the existing production multi-metric UI.

## Browser verification

With Playwright installed and Chromium available:

```
NODE_PATH=/path/to/playwright/node_modules node verify.cjs
```

Checks: exact screen fit without health-page scrolling, no speed/RPM, all five
sections, actual/requested chart series and discontinuities, picker Done,
acknowledgment preserving an active condition, honest DTC placeholders,
stale/offline behavior, scaled preview and zero network requests. Screenshots
are produced in `build/`. This is local Chromium coverage, not real Pi hardware
performance or physical touchscreen qualification.

## Production integration boundary

Preserve T1NData, SD-only historical records, bounded/serialized requests and
existing firmware transport/timing. Rendering runs in Chromium.

The .33 firmware supplies live states and persistent DTC comparison events, but
still lacks a complete persistent alert engine and structured fault-detail /
event-query APIs. Do not substitute browser baselines or a browser alert store.
Add bounded read-only APIs for the ESP32's saved event/snapshot data separately,
and implement configurable debounced/hysteretic alert rules on the ESP32 before
claiming warnings persist without a display. Distinguish BASELINE, NEW,
STATUS_CHANGED, NOT_REPORTED and failed/incomplete scans. Acknowledgment must
persist without deleting the event. Code definitions and troubleshooting require
verified, module-specific sources; missing information stays unavailable.
