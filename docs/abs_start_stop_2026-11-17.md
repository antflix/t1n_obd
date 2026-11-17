# ABS test Start and Stop controls

The user requested separate Start and Stop buttons after observing only a brief
test-light flash. This changes operator control, not the factory request bytes
or the unresolved electrical duration of the output.

The experimental `1.10.47-abs-start-stop-test` profile keeps the same test URL:
`/abs-pulse-qualification`. It provides:

* **Start**: explicit existing stationary/key-on/engine-off confirmation, KM20
  identity, fresh wheel/RPM checks, initial stopped feedback, and acknowledged
  routine download before one ON request. No repeated ON or native-wait change.
* **Stop**: `/api/abs/pulse-qualification/stop` queues OFF without requiring the
  Start checkbox again. Before ON it cancels preparation. After ON it sends the
  verified OFF request and checks stopped feedback. During unconfirmed stop it
  permits an explicitly requested OFF retry, never another ON. With no active
  test it reports that fact and does not acquire an ECU session.
* **Automatic OFF**: retains the two-second target as a backup. It is a host
  scheduling target, not an ECU-enforced or guaranteed physical run duration.
* Start/Stop request feedback, retained raw evidence, and explicit unconfirmed
  stop state. No "pump running" indication is inferred from an acknowledgment.

The former blocking two-second phase is replaced by explicit state between
transactions, so the HTTP Stop handler can run before the automatic OFF.
UART receive still performs no HTTP work. Stop/deadline processing has priority
before the next HTTP request. Standard WebServer middleware defers unrelated
large/SD responses while an ON request is outstanding, and background SD history
queries are deferred for that brief window. No custom HTTP transport, timeout
patch, new task, parallel UART access, or browser history is introduced.

An individual diagnostic receive remains bounded by its existing 1.4-second
deadline. Stop cannot interrupt a UART frame already being received. Network
request parsing/transmission and CPU scheduling also mean this is not a hard
real-time physical cutoff. Physical verification/power disconnection remains
necessary when stop is unconfirmed.

The shared controller, fixed capture buffers, streaming JSON, autonomous owner
guard and disabled unattended ABS visits are preserved. No additional SD files
or persistent settings are introduced. Page load remains read-only. Installation
and verification must not automatically run another ON test while the user is
working at the exposed motor contacts.

Native checks execute the actual code for manual Stop before ON, manual OFF
before the two-second target, automatic OFF, stopped/unknown/running feedback,
lost/pending command replies, cancellation, rollover, ownership and middleware
deferral. The compiled page is exercised in a JS fixture: load GET only,
explicit Start confirmation, and Stop posting to its separate endpoint.
The OFF-only profile and host collector fixtures remain covered.

These controls do not resolve the reported ~0.1-second output. The existing
factory ON packet still has native wait zero. Do not use this change as evidence
that the module can or should sustain motor voltage for two seconds.

## Build and installation

The application compiled with ESP32 core 3.3.12 at 1,407,744 bytes, below the
1,966,080-byte OTA partition; static globals remain 124,304 bytes. Esptool
validated its checksum and embedded validation hash. Application SHA256:
`1bcf5c3b0395f34559d450da8dd3b9c4d70457a520f998a4a1847b61e8e9a564`.

An initial pre-install check found the old test still owned diagnostics and
correctly prevented upload. Its later API state recorded operator confirmation
of ignition OFF and physical stop, releasing the lease. That old capture also
retains FF motor feedback after an acknowledged OFF; do not discard this
uncertainty merely because the operator subsequently confirmed stop.

OTA then returned HTTP 200. Actual status confirmed the new firmware version
and idle state. GET of the installed page confirmed separate **Start** and
**Stop** controls. POST Stop while idle returned "No active pump test" without
acquiring a session or sending an ABS command. No new ON test was initiated
as part of installation verification. Native fixtures cover the active Stop
path; actual active-stop electrical behavior still requires user observation.
