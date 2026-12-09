# DRB 1.21 cluster buzzer startup history

Source is the pinned Sprinter executable, SHA-256 be85cf4f9ed4db685942cad956bb8d5a84c91162bb0029ecf7d34bcd2d6e46ad, and its saved Home Assistant disassembly. The PE was read as data. No hardware or application execution was involved.

## When the scan runs

The PE initializes 0x50D278 to 1 and 0x5004E0 to 0. At 0x41B5A9 startup selects page 1 in the menu object, then calls the wrapper at 0x41F998. During a refresh, the wrapper first requires a nonzero refresh flag (0x41F9C4) and a clear inhibit word (0x41F9CC–0x41F9D4). It tests the active page at 0x41F9F8–0x41F9FD. Only page 0x48 reaches the scan-flag test at 0x41FA07, calls 0x40D4B8 when armed, and clears the flag at 0x41FA18. The explicit scan action at 0x41CF73 sets the flag and selects page 0x48. Thus a set flag at process launch does not itself schedule a scan. A direct first selection of IC without entering page 0x48 takes the no-scan history.

Module 11's binding at 0x4ED198 + 11×4 resolves to 0x44EB30, leading to the shared link/identification routine at 0x44E910. The donor wake (J2190 row 22, packet 113) writes two scratch bytes. The identity request (SLA row 0, packet 438) writes three. The optional IC keepalive (table 22 logical 8010, packet 446) writes two. All preserve indexes 4–7. The selected actuator row has a zero prerequisite byte and no linked pre-start read or implicit record. The special cluster lamp prompt checks command ID 3, while the buzzer is command ID 1. The selected start reaches 0x408C85 and the builder at 0x42E910. Scratch is initially zero-filled. Packet 776 writes 31 23 01 00 to indexes 0–3 and sends all eight bytes. The direct first start is therefore **31 23 01 00 00 00 00 00**. Its computed compact frame is **88 69 F1 31 23 01 00 00 00 00 00 37**.

## Scan history before first cluster entry

The loop at 0x40D4B8 proceeds in module order 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 18, 19. The normal nonzero wake-status exits skip the identity and fault constructions for that module. The ordinary 0x40DD94 fault-call gate at 0x40E042–0x40E04C skips the fault dispatch on the failure placeholder. ESP and ABS have additional guards. A built request changes scratch before its response is known, so an identity or fault timeout after construction cannot undo its write.

The table below tracks all ordinary scan constructions that reach at least index 4. The other wake, ID, fault, session-end and ACM probe records in the traced scan build at most four bytes. The ACM direct probe uses local/result storage. RX status/result buffers are separate from 0x570E90.

| Scan module | Builder call or fault dispatch | Packet | Actual writes to indexes 4–7 |
| --- | --- | ---: | --- |
| 0 ECM fault | 0x40E157 | 436 | 02, then indexes 5–7 preserved |
| 1 TCM and 3 ESP fault | 0x40E185 / 0x40E234 | 482 | 18, then indexes 5–7 preserved |
| 7 CTM fault | 0x40E331 | 480 | 00, then indexes 5–7 preserved |
| 9 CHM identity | 0x40D9B1, donor table 16 row 5 | 624 | FF FF FF 00 |
| 13 ATC fault | 0x40E429 | 482 | 18, then indexes 5–7 preserved |
| 16 HBM identity and fault | 0x40DC7F / 0x40E46A | 624 / 627 | FF FF FF 00 |
| 18 RFH fault | 0x40E48E | 482 | 18, then indexes 5–7 preserved |
| 19 radio fault | 0x40E4B1 | 482 | 00, then indexes 5–7 preserved |

Packet 436's extra FD is taken from the working parameter byte set to 02 at 0x40E140. Packets 480 and 482 use descriptor +26 for that byte because their flag bit 0 is clear. Packet 482 has different descriptor values for radio and the other listed modules. The builder loop at 0x42F1DA–0x42F1EA includes the byte at the declared length, so the four-byte fault requests also write index 4. Packets 624 and 627 declare seven bytes and write eight. They are the longest ordinary scan writers reaching this buffer. Packet 627's dynamic parameter at index 1 is set to 01 at 0x40E44D and does not affect the tail.

Examples from the written source paths:

| Specific entry history | Bytes 4–7 before buzzer Start |
| --- | --- |
| Direct first selection, no scan page | 00 00 00 00 |
| Scan runs and all wakes fail before tail-writing constructions | 00 00 00 00 |
| ECM fault construction is the only tail writer | 02 00 00 00 |
| CHM or HBM identity constructed, with no later index-4 overwrite | FF FF FF 00 |
| HBM identity/fault constructed, then RFH fault constructed and radio wake fails | 18 FF FF 00 |
| HBM identity/fault constructed, then radio fault construction reached | 00 FF FF 00 |

A scan in which all ordinary listed constructions are reached has the final radio case. Its computed buzzer frame is 88 69 F1 31 23 01 00 00 FF FF 00 35. A failed reply need not imply a clean scratch buffer. The actual scanned values follow from which host branches ran. These examples model a first direct IC entry or an IC entry immediately after one scan. Other jobs can have other predecessors, handled by the existing scratch model. No actual scan history or ECU acceptance is inferred from the static source.

## Verification

The audit now accounts for **51/51 reviewed ordinary host paths**. The added offline checks cover the scan wrapper gate, no scan, all failed wakes, a timeout after the longest identity construction, later index-4 overwrites, and exact request framing for the direct first entry. This scope is the previously tracked ordinary host set. It does not attest to physical actuator behavior or the real RFH reply.
