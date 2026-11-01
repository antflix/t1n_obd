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
