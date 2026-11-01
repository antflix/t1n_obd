# Imported DTC references and guided viewer

Branch: feat/dtc-guided-troubleshooting-20261101. Prepared firmware:
1.10.35-dtc-guides-test. No diagnostic transport, sensor polling, UART ownership,
Wi-Fi, history recording, GPIO or journal format changes.

The importer's JSONL input is the user's privately retained
/home/ant/t1n-dtc-reference-20261101/2-dtc_troubleshooting_by_code.jsonl.
The raw sources and converted manual content are not committed to GitHub.

Rebuild private references:

```sh
python3 scripts/import_dtc_guides.py \
  /home/ant/t1n-dtc-reference-20261101/2-dtc_troubleshooting_by_code.jsonl \
  --output dist/dtc-guides
node design/pi-health-preview/build-live.mjs
python3 scripts/package_web.py --zip dist/sdcard.zip
```

Input SHA256: 0d30a779a17386399a1d77d786d177d131b556add11e2d5ef77cec40aa0fe086.
355 failure variants / 186 codes resolve to 55 deduplicated procedures. Total
241 JSON files, 762,775 bytes; largest response 31,781 bytes. There is no bulk
catalog request. The viewer requests dtc-Pxxxx.json for a selected code, then
one dtc-<16-hex-content-hash>.json after explicit failure-variant selection.

336 entries have structural/association review notes. Many source procedure IDs
are associated with several different codes, and some branch destinations have
trailing page-header text. No code alias or repair instruction is inferred. All
procedures are marked unverified, including entries passing structural checks.
The complete review report is dist/dtc-guides/review-report.json (private).
ECU applicability, code variants and extracted associations must be checked
against original service information before treating a guide as authoritative.
Non-engine module lookups do not apply this collection to another ECU.

Source instructions are retained verbatim in sourceText. The display copy only
normalizes whitespace/layout and separates explicit Yes/No branches. A missing
branch target remains unresolved and its button is disabled. Terminal source
instructions are displayed as results, never sent to the scanner as commands.
The full-procedure view retains original branch text, including extraction
artifacts, for review. HTML is escaped throughout.

Pi: Faults -> code -> Troubleshoot. One step appears at a time with large
Yes/No and Back buttons, native finger scrolling, variant review and full source.
The same component serves a standalone responsive mobile page, accessible from
the normal WebUI's engine troubleshooting lookup under Fault Codes. It uses the
existing serialized read-only API client. At most eight bounded walkthrough
progress entries are retained as browser UI preferences; no measurements or
competing sensor/history database are created. Source revision changes invalidate
old progress. Storage failure is explicit; no guide is invented or substituted.

Firmware only extends the existing flat SD asset allowlist to the viewer page
and strictly validated guide filenames. Guide responses/uploads are capped at
128 KiB, streamed using the existing WebServer implementation, without parsing
the references or allocating a whole response on the ESP32. UI assets remain
under the existing 512 KiB limit. There are no new API endpoints or HTTP transport.

Deployment, after parked conditions are confirmed:

1. Install the prepared application through the existing firmware update path.
   Preserve .34 binary, existing NVS and journals; never erase or repartition.
2. Upload the five UI assets from dist/sdcard.zip, manifest last, through the
   existing provision_sd.upload helper. The helper verifies SD readback hashes.
3. While no diagnostic session is active, provision references:

   ```sh
   python3 scripts/provision_guides.py --base http://192.168.8.111 \
     --folder dist/dtc-guides
   ```

   Content files precede per-code lookups, with readback checksum verification.
   Active diagnostics cause uploads to stop; the provisioner never pauses them.
4. Verify installed version, actual reference JSON and browser behavior on Pi.
   Refresh only the scanner browser tab; preserve the separate HUD tab.

Validation: importer fixtures cover branches/source preservation, deduplication,
failure variants, cross-code review flags, missing targets, malformed identity,
duplicate steps and duplicate entries. Production shared-data/SD/transport tests
passed. Chromium and WebKit cover explicit variants, review messages, branch
results, Back, reload/resume, disabled unresolved branches, corrupt guides,
storage failure, module qualification, 800x480 Pi and 375px mobile layout, escaped
source text and absence of diagnostic POSTs. Firmware compiled below OTA limits:
1,372,080-byte application, 120,712-byte global RAM (unchanged from .34).
Prepared SHA256: 666c2d21d5c920a4c97e618e35acf31f23b051998768c93fa33547fd8377c348.
Deployment and hardware verification are recorded separately after installation.

Final review also covered leaving a variant review without starting/resuming:
existing saved progress is retained. Chromium/WebKit regression checks passed
for both that case and the existing dashboard/chart/scrolling flows. The actual
production SD filename validator was compiled and exercised against valid code
and hash names, malformed names and directory traversal attempts; all passed.
Current state: source committed and artifacts staged only; installation awaits
confirmation that the vehicle is parked. No live firmware or SD assets changed.
