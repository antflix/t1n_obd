# Live 800x480 Pi health dashboard

The approved design is connected to the existing shared T1NData API client.
Six health widgets replace RPM/speed: coolant, oil, charging voltage, rail
actual/requested, boost/MAP actual/requested, and transmission temperature.
Only the latest reading per sensor is held in display memory; old readings are
explicitly marked with age, and scanner loss removes them from current display.

Health, Trends, Alerts, Faults and System use Framework7 Core 9.3.0 and ECharts
6.1.0. Libraries are bundled on microSD, compressed with standard gzip, and
served by standard WebServer streamFile; they do not occupy firmware RAM or
need an internet connection. /pi serves /www/pi.html.gz. The old Pi implementation
was removed from source. Its inert SD file is kept for rollback to .33.

Charts fetch real saved records via the shared serialized history client,
retain up to eight selected series, UTC ranges, CSV/SVG export, saved min/max
bands, separate unit panels, zoom/pan and source gaps. Failed reads clear the
chart; no browser measurements or synthetic fallback rows are generated.

Warnings reflect fresh scanner-reported warn/bad states; no new thresholds are
introduced. Missing readings, communication/storage/clock failures and fault
changes stay distinct. Sensor alert persistence/acknowledgment is still future
backend work; the live UI does not simulate it or offer a pretend acknowledgment.

GET /api/monitor/faults exposes the existing persisted CR2/EGS snapshots and the
newest 32 validated DTC CSV events. It reads at most 2,048 bytes, uses fixed
buffers, and streams JSON through the existing bounded encoder. It sends no
ECU request and writes no data. BASELINE, NEW, STATUS_CHANGED and NOT_REPORTED
stay distinct. Only a saved NEW event matching a stored snapshot triggers a
new-code indication; unavailable/truncated events never imply no faults.
Existing verified local descriptions and raw statuses are displayed without
new interpretation. Unknown timestamps remain unknown. No troubleshooting
instructions are invented.

Version: 1.10.34-pi-health-test. No changes to diagnostic transport, UART
ownership, poll/reconnect timing, GPIO mapping, journal formats or RAM log limits.
The .33 firmware artifact is retained locally for rollback; NVS and logs are
preserved. Deployment evidence and device checks are appended after installation.

## Installed device verification

Final application image: 1370736 bytes, below the 1,966,080-byte OTA limit.
SHA-256: 7f6f8d800263513c4afd2fb7d0f2229630b92367e797fee49798fb3c90b0697f.
USB flash hashes verified. Dashboard/manifest SD readback hashes verified.
The real Pi loaded the page in about five seconds at 800x480, with all six
health cards fitting without scrolling. Its 24-hour paired rail chart rendered
97 saved SD records. Navigation produced no JavaScript errors or diagnostic
POSTs. The scanner remained responsive with valid sensor/fault JSON.
CR2 was disconnected before installation and remains in automatic retry;
ECU connectivity and continuous live logging are not qualified by this UI check.
NVS, journal data, wiring, kiosk startup, touchscreen setup and the HUD tab were
preserved. The scanner tab was refreshed and left on Health.
The first hardware page check caught a duplicate gzip header; the extra
application header was deleted because standard WebServer.streamFile already
sets it. The corrected installed build has exactly one gzip header. Compressed
browser coverage and a source guard were added. Real axis labels were then
formatted compactly and nonnegative plots retain a nonnegative lower bound;
exported/source values are unchanged.
Regression checks: SD storage/recovery, shared client/mobile behavior,
production sensor/transport and fault-tail API fixtures passed. Chromium and
WebKit fixtures passed; the compressed-page case also passed in Chromium.
Physical driving performance and a full ignition-on live-logging soak remain
separate hardware qualification. The .33 binary and its old SD page remain
available for rollback.

## Touch scrolling and troubleshooting references

Replaced unconditional status/list DOM replacement with change-only rendering,
retaining scroll position when content does change. Lists, dialog bodies, the
metric picker and system details explicitly use native vertical touch panning
and suppress text selection while swiping. The chart retains its ECharts
gestures; no custom scrolling engine or ECU/firmware changes were introduced.

The user's three troubleshooting originals are preserved privately in
/home/ant/t1n-dtc-reference-20261101 with SHA256SUMS, outside the repository.
The by-code CSV and JSONL each contain 355 procedures; the steps CSV has 2,578
rows. Future lookup must key on code plus failure variant/procedure, not code
alone. Before publishing guides, validate extracted code-to-procedure mappings
and clean OCR/page-header artifacts. The flat steps CSV includes a P1105 row
whose text mentions an internal ECM/injector P2352 procedure: association needs
source verification. These documents are reference content, not executable
scanner actions. Integration is deferred as requested.

Touch update deployed as SD assets only (pi.html.gz 301,489 bytes and matching
manifest); both readback SHA256 checks passed. No flash or restart. Production
view tests and Chromium/WebKit browser fixtures passed. Chromium touch tests
span a render tick, scroll the overflowing fault list and metric choices,
preserve list position and prevent accidental code opening/checkbox changes.
On the real Pi's 800x480 Chromium, injected native touch events scrolled the
metric list by 105px without changing selections; the system panel survived
its next render tick and no JavaScript errors occurred. This verifies browser
gesture handling on the Pi, not a human finger test. Scanner tab left on Health.

## Physical touchscreen follow-up

The user reported that finger scrolling still failed after the browser tests.
Actual Pi configuration revealed the missing layer: labwc rc.xml explicitly
set mouseEmulation="yes" for the ft5x06 touchscreen. The installed labwc-config(5)
manual confirms this converts touch down/up/motion into mouse events, which
bypasses native browser touch scrolling. Browser-injected events do not test
that compositor conversion; the previous test therefore missed the cause.

Changed only mouseEmulation to "no" in
/home/ant/.config/labwc/rc.xml, retaining the exact device name and DSI-1 mapping.
Original saved beside it as rc.xml.before-finger-scroll-20261101. Reloaded
configuration using LABWC_PID=1030 labwc --reconfigure (exit 0); the existing
labwc and Chromium processes remained running. No driver, kiosk launcher, ESP32
firmware, diagnostic session or SD files changed. Physical finger confirmation
requested from the user; do not treat injected browser gestures as that check.

User physically tested the Pi and confirmed: "Yes, scrolling works."
