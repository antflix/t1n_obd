# AntLink web app

The browser interface served by the scanner at `/` (P4 firmware). It is built with Preact and ECharts and embedded in the firmware. `/wifi` and `/update` remain as plain fallback pages.

```sh
cd web
npm ci
npm run build                      # writes dist/ and firmware/t1n_obd/webapp_generated.h
node dev-server.mjs                # http://localhost:8088 with captured replies from .workbench/webui/api
node dev-server.mjs --scanner=http://192.168.8.233   # proxies GETs to a scanner; POSTs are never forwarded
```

- `src/pages/`: one file per screen (dashboard, live, faults, guide, logs and drive analyzer, trends, tests, library, system).
- `src/lib/`: scanner API queue, pollers, fault-library reader (`dtcpack.js`, the same rules as `fault_reference.h`), drive-log parser.
- The fault library is read from the scanner (`/api/dtc-pack/file`) and cached in the browser. It is never part of this source tree.
- `tools/make-icons.mjs` regenerates `public/icons/` from `brand/antlink-logo.png` (needs Playwright's Chromium).
- `tests/web_app.py` checks the readers against a synthetic fault library, the build output and the firmware routes.

Installing to a home screen: iOS Safari "Add to Home Screen" opens the app full screen. The scanner serves plain HTTP, so Android adds a shortcut and the offline service worker only runs on HTTPS or localhost.
