# ABS manual Start and Stop controls

Current profile: `1.10.47-abs-manual-start-stop` at
`/abs-pulse-qualification`.

The user explicitly requested removal of the automatic OFF timer. The cutoff
constant, elapsed-time OFF branch, and intermediate ECU feedback read are
removed. No substitute timed cutoff was added.

* **Start** retains the existing stationary/key-on/engine-off confirmation,
  controller identity, fresh prerequisites and acknowledged download, then
  sends one factory ON request.
* After acknowledged ON, no further ECU request is sent until **Stop**.
  Closing/reopening the page does not stop or restart the test. The test page,
  stylesheet, status and Stop endpoint remain accessible while it owns the UART.
* **Stop** sends the verified OFF request and checks stopped feedback. Before
  ON it cancels preparation; during an unconfirmed stop it permits an explicitly
  requested OFF retry without another ON.
* An unrecognized/failed ON still attempts OFF as error cleanup. A successful
  acknowledged Start has no timed OFF. The 20-second preparation limit applies
  only before ON; it never expires the acknowledged holding state.
* Stop-unconfirmed feedback retains ownership and blocks updates until stopped
  feedback or explicit physical-stop confirmation. No healthy motor operation
  is inferred from a command acknowledgment.

The ECU may still end its electrical output independently. This removes the
scanner's timer; it does not prove that the unchanged factory ON request
maintains motor voltage indefinitely.

Native tests execute the actual controller, advance time by 60 seconds across
ordinary uptime and rollover, and verify no OFF or additional ECU request occurs
until Stop. They also cover prerequisites, explicit Stop, failed ON cleanup,
unknown/running final feedback, OFF retry, page reopening and bounded memory.
The one-shot host collector refuses to start this manual profile; use the page
so Stop is available. No new pump activation is part of installation checks.

The installed previous test reported stop unconfirmed. The user explicitly
confirmed ignition OFF and pump/test light physically off, permitting release
and installation. No physical-stop confirmation was inferred from timestamps.
