# Stationary speed / ABS communication investigation

User reports no gear changes, ABS communication fault, and roughly 200 mph rear
wheel speed while stationary. User confirmed key ON, engine OFF, battery cycled,
ABS connector seated, and scanner reconnected. Do not run pump actuation or
clear fault evidence during this investigation.

Read-only evidence is retained privately under
`dist/abs-pump-guide/research/stationary-speed-investigation-*.json` and
`stationary-egs-20261117.json`.

* Fresh CR2 RPM and speed are zero; battery approximately 12.49 V.
* Fresh CR2 fault snapshot includes P2203 mask 0x21 and P0500 mask 0x01.
  These are ABS/CAN-related fault definitions; raw status is retained and no
  unverified active/stored status-bit interpretation is claimed.
* Initial EGS snapshot was old, not a fresh scan. During the normal visit at
  uptime 245.9 seconds, the EGS fast initialization received no valid response:
  `81 20 F3 81 15 02 E2 00 80 CE 0E 80` (includes request echo).
  No fresh EGS speeds or DTCs were obtained. Engine reconnected afterward.
* EGS52 CBF field offsets 144/160 bits and scale 0.1 km/h agree with the current
  group-31 rear/front speed conversion. No unavailable-value sentinel has been
  established, so do not change values to zero or guess a sentinel.

Added `mode=read-only` to the existing experimental ABS capture controller,
requiring `confirm=parked-key-on-engine-off-read-only`. It runs only the first
three existing entries: group 03 status, group 01 wheel speeds, group 04 engine
RPM, after existing connection/identity checks. It stops before download/ON/OFF
even when feedback says running or wheel/RPM values are nonzero. Unknown mode
strings are rejected. No new task, transport, arbitrary sender, or data store.
GET remains passive. Manual pump behavior and engine clear-button fix retained.

Native controller regression passed, including read-only success, nonzero
wheel/RPM/feedback, overflow, and asserting no download or actuator request.
Research profile: `1.10.47-abs-manual-start-stop-r3`.

## Installed/read-only results

OTA returned HTTP 200; running r3 verified. Application 1,407,856 bytes, SHA256
`d65349bfed1fc61b17e5f878c07da359aedeb7bd2e62cea8abedab204fe34ee5`;
image checksum/hash valid; static RAM unchanged at 124,304 bytes.

Two explicitly read-only ABS attempts failed to obtain a valid StartCommunication
reply. Raw RX, including TX echo:

* `81 34 F3 81 29 22 57 E4`
* `81 34 F3 81 29 5E 48 E4`

RXD followed the scanner's low/release line check on GPIO33/32. This does not
prove the complete cable or ECU transceiver healthy. No identity, fresh wheel
speeds, routine download, ON, or OFF were obtained/sent. Ownership released;
autonomous engine recovery continues. No DTC was cleared. Captures are private
`abs-read-only-stationary-20261117*.json` in the research directory.

Factory 2003 chassis manual printed page 51 (PDF page 53) lists CAB connector:
1/5 grounds, 2/6 fused B+, 23 fused optional-equipment relay output, 11 K-line,
24 CAN+, 40 CAN-. These are CAB connector cavities, not OBD pins. Previous
reported pin1/pin2 checks alone do not establish the other feeds/ground healthy.
Next physical check: key-on supply at CAB pins 6 and 23 and ground at pin5,
before concluding an internal ECU failure or changing wheel sensors.

Source: https://www.mercedes.gen.in/Downloads/Sprinter%202003%20Svs%20Manual/18865-va-chassis_sgmldiag.pdf
