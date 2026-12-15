# T1N OBD

AntLink: an ESP32-P4 diagnostic scanner for the 2001–2006 OM612 T1N Sprinter, with an on-device touch display and a web app served over Wi-Fi.

- Firmware: `firmware/t1n_obd/` (P4 only). Build with `python3 scripts/build_p4.py --build-path <dir>`.
- Web app: `web/` (Preact + ECharts), embedded in the firmware by `node web/build.mjs`. See `web/README.md`.
- Fault library: `/dtc/pack.bin` on the scanner, built by `scripts/build_dtc_pack.py`.
- Offline checks: `python3 scripts/checks.py` (no scanner or vehicle access).

Firmware is installed from the web app (System → Firmware) or the plain fallback page at `/update`, by uploading the P4 application image.
