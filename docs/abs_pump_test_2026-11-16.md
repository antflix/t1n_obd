# ABS pump diagnostic procedure — 2026-11-16

## Delivered scope

The normal WebUI's ABS Live Data view opens a full-screen, touch-scrollable
factory-procedure summary. This is an explicitly read-only guide. Pump activation
is unavailable; the disabled control explains why. Opening/closing it sends no
requests and does not change automatic monitoring, UART ownership, or module.
No actuator request, download, fault clear, or diagnostic-mode override was added.

This is **not a completed active pump test**. Do not describe it as one.

Later investigation found the manufacturer's DRB Sprinter program, an exact
match to the CBF actuator download, pump-on/off/status bindings and its cyclic
controller. See [factory runner analysis](abs_drb_factory_runner_2026-11-16.md).
This supersedes earlier statements below that factory pump parameters were
unavailable. Communication-loss release and hardware behavior remain unverified.

Further executable decoding is recorded in
`docs/abs_cbf_executable_decode_2026-11-16.md`: 589 PAL instructions decoded,
nine paths stopped at four unsupported opcode values, and a complete 103-byte
candidate actuator instruction listing. This remains a partial file decode;
the ECU CPU/ABI and physical pump start/stop behavior are unverified.

## Factory evidence

The exact 2003 VA chassis diagnostic manual, publication
`18865-va-chassis_sgmldiag.pdf`, printed pp. 37–39 (PDF pp. 39–41), documents
the pump-motor diagnostic sequence for Bosch 5.7 ABS/TCS. In this edition the
actuation step follows a pump fault returning after fault erasure and an ignition
cycle. This differs from the 2004 flow; the UI follows the 2003 branch.

Source:
https://www.mercedes.gen.in/Downloads/Sprinter%202003%20Svs%20Manual/18865-va-chassis_sgmldiag.pdf#page=39

The procedure calls for motor actuation, but supplies no wire request, pump run
duration, or release sequence. It also calls for ABS fault erasure: the WebUI
does not automate or substitute engine fault clearing for that step. The guide
links the full circuit checks rather than inventing connector pin assignments.

The Sprinter DRB III Technician Guide describes F4/STOP and generic cyclic
actuator operation. Its example cycle interval is not an ABS pump duration and
does not establish the corresponding release command.
https://diysprinter.co.uk/reference/Sprinter_DRB_III_Tech_Guide.pdf

## Definition recovered and inspected offline

Recovered ABSBR901.cbf, GPD 3.77, 2012-05-10, 176340 bytes. SHA256:
`3c9518b96ec61d6b43373147c7d13902b511214d6340cc94049ab4c303aa35fa`.
This exactly matches the definition used for the earlier KM20 live-data mapping.
The private binary and full extraction are not committed.

The definition contains `FN_RT_Stellglied_Diagnose` (global service 81), a
13-byte parameterized request, with four command/output pairs and a wait field.
Its function description requires waits in 20 ms steps; the native input
presentation is labelled milliseconds. The encoded unit and allowed multiples
must be checked before constructing a request. It also contains
`DL_RT_Stellglied_Diagnose` (global service 8), a 112-byte downloadable routine.
The raw default function request is not a verified pump-only command. Native
input tables, routine dependencies, response behavior, stop/release and loss of
communication behavior must be resolved before any implementation can run it.

### Further offline investigation (no capture tool required)

The internal native presentation table (index 3) explicitly maps output selector
`0x22` to `Pumpenmotorrelais (MRA)`. Brake inlet/outlet valves have different
selectors. This identifies the intended output, not its activation command.
The command-byte presentation (index 2) supplies a numeric byte without named
on/off values. Both the function and downloadable routine are listed for
`ABSR_5_7_KM20`; their presence alone does not establish safe operation.

The function input layout is: three fixed bytes, command/selector pairs at
bytes 3/4 and 5/6, a two-byte wait at 7/8, then command/selector pairs at
9/10 and 11/12. An offline candidate MCS-96 disassembly of the downloadable
routine is consistent with two output actions, a wait, and another two actions.
This interpretation is not independently verified against the ECU processor
or runtime caller. It must not be used as a confirmed command specification.

The candidate code reads words at `0x20A2`, `0x20AC`, and `0x20A6`.
The first two supply pointers/base addresses, and the third participates in a
time comparison. Their memory classification has not been established; the
earlier description of all three as "ROM tables" was too specific.
Without their contents and the caller, output polarity, command interpretation,
timing and completion/release behavior remain unresolved. A wait parameter is
not proof of a maximum pump run time. No ECU memory reads or routine downloads
were attempted. The offline scratch decoder and native-table extraction are
preserved with the private research artifacts, outside version control.

Instruction reference used for the candidate offline decode:
https://github.com/mamedev/mame/blob/master/src/devices/cpu/mcs96/mcs96ops.lst
The original BSD-3-Clause source header is retained in the private copy.

### Existing public tools checked

Reuse existing structural readers rather than treating CBF extraction as a new
format-reversing project. The earlier focused reader already follows
`rnd-ash/OpenVehicleDiag/CBFParser`, whose README documents CBF-to-JSON export.
`jglim/CaesarSuite` provides Trafo for simplified JSON export and the underlying
Caesar library. Its main README explicitly lists diagnostic-script decoding as
a limitation, but the `v2` branch additionally contains interpreter and
disassembler implementations. The main README alone is not a complete account
of that branch's capabilities.

Sources:
https://github.com/rnd-ash/OpenVehicleDiag/tree/main/CBFParser
https://github.com/jglim/CaesarSuite
https://github.com/jglim/CaesarSuite/tree/v2/Caesar/Interpreter
https://github.com/SerdarMSC/CBF-Decoder/blob/main/caesar_struct.py

Ran the last project's structural Python reader unchanged against this exact
ABSBR901 file, offline. It returned 137 service definitions with no reported
service parse errors and confirmed the 13-byte actuator template and parameter
positions. This establishes agreement of structural readers, not complete
semantic validation. Its exported command presentation likewise contains no
named on/off enumeration. The service JSON is preserved privately as
`dist/abs-pump-guide/research/ABSBR901.upstream-services.json`.

Using the v2 interpreter's documented PAL function-table layout, inspected the
single PAL script header at file offset 165766. Its 11 named functions cover
wheel-speed processing and variant-coding operations. Service-code references
are present for those operations, but not for `FN_RT_Stellglied_Diagnose`.
This particular script therefore supplies no identified pump-test wrapper.
The ECU-side downloadable actuator routine is distinct from this host-side PAL
script; do not use one instruction decoder for both.

Searches for ABSBR901 and the actuator qualifier did not locate a verified
public Sprinter KM20 pump-only implementation. This is a search result, not a
claim that no such implementation exists. No vehicle requests were made during
this comparison, and no firmware or served UI changes resulted.

### Complete-file reference export

Generated a consolidated private reference using the two existing readers and
the additional structures documented by CaesarSuite v2. Artifacts:

- `dist/abs-pump-guide/research/ABSBR901.reference.json`
- `dist/abs-pump-guide/research/ABSBR901.reference.html`
- `dist/abs-pump-guide/research/export_reference.py`
- `dist/abs-pump-guide/research/reference_view.html` (viewer template)

The standalone HTML embeds the complete JSON and needs no web server or network.
It provides section search, a variant filter for services, request/response
parameter tables, and JSON export. Original bytes are retained in the JSON as
base64 so the reference remains tied to the exact source, including fields not
yet interpreted. This preserves unknown data; it does not count as decoding it.
No diagnostic execution controls are included.

Inventory: 137 services, five variants with service/fault membership, 36 global
DTC definitions, 34 measurement presentations, ten native parameter
presentations, five coding domains with fragments/defaults, one PAL script
with 11 named functions, one communication interface/subtype, and 2,373 strings.
Native enumeration entries, scaling, bit positions, source record addresses,
communication parameters and script references are included. Coding values in
the definition are not a readback of the vehicle's coding.

Variant patterns use CaesarSuite v2's issue #57 correction for four inline ECU
ID bytes rather than OpenVehicleDiag's older pointer-based interpretation.
Script bodies and the download routines' ECU execution semantics remain
unresolved and are labeled inside the reference. The artifact is a complete
inventory and expanded structural extraction, not a claim of complete semantic
reverse engineering.

Validation passed: source base64 round-trip and SHA256, contiguous source-region
inventory, every declared pool's record count, all variant service/domain
references, all request-parameter bounds, the native pump selector, agreement
of both readers on every service qualifier/request, and exact HTML/JSON data
agreement. JavaScript syntax and a Node DOM fixture passed across all sections,
detail rendering, the KM20 service filter (111), and actuator search (three).
No network requests were made by the viewer fixture. Physical browser layout
was not inspected. No scanner upload or firmware changes were needed.

The current short-request transport limit is another reason not to drop a
112-byte download into the working K-line path. No transport changes were made.

Prior captures identify the vehicle's variant as ABSR_5_7_KM20, ID prefix
`7C 00 00 04 46 64 89`. Existing group `2A 01 03` provides pump feedback;
neither that saved status nor an ECU acknowledgment proves physical rotation.

## Required before enabling active control

Obtain and verify the actual pump-only start/stop sequence and dependencies.
A DRB III/DAS capture with its screen prompts is one possible evidence source;
a sufficiently complete diagnostic-job definition is another. The user does
not have a capture-capable scanner. Establish
the variant's prerequisites, bounded operation, and behavior on timeout, browser
disconnect and scanner reset. Then add exclusive diagnostic ownership, immediate
stop/release and explicit local initiation, with offline fault tests before a
supervised stationary-vehicle test. No unknown-timeout actuator is enabled here.

## Validation and installation

Run `node tests/abs_pump_guide.cjs` and `node tests/mobile_view.cjs`.
The change is HTML/CSS/browser code inside the existing page asset. It needs no
new runtime buffers, JSON endpoints, polling loop work, or firmware restart when
installed as `/www/index.html` on a mounted SD card. Preserve the prior asset
and verify the served page after installation. The firmware version remains
1.10.47 because an SD page update does not replace the application binary.

Installed the index page and updated its checksum in the existing SD manifest on
192.168.8.111. Both uploads and the served root page were verified byte-for-byte.
Before installation, the served page exactly matched the clean .47 source.
Original index/manifest backups and private research are in the ignored local
`dist/abs-pump-guide/` directory. Index SHA256 after installation:
`0a7c8e4053fa286279d3bd25ac0a6b7e08f8f12e12d4182640aaacc87b543609`.
Both targeted Node checks passed; the guide check is registered in the existing
offline test runner. No firmware reboot or active diagnostic test was performed.
Physical touchscreen behavior has not been user-verified.
