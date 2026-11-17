# ABS pump test: required information and remaining qualification

Research state as of 2026-11-16. No vehicle commands, firmware installation or
device configuration changes were performed for this investigation. Protocol
preparation was tested offline and retained privately; production firmware
sources remain unchanged. The WebUI pump control is still disabled.

2026-11-17 update: a compile-flag-gated OFF-only reply collector is now in the
development sources. The normal profile and disabled pump control are preserved.
See [qualification notes](abs_off_qualification_2026-11-17.md) for its fixed
request plan, memory constraint, verification and remaining hardware evidence.

Authorized 2026-11-17 qualification has now observed the exact actuator download
reply **7B 00**, factory OFF reply **73 23 00**, and fresh group-03 stopped
feedback on the identified controller. No ON request was sent. The unverified
items below now apply to ON operation/physical pump motion and communication-loss
release; the download/OFF-specific reply gap has been resolved.

Later 2026-11-17: the separately authorized single ON/OFF trial also received
**73 23 00** for ON, and transmitted OFF exactly 2,000 ms after ON. The operator
heard only a weak attempt, and group-03 feedback stayed stopped before/during/
after. The operator explicitly confirmed quiet/stopped afterward; CR2 logging
resumed. See [the complete trial result](abs_pump_trial_2026-11-17.md).
The factory command/reply path is established; healthy pump performance and
release after communication loss are not established. No repeat actuation is
authorized while the user removes/probes the electronic module.

## Source-backed test contract

| Item | Information established | Evidence |
| --- | --- | --- |
| Controller | Bosch ABS, independently identified as ABSR_5_7_KM20 | Existing Autel capture, CBF variant membership, current identification gate |
| Interface | OBD9; existing RX33/TX32; ECU 34, tester F3 | Verified wiring and capture; DRB module 15 |
| Initialization | Existing successful fast initialization accepts C1 43 46 | Autel and ESP32 read-only verification; do not change it because of a CBF keyword discrepancy |
| Request framing | Explicit ABS length: 80 / 34 / F3 / payload length / payload / additive checksum | Captured Autel traffic and factory sender |
| Preparation | CBF service 8, DL_RT_Stellglied_Diagnose, 112-byte download | Exact match to factory executable VA 0x514E68 |
| Pump on | Factory packet 659, four FF/22 actions, zero wait | ABS descriptor 22, labelled RETURN PUMP |
| Pump off | Factory packet 660, four 00/22 actions, zero wait | Adjacent ABS descriptor 23 used by operator-stop path |
| Feedback | Request 2A 01 03; response prefix 6A 03 00; byte 6: 00 stopped, FF running, other values unknown | CBF layout, factory associated-data row, captured stopped value |
| Normal cycle | Factory host alternates the two requests with nominal subsequent two-second intervals | Controller 0x4088B4 and descriptor control byte 29 |
| Normal Stop | Factory controller sends the adjacent off request after its current interval | Traced operator-key exit branch |
| Communication loss | Automatic physical release is not established | Zero ECU wait, and factory host timeout does not prove motor shutdown |

Exact diagnostic payloads (not raw electrical waveforms):

```text
ON:      31 23 00 FF 22 FF 22 00 00 FF 22 FF 22
OFF:     31 23 00 00 22 00 22 00 00 00 22 00 22
FEEDBACK:2A 01 03
```

The request contains only selector 22, named Pumpenmotorrelais (MRA). No valve
selectors are inserted. Do not replace the command values with an inferred bit
value, substitute the ESP controller's commands, or add an undocumented session,
security unlock, reset, coding write or fault clear.

The complete download is retained in the private consolidated reference. Its
SHA256 is `2b1ce8c8600fa14ef32e84df188da4a0e7dbc6844e615d023219556ea80fd70f`.
The pinned CBF/factory hashes and addresses are in
[the factory runner notes](abs_drb_factory_runner_2026-11-16.md).

## Important correction from the actual Autel recording

The archived transcript is `/home/ant/logic-captures/abs_live_uart.txt`:

* Text SHA256: `1f4ae3993052b5db2d4dd6711e5e983a49c650b92ae307aa6cbdc12710432989`.
* Decoded 1423-byte stream SHA256:
  `ea592b32898f9227164ac575efed5c096e2216ebb43d5c6eb6ae387d731845ea`.
* 130 address/length/**additive-checksum**-validated frames; 68 bytes outside
  those frames are retained as skipped/noise. This is not a CRC calculation.
* Its 107-byte download exactly matches **CBF service 10**, variant coding.
  It does not contain the 112-byte pump routine, pump-on or pump-off requests.

Observed exchanges include:

```text
3B 00 [the 107-byte coding routine] -> 7B 00
31 23 00 07 FF                   -> 73 23 00
31 23 00 05 FF                   -> 73 23 00
31 23 00 0D FF                   -> 7F 31 00
```

Consequences:

1. Do not derive a Bosch downloaded-routine response by adding 40 to the
   request SID. Generic KWP describes 31/71, but this controller actually sent
   73 to 31 in the captured routine context.
2. `7F 31 00` is a **negative response**, even though its NRC byte is zero.
   A zero NRC must not accidentally turn that into success. Its precise meaning
   is not invented here.
3. This recording confirms the protocol family and working native download;
   it does **not** qualify the exact pump routine's reply format.
4. An acknowledgment, a routine result, pump feedback, and physical motor
   rotation are separate evidence. The operator must observe whether it ran.

The generic KWP reference is DaimlerChrysler's 2002 requirements, sections
3.17 and 3.24. It defines response identifiers and echoed local identifiers;
it is not a substitute for this Bosch controller's observed behavior:
https://andrewrevill.co.uk/ReferenceLibrary/OBDII%20Specifications%20-%20KWP2000%20DaimlerChrysler%202002.pdf
Local PDF SHA256:
`a2da073eaf14794a11b239198b38b3a97dc112f9cf9561459deaae7a07e3845d`.

## Factory diagnostic procedure and limits

The 2003 chassis manual, printed pp. 37–39, first records/clears ABS faults,
cycles ignition and checks whether the pump fault returns. Its next branch
cycles ignition again, commands the pump, and asks whether it runs. Later
branches check connectors, power feeds and grounds. Fault clearing is a separate
explicit operation, not an automatic side effect of opening or running a test.

Source: https://www.mercedes.gen.in/Downloads/Sprinter%202003%20Svs%20Manual/18865-va-chassis_sgmldiag.pdf#page=39

That manual does not specify a pump run duration. The recovered host cycle
provides timing evidence; it does not establish a universally safe continuous
run limit. The first factory iteration also skips the normal timed-wait branch.
The host's 300-second watchdog is **not** a verified motor-off deadline.

## Implementation findings retained for the next step

* Current `buildKwpFrame` rejects payloads over 63 bytes, before the 80-byte
  transmit buffer matters. The download requires an ABS-only 117-byte frame.
  Increasing the array alone would not fix it.
* A private prototype encodes that frame in fixed storage and preserves every
  existing short ABS frame and other modules' compact frames byte-for-byte.
  Native fixture checks passed; it is not applied to the firmware.
* No heap-backed full-response builder, HTTP work inside UART receive, new
  browser history, automatic ABS visits or CR2 manual overrides are needed.
* A host-timed two-second pulse needs reliable stop scheduling. The main loop
  also serves HTTP/SD work, so a delayed loop is not a hard motor-off guarantee.
  Do not solve that by adding nested HTTP work back into the receive loop.
* A zero-wait factory on request leaves release as a separate responsibility.
  Do not claim an ECU-enforced timed pulse by changing its parameters without
  separately qualifying that behavior.

## What still prevents claiming a ready-to-run pump test

The exact actuator routine's acceptance/result behavior has not been observed
on this van, and release after transport failure has not been established. The
factory sender's generic frame-success flag is too weak to prove either.

The next qualification should first establish the known routine download,
**off request**, and fresh stopped feedback, without sending on. That can settle
the remaining reply interpretation before a short supervised pump trial. Stop
must be attempted after a possibly delivered on request even if its reply is
lost. A failed/unconfirmed off or unavailable feedback must remain visibly
unconfirmed; neither logging restoration nor a UI acknowledgment proves release.

Any live qualification changes diagnostics and needs current confirmed parked
conditions and explicit authorization. It has not been attempted during this
offline work. This section describes the concrete missing evidence, not another
undocumented command to try.
