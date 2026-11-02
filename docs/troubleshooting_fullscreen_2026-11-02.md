# Full-screen troubleshooting interface — 2026-11-02

Source version: `1.10.39-guide-interface-test`. Prepared locally; not deployed.

## Display changes

The shared Pi/mobile troubleshooting viewer uses a native full-viewport dialog.
The host temporarily moves outside the Pi application transform, then returns
when the user closes it. This fills both 800×480 and larger scaled displays.
Instructions use 22px text (20px on phones); answer buttons remain at the bottom.
The full original procedure uses the same full-screen dialog. X and Escape close
it and restore the previous interface. Native touch scrolling is retained.

The previous narrow sidebar and Save & exit button are removed. Step and answer
bookmarks are still saved automatically on the display, bounded to eight trails
of at most 64 entries. These are navigation preferences, never measurement history.
Source procedures remain read-only. Closing the dialog does not command the ECU.

## Fault condition selection and terminology

Existing reviewed ECU sub-fault selection remains required. A unique match opens
the source automatically. Multiple matching conditions sharing one source file
now open that procedure directly and list the matching conditions together.
Different procedures still require selection. Missing, conflicting or unmatched
sub-faults never substitute a guessed procedure. Library browsing remains manual.

CR2 reports a failure mask with independent condition bits; EGS reports a symptom
identifier. A scanner-specific hyphen suffix cannot be equated universally with
the raw CR2 mask. No numeric suffix is fabricated by this change.

Current baseline fault cards say Saved fault; history says Present at first scan.
Recent saved changes becomes a collapsed Fault history section with a plain-language
explanation. Raw masks/status appear under Technical details in fault details.
Backend BASELINE/NEW/STATUS_CHANGED/SUBFAULT_CHANGED/NOT_REPORTED enums are unchanged.
Not seen on later scan does not claim a repair or a successful fault clear.

## Validation and scope

- Offline checks passed, including bounded JSON and shared SD data checks.
- Shared fault client checks passed, including friendly event names and mask decoding.
- Chromium and WebKit troubleshooting tests passed: full viewport (800×480 and
  1024×600), 375px phone, source review, automatic common-procedure match, branching,
  back/resume, close/restore/Escape, full procedure, unavailable SD, corrupt source,
  unmatched subtype, and GET-only behavior.
- Chromium and WebKit Pi tests passed: touch scrolling, fault history/details,
  SD charts, offline/storage errors and recovery.
- The 800×480 screenshot was inspected.
- Firmware compiled: 1,376,164 application bytes of 1,966,080 available. Static RAM
  remains 121,848 bytes, unchanged from .38. Artifact SHA-256 checksums are recorded
  in `dist/release-1.10.39-manifest.json`.

No diagnostic transport, scheduler, sensor streaming, logging, fault scanning,
SD journal, reference schema or procedure content changes. Existing schema-3
reference files remain compatible and do not need replacement.
