# Additional factory diagnostic tests found — 2026-11-16

This is a research inventory, not a list of enabled scanner features. No listed
test was run. Source is the pinned manufacturer DRB Sprinter program documented
in [factory runner analysis](abs_drb_factory_runner_2026-11-16.md).

2026-11-17 qualification update: the pump's exact actuator download and OFF
request were acknowledged on this van, with fresh stopped feedback afterward.
No pump ON or other actuation test was run. See
[the complete recorded results](abs_off_qualification_2026-11-17.md).

A later, separately authorized single pump ON/OFF trial acknowledged both
requests, with OFF transmitted after 2,000 ms. The operator heard a weak attempt
and confirmed physical stop; feedback stayed stopped throughout. This qualifies
the command/reply path, not healthy pump operation. Details and the next
electrical-measurement boundary are in [the trial result](abs_pump_trial_2026-11-17.md).
No other listed actuator test was executed or enabled.

Later physical observation: the test light reportedly illuminates only about
0.1 second even when the captured ON/OFF packets are 2 seconds apart. Treat
sustained electrical output as unresolved. The exceptional-bleeding helper at
0x43261C has factory 1000-ms wait fields and a repeat/status loop, but combines
pump selector 22 with selector 32. Do not repurpose that multi-output procedure
as a pump-only duration fix. Details are in the trial notes.

The repeatable inspector follows initialization at VA `0x43226C` and its actual
module pointer assignments, then reads each module's declared descriptor count
and label table. It found **17 initialized module tables and 43 variant-specific
generic control-menu entries**. Repeated labels under different masks count as
separate entries. These are not 43 tests verified for this van.

J1979's category-1 records are excluded: that module also uses the category for
ordinary read-only PIDs. Menu category alone is not evidence of actuation.

## ABS-specific procedures

| Candidate | Source | What is established / still required |
| --- | --- | --- |
| Return pump | ABS records 22/23/24; controller 0x4088B4 | Exact on/off/status bindings; remaining qualification in pump information notes |
| ABS warning indicator | ABS records 19/20 | Same downloaded actuator program, selector 02, separate set/clear packets; no vehicle actuation verification |
| Exceptional bleeding | Function 0x4329AC, wheel helper 0x43261C | Factory screens choose a wheel, instruct bleeder/brake-pedal operation, and control pump/valve actions; not a pump-only test |
| Solenoid test with dynamometer | Entry 0x433510, shared procedure 0x432AA0 | Wheel selection and staged inlet-valve/pump actions with brake-force observations; requires appropriate test equipment and complete cleanup qualification |
| Solenoid test without dynamometer | Entry 0x433610, shared procedure 0x432AA0 | Raised-wheel procedure, brake application and wheel-rotation observations; not an unattended test |

The staged solenoid procedure changes downloaded programs: stage 2 loads the
120-byte dynamic routine, and stage 3 restores the actuator routine. Treating
it as a single valve command would omit part of the factory implementation.
It asks about faulty behavior after the cycle and directs connection/fault
checks before repeating. Full exported functions remain private.

Additional CBF capabilities, distinct from ready-made DRB menu tests:

* Wheel-speed min/max routine and the named 15-second wheel diagnostic job.
* Wheel-speed sensor response-threshold routine.
* Static and dynamic diagnostic routines.
* Input/output diagnostics and process-control-byte read/set routines.

Their existence and request definitions are decoded, but operating context,
parameter values, effects and cleanup are not all qualified. The shutdown,
UVZ and variant **coding** downloads are recorded separately; they are not
ordinary actuator tests and must not be offered as such.

The factory ABS table also contains fault read `A1`, fault clear `14` and reset
`11 01`. Finding those definitions does not qualify them on this van. They are
not steps to execute automatically while preparing the pump test; especially,
do not confuse the diagnostic guide's fault-erasure branch with permission for
the pump-control implementation to clear faults or reset the ECU.

## Other module menu candidates

| Vendor module | Source label(s) | Qualification boundary |
| --- | --- | --- |
| ECM | EGR positioner; boost-pressure solenoid; fuel-pump solenoid; fuel-pump relay | Six entries across different variant masks; engine variant/applicability and release must be established |
| SLA / shifter | Backup lamp; locking solenoid | Two entries; lock operation can affect shifter behavior |
| ESP | Return pump | Separate controller and protocol from ABS; not an ABS fallback |
| SKREEM | Central locking | Factory menu entry only; no immobilizer/coding changes inferred |
| CTM | Driver door; passenger/other doors; driver/passenger master-lock LEDs | Four entries; complete door/output behavior not qualified |
| SSM | Turn-signal lamps; indicator display; siren | Three entries; equipment applicability unknown |
| IC / cluster | Warning buzzer; instrument pointer; indicator lamps; instrument LCD | Four entries; procedures/timing unqualified |
| ATC / HVAC | Blower stage 1; compressor clutch; recirculated air; circulation pump; water-cycle valve; A/C auxiliary fan; heater booster | Seven entries; fitted equipment and shared-output masks require qualification |
| Radio | Display light | One entry; installed radio applicability unknown |
| J2190 engine services | Fuel quantity; EGR solenoid; glow-plug relay; A/C control relay; auxiliary glow relay; glow display; fuel shutoff; diagnostic/glow lamp; cruise lamp; low/high fan controls | Twelve variant-specific entries; generic label does not establish OM612 compatibility |

TCM/EGS has no category-1 candidate in these inspected generic tables. That does
not prove there are no transmission test procedures elsewhere in the program.
Verified EGS DTC/environment work remains separate from active control.

### Two concrete distinctions worth preserving

1. The factory **ESP** return-pump request uses `31 05 ...`; the identified
   **ABS** controller uses the downloaded `31 23 ...` program. Similar English
   labels do not make these interchangeable.
2. Factory ATC auxiliary-fan packets match the existing candidate on request
   `30 10 07 FF 40`, but its adjacent cyclic off packet is `30 10 07 FF 00`.
   That is different from relinquishing diagnostic control with `30 10 00`.
   The full FF mask may affect other outputs. This is useful corroboration,
   not permission to enable or broaden the existing unqualified fan test.

## Reproduction and durable records

`scripts/drb_abs_inspect.py` now includes the module inventory and an optional
audit of the original Autel capture. Both use pinned sources and reject unknown
layouts/provenance rather than guessing. Raw descriptors, variant masks,
addresses, labels and capture offsets are kept in the private consolidated
reference and `DRB121.abs-definitions.json`. No full vendor binaries, private
vehicle captures or flash backups are added to Git.

```sh
PYTHONPATH=/home/ant/.cache/t1n-abs-python python3 scripts/drb_abs_inspect.py \
  --exe /home/ant/.cache/t1n-abs-sources/drb121-files/sprinter.exe \
  --reference dist/abs-pump-guide/research/ABSBR901.reference.json \
  --autel-transcript /home/ant/logic-captures/abs_live_uart.txt \
  --output dist/abs-pump-guide/research/DRB121.abs-definitions.json
python3 tests/drb_abs.py
```

Actual pinned-source extraction passed, including the 17 tables, 36 ABS records,
112-byte routine match and 130 captured frames. Nine synthetic tests passed,
covering byte orders/masks, length bounds, both action stages, checksum/address
validation, framing resynchronization and refusal of unknown initializer code.
