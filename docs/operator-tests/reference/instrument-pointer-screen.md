# Instrument Pointer: display flow and expected gauge behavior

For 2003 Sprinter / relevant INSBR901 cluster. Offline evidence: DRB 1.21 branch records and the user's original Xentry cluster definition. Separates exact screen evidence from physical expectations. No test was sent.

| Phase | Verified DRB path | What to look for / limits |
| --- | --- | --- |
| Menu | Instrument Cluster actuator entry `INSTRUMENT POINTER` (module 11 row 69, menu dispatcher 0x409C6C) enters shared run handler 0x4088B4. | Label verified. No needle-specific prerequisite screen is established. |
| Actuation | Row 69 starts `31 23 02`, mode 8D, group 0. No dedicated gauge-position polling result in this branch. | Matching Xentry definition says all gauge needles first go to zero, then move toward full scale over six seconds, then the actuator test exits. That is a physical expectation, not on-screen DRB wording, and it does not specify analog calibration values or prove behavior on every fitted cluster. |
| Timed stop or exit | Adjacent row 70 requests `32 23 01`. The normal user-abort path also invokes IC logical 9001 resolving to the same bytes; repeated actions need not be distinct commands. | Confirm the pointers return to normal readings. Generic OEM actuator examples show F4 STOP, but the needle-test layout itself has not been recovered. |
| Timeout / no reply | Shared host asks whether to restart; that path bypasses ordinary adjacent/IC abort sends. | No software confirmation of stopped movement follows from the prompt. Exact pointer-test UI text and keys still need tracing from the pinned executable. |

## Sources

- Original INSBR901.cbf SHA-256 869e64db6750f4ba3bd6154ac406ef6041f049159a1b6fff275c9d3d99b180ae. Needle-actuation qualifier at file 0x2A3FA and matching payload at 0x2A4E0. Descriptive German text at 0xE020–0xE10C. Generic routine-stop qualifier at 0x29644, matching payload at 0x296E8.
- [Factory Sprinter DRB III Technician Guide, generic actuator screen examples](https://www.diysprinter.co.uk/reference/Sprinter_DRB_III_Tech_Guide.pdf#page=17). Its illustrations are expressly generic, not exact transcript evidence for this test.
- Pinned DRB executable/backing assembly not directly re-openable on this pass. This is not a claim to have resolved the pixel layout or literal running/exit text. Once the source host is available, follow the renderer calls for row 69 through 0x4088B4, map the selected label, running, normal Stop, and timeout text separately, and only then fill in exact screen wording.
