# Single-pulse ABS qualification — authorized vehicle result

The preceding [OFF-only vehicle exchange](abs_off_qualification_2026-11-17.md)
verified the exact 112-byte download (`7B 00`), OFF reply (`73 23 00`) and fresh
stopped feedback. It did not prove that an energized pump can be stopped, that
the motor physically runs, or that communication loss releases the output.

This profile was prepared offline, then installed and run once after the user
explicitly confirmed readiness and authorized the pump test. The preceding
OFF-only r2 build was replaced by the isolated pulse profile. The normal
dashboard pump button remains disabled; this is not a general actuator release.

## Exact operation

The separate `T1N_ABS_PULSE_QUALIFICATION` build flag, together with
`T1N_ABS_OFF_QUALIFICATION`, selects `1.10.47-abs-pulse-qualification`.
The shared qualification controller supplies identification, fresh prerequisites,
the exact download, bounded reply handling, UART ownership and evidence output.
There is no second diagnostic transport or arbitrary-command endpoint.

The only added actuation payload is the factory packet:

```text
ON:  31 23 00 FF 22 FF 22 00 00 FF 22 FF 22
OFF: 31 23 00 00 22 00 22 00 00 00 22 00 22
```

Both refer only to pump motor relay selector 22. No valves, ECU reset, coding,
security command or fault clear are added. The factory download and both
payloads are matched byte-for-byte to the pinned manufacturer source.

1. Require confirmed parked/key-on/engine-off/OBD conditions, KM20 identity,
   initial stopped feedback, stationary wheels, zero RPM, fresh samples and
   acknowledged actuator download. Failed prerequisites send no ON.
2. Send ON **once**. Record its raw reply. The observed OFF reply format
   `73 23 00` is the expected routine acknowledgment; an unrecognized/negative/
   missing/pending ON reply never triggers another ON.
3. If acknowledged and the complete timing budget fits, read group-03 feedback
   during the pulse. The budget includes P3 before that read, transmit time,
   its 1.4-second receive deadline, and P3 before OFF. Skip this optional read
   if it would jeopardize OFF scheduling.
4. With a recognized ON reply, target OFF transmission at two seconds from
   the first ON transmit byte. If ON is not acknowledged, attempt OFF as soon
   as that bounded receive ends. A possibly delivered ON always requires OFF,
   including a timed-out pending response. This is best-effort cleanup, not a
   claim that an ECU with failed communication accepted OFF.
5. Send OFF once. A still-pending OFF result retains unconfirmed-stop ownership
   without another query. Otherwise read fresh stopped feedback.
6. Finish only with explicit outcomes. Fresh stopped feedback permits return
   to normal monitoring; missing/unknown/running feedback retains the UART
   lease and reports **stop unconfirmed**. Physical stopped confirmation is
   required before release. Never infer stop from an HTTP reply or reboot.
   Firmware update/reboot endpoints also reject while the lease is owned; an
   update cannot silently discard the unconfirmed-stop state.

The ON-to-OFF/verification phase is one contiguous main-loop operation. It
does no HTTP, SD queries, debug output, history processing or scheduler visits.
Its receive/transmit storage is fixed and the evidence buffer is allocated only
in the research profile. Closing/reloading the browser cannot restart the pulse
or cancel its scheduled OFF. Cancellation before ON prevents the pulse. During
the fixed pulse, HTTP controls are served after the device finishes OFF handling.

The two seconds are a **firmware scheduling target**, not an ECU-enforced time
limit or guaranteed physical duration. CPU failure, lost K-line communication,
a stuck relay or an electrical fault can defeat software stop. The operator
must observe the pump and be able to disconnect its electrical supply if it
continues running. Do not deliberately disconnect communications during ON
to test failure behavior on the van.

## Separate interface and authorization

The pulse profile serves `/abs-pulse-qualification` and
`/api/abs/pulse-qualification`. The OFF-only endpoint is not registered in this
profile. Its status honestly advertises `hasOnCommand:true`, and its POST
requires a different explicit confirmation token. An old OFF-only client
cannot start the pulse. Page load performs GET only.

The host collector is GET-only by default. Selecting `--pulse` does not run a
test. Executing one pulse additionally requires all three explicit flags:

```sh
python3 scripts/collect_abs_off_qualification.py \
  --url http://192.168.8.111 --pulse --run \
  --confirm-parked-key-on-engine-off-obd-connected \
  --confirm-one-two-second-pump-pulse \
  --output dist/abs-pump-guide/research/pulse-qualification.json
```

Do not execute that command without current physical confirmation and explicit
ON/pump-operation approval. The previous OFF-only approval does not authorize it.
The host never retries an ambiguous POST, automatically releases an uncertain
stop, or sends arbitrary ECU bytes.

## Evidence to collect

Save every request/reply, diagnostic identity, ON/OFF transmit uptime timestamps,
feedback during the pulse when available, final stopped feedback and operator
observation: **did the motor run, and did it stop?** A relay feedback value is
not proof of motor rotation. If it does not run, retain that negative physical
result; do not claim the diagnostic request failed solely because the pump did.

After a confirmed stop, verify automatic CR2 polling resumes. Do not clear ABS
faults automatically or substitute ESP's `31 05` commands for this ABS routine.

Offline fixtures execute the actual controller and compiled page: prerequisites,
separate confirmation/path, exactly one ON and OFF, lost/negative/pending ON,
missing feedback, worst allowed P3/byte settings, two-second OFF target,
unconfirmed-stop ownership, cancellation, uptime rollover, no TX/RX debug
allocations, and GET-only page load. These tests do not qualify physical behavior.

Other discovered factory tests remain in
[the inventory](factory_test_inventory_2026-11-16.md), with their qualification
boundaries. This trial adds no activation for those tests.

## Prepared build

Arduino CLI 1.5.1 / ESP32 core 3.3.12 compiled the isolated pulse profile.
The final application is 1404944 bytes, below the 1,966,080-byte OTA slot.
Esptool validated the ESP32 checksum and embedded validation hash. SHA256:
`223c3e102a3f40caeb3de21d981f86799cfe1e794b2f3e399592c4423741e6c1`. The normal-profile 1.10.47 rollback image and
verified OFF-only r2 image are retained privately. Installation returned HTTP
200 and the actual API version/profile was verified idle before the single start.

## Actual authorized trial

After the setup procedure (parked, ignition ON, engine stopped, OBD connected),
the user said **"Ready run the pump test"**. The host sent one explicit start.
There was no POST retry, repeated pulse, fault clear, reset or valve actuation.

| Evidence | Actual result |
| --- | --- |
| Controller identity | 00 04 46 64 89, existing KM20 gate |
| Initial wheel/RPM prerequisites | All wheel values 0017 within stationary deadband; engine RPM zero |
| Actuator download acknowledgment | 7B 00 |
| ON acknowledgment | 73 23 00 |
| First ON transmit uptime | 36,911 ms |
| First OFF transmit uptime | 38,911 ms |
| Actual ON-to-OFF transmit interval | **2,000 ms** |
| OFF acknowledgment | 73 23 00 |
| Group-03 feedback before/during/after | Pump feedback byte 6 = **00 in all three** |
| Operator observation | Thought the pump tried to kick on; much weaker than when powering the pump directly |
| Physical stop confirmation | User explicitly confirmed **quiet and stopped** |
| Post-trial scanner | CR2 connected=1, polling=1, busy=0, no error; 79,492 bytes free heap |

Each of the eight stored transactions was independently checked against its
complete echoed request and one correctly addressed/checksum-valid reply.
Private raw evidence: `dist/abs-pump-guide/research/pulse-qualification-20261117-01.json`;
operator observations are preserved in the adjacent `...-01-observation.json`.
The ECU's stopped feedback allowed the lease to release; the operator then
independently confirmed physical stop. Automatic ABS visits remain disabled.

This establishes the factory download/ON/OFF request and reply path on the van
and measures the host OFF scheduling. It does **not** establish healthy motor
operation: the operator heard only a weak attempt and feedback never indicated
running. Do not turn the word "captured" into an all-clear, diagnose a failed
motor from the acknowledgment, or claim that OFF was proven to stop a normally
running motor. Supply/ground/driver/contact behavior remains to be measured.
Release after communication failure was not tested or established.

The user next planned to separate the electronic module and measure the large
contacts between it and the pump motor. No further ABS test commands are
authorized while that work is underway. Ignition must be OFF before disconnecting
the module. These motor contacts differ from the module's battery supply pins:
key ON alone is not a useful test of a commanded motor output. Measure across
the pair during an explicitly authorized command, without assuming either pin
is ground. A no-load voltage reading cannot establish available motor current;
loaded voltage and supply/ground voltage-drop checks are more conclusive.

Factory context: the 2003 chassis manual, printed pp. 37–39, PUMP MOTOR, uses
key OFF/ON before actuation and then checks connector condition, the fused
optional-equipment-relay output feed, both fused B+ feeds and grounds. Its
feed/ground checks use a 12-V test light. Do not invent motor-contact polarity
or connector cavity numbers from that procedure.

### Separately authorized test-light follow-up

The user subsequently reported a test light on the module's positive motor
contact, with the module's harness plugged in, and explicitly requested another
test. One further pulse was run, without firmware changes or an automatic retry.
Download/ON/OFF replies were again 7B 00 / 73 23 00 / 73 23 00. OFF transmission
started 2,000 ms after ON; group-03 motor feedback remained 00 during and after,
and the UART lease released after stopped feedback. Private evidence:
`pulse-qualification-20261117-02-test-light.json`. Test-light brightness and
the other lead's connection have not yet been reported; do not infer the output
or ground condition from an assumed lamp hookup.

### Operator reports roughly 0.1-second light output

The user later reported a brief test-light illumination/beep, estimated at a
tenth of a second, and questioned the command duration. Read-only inspection
of the latest UI-triggered capture found ON TX at 1,350,360 ms and OFF TX at
1,352,360 ms: again exactly 2,000 ms apart. Both acknowledged 73 23 00. Group-03
feedback was still 00 at 1,350,646 ms (286 ms after ON TX), before the later OFF.
Private snapshot: `pulse-ui-inspection-20261117T194546Z.json`. No new actuation
was sent during this inspection.

The evidence proves packet spacing, **not** two seconds of electrical output.
The native routine's wait field in the copied generic ON/OFF packets is zero;
the 2,000-ms delay is in our host controller. The observed brief output leaves
ECU-side hold/cleanup/protection and test-load effects unresolved. Do not infer
a failed control module or healthy sustained actuation from acknowledgments.
Do not lengthen, repeatedly refresh ON, or change native wait values blindly.

Additional offline factory evidence: exceptional-bleeding helper 0x43261C loads
13-byte payloads from VA 0x513FB1/0x513FBE, each with a native wait word 1000.
The first combines selector 32 and pump selector 22, then clears selector 32;
the second clears both. Its loop reissues the operation while checking status.
This is a distinct procedure involving another output, not a safe pump-only
substitute. The generic mode-9 controller instead alternates its existing rows
with host waits/status reads. These observations do not establish that our
single generic ON request maintains motor voltage for the host interval.
