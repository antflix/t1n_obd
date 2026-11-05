# Critical warnings on Pi and mobile

Firmware: 1.10.45-critical-alert-test. Built on the saved-module-values branch.

Both interfaces now share an ESP32-owned critical alert state and one full-screen
warning implementation. It runs on every app tab, independently of history-chart
requests and which module is being viewed. The native warning dialog sits above
troubleshooting dialogs and outside the Pi's scaled 800x480 layout. Red pulses
have a 1.6-second period; reduced-motion preference uses solid red.

## Rules

The initial rules reuse the existing dashboard's engineering limits. They are
not manufacturer-validated OM612 fault thresholds:

| Measurement | Critical condition | Persistence | Recovery |
|---|---|---|---|
| Engine coolant | >115°C | 2 seconds | ≤112°C |
| Engine oil | >130°C | 2 seconds | ≤125°C |
| Charging voltage | <12.5V or >15.2V | 5 seconds | 12.8–14.9V |

Charging evaluation additionally requires fresh RPM >400. Key-on, engine-off
battery voltage cannot create a charging alarm. The unqualified 5V reference
measurements and commanded/actual pressure differences do not create these
full-screen warnings.

The engine's retained current values are evaluated in the main loop regardless
of the active UART module. Only valid, finite measurements no older than 24
seconds qualify. An active warning remains active with an explicit unknown
condition if telemetry becomes stale, a secondary ECU visit takes longer than
the freshness window, or HTTP becomes unreachable. Only a fresh reading inside
the recovery band resolves it. Acknowledgment stops the pulse and leaves a red
warning strip; a later episode is unacknowledged again. Acknowledgment is shared
between displays. If its HTTP POST fails, suppression applies only to the current
display and its failure is shown when the warning is reopened.

## Bounded implementation

- `critical_alerts.h`: three fixed state slots (≤192 bytes total), debounce,
  hysteresis, freshness and episode-specific acknowledgment.
- `39_critical_alerts.ino`: evaluates retained ECU samples; does not request ECU
  services, switch modules, alter monitoring, or read/write SD history.
- `GET /api/alerts`: small schema-versioned, no-store response streamed using
  the existing 256-byte JSON writer. Missing readings have null value/age.
- `POST /api/alerts/ack`: validates the metric and current episode; stale
  acknowledgments return HTTP 409. This is not a diagnostic command.
- `critical-alerts.js`: one shared renderer, one outstanding status request at a
  time, 3-second pause between requests, 8-second abort; independent of the
  slower history client queue. No historical sample arrays or local database.
- No UART, initialization, transport, scheduler, history journal or DTC changes.

These are current runtime warnings. Alert state and acknowledgment reset on ESP32
reboot; they are not a persistent alert-event journal. Saved SD values cannot
create a new live alarm. Existing SD measurements remain the historical record.
Rule configuration and durable alert events remain follow-up work.

Detection latency includes the existing ECU sample schedule, the persistence
interval and the display's HTTP polling delay; this change does not increase ECU
sample frequency. An offline display cannot receive a newly occurring alarm.
Opening the page after an event does show any still-active ESP32 warning.

## Verification

- Native regression: stale/invalid input, engine-off gating, debounce,
  hysteresis, loss of telemetry, wrong acknowledgment episode, recovery,
  reappearance, finite numbers, millis rollover and fixed RAM bound.
- Browser fixtures: actual mobile and Pi pages in Chromium and WebKit at
  375x812 and 800x480; warnings while the active module is EGS, overlay above a
  troubleshooting modal, reduced motion and pulse rate, acknowledgment,
  unknown/offline condition, recovery and episode rearming. No diagnostic POSTs.
- Existing offline regression suite, firmware build/OTA capacity and installation
  checks are recorded with the release artifacts in `dist/critical-alerts`.
- No real overtemperature or voltage fault is induced on the vehicle.

The slow pulse and reduced-motion alternative follow the accessibility principle
of avoiding rapid flashing: https://www.w3.org/WAI/WCAG22/Understanding/three-flashes-or-below-threshold.html

## Installed verification

Application size: 1,384,980 / 1,966,080 bytes; static RAM 124,272 bytes,
104 bytes above .44. Uploaded the verified application and all six SD assets;
every SD asset passed SHA256 readback verification. At 107 seconds after OTA,
CR2 was connected and polling, monitoring was active with zero connection
failures, 182 recorded metric writes and 80,344 free heap bytes. The alert API
returned valid JSON and fresh current coolant, oil and charging measurements.
This is a short post-install check, not a long-duration reliability qualification.

The Pi's actual active kiosk now uses the `sprinter-hud-kiosk` profile and has a
separate local HUD tab at port 8765. Reloaded only its ESP32 `/pi` tab through the
existing private loopback DevTools interface; confirmed exactly one warning
dialog in the real renderer. The other tab, kiosk startup, touchscreen and SSH
configuration were preserved. Mobile browsers need one page refresh.

Repeatable commands:

```
python3 scripts/checks.py
NODE_PATH=/tmp/t1n-browser-tests/node_modules node tests/critical_alerts_browser.cjs
NODE_PATH=/tmp/t1n-browser-tests/node_modules node tests/web_dashboards.cjs
```
