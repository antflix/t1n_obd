# Scanner-style faults and unread alerts — 2026-11-02

Version `1.10.40-fault-list-test`, including the .39 full-screen shared viewer.

Pi and mobile now present one list containing codes from the last successful
complete ECU scans. Removed baseline badges, first-scan explanations and the
separate saved-change list. A disconnected ECU is explicitly labeled; saved
results are not represented as a new scan. Unscanned modules remain unknown.
Existing internal baseline/diff logic and the SD DTC event journal are retained
so preexisting faults are not falsely announced as newly developed faults.

A genuinely new code creates one unread notification on the ESP32. Both displays
use its ID for NEW tags and alerts. Opening a code or its alert acknowledges only
that notification, persisted on the scanner. Failed acknowledgment retains the
notification and shows an error. Status changes do not remove unread notices;
a code disappearing from a scan does not dismiss its unread alert. A code that
returns after acknowledgment can generate a new notification.

The fixed 64-entry inbox is stored in one versioned NVS blob, written only for
new notices or acknowledgment, not on a polling timer. It contains fault metadata,
not sensor measurements or another time-series database. Full or unwritable
storage reports an error and retries change processing without silently dropping
unread notices. Existing snapshots, SD records and private reference files remain
in place. The API response remains bounded streaming JSON, with additive fields
`notifications`, per-code `notificationId`, `notificationError`, and `clear`.

POST `/api/monitor/faults/ack` accepts a specific notification ID. The explicit
POST `/api/monitor/faults/clear` requires the confirmation value
`parked-engine-off`, the existing engine session, no active diagnostic operation,
and fresh zero RPM/speed. The payload is the original scanner's engine-only
`14 00 00` clear request (historical implementation in e1807ab); it cannot be
changed by the browser. Other modules remain unsupported. Legacy raw/manual
routes still return 409. No new connection, session override, background clearing,
transport, thread or ECU retry policy is introduced.

A clear succeeds only on positive ECU response 54, then requests a complete
fault readback using the existing scheduler/detail pipeline. UI codes are never
emptied merely because the clear command was accepted. Timeouts, negative replies
and failed readback retain the last successful list. SD history and unread alerts
are not erased by clearing ECU memory. The feature is installed without issuing
any real clear command; live clearing remains unqualified until explicitly used
in a parked, engine-off diagnostic session.

Validation: native production tests exercise notification persistence, duplicate
and reappearing codes, capacity, failed NVS writes, all clear guards, ECU rejection,
and failed readback. Actual pipeline tests verify unread notices survive status
changes and disappearance. Chromium/WebKit fixtures cover both interfaces,
acknowledgment/reload, failed acknowledgment, alerts for disappeared codes,
confirmation/cancellation and retained code lists. Existing offline, sensor JSON,
UART isolation, SD history and browser regressions are also run.

Installation evidence and final build sizes/checksums are stored privately in
`dist/release-1.10.40-manifest.json` and `dist/postupload-1.10.40.json`.
