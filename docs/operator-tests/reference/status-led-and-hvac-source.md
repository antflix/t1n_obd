# Status LED and remaining HVAC operator details

Static cross-check only. No vehicle input/output or diagnostic executable was run.

## SSM Indicator Display (#21)

Pinned DRB module 10 row 16 packet 800 and row 17 packet 801 alternate the Status LED's On/Off states. Normal Stop sends the Off state; the timeout/decline route does not. There is no linked physical LED feedback or separate release in that ordinary DRB path.

The original EDWBR901 CBF (89,960 bytes, SHA-256 77d3c3919a3f56f0f35882f95eab12ec2150aba49fc8cc06ad138732dbc00365) independently identifies PID 0002 as Status LED. Its activation service descriptor at 0x1177A selects CTF 717/718, request offset 0x118E8, length 4, with its LED parameter at bit 24. The distinct deactivation descriptor at 0x11CDC selects CTF 745/746, request offset 0x11E22, **length 3**. The zero in the following byte is not part of that request. Xentry deactivation and DRB's four-byte Off are distinct; do not add the Xentry service to a DRB trace.

The [2003 DaimlerChrysler service archive](https://diysprinter.co.uk/reference/2003SprinterManuals.zip), body manual 20604-va-body_sgmldiag.pdf, PDF p. 18 identifies the alarm status indicator in the towing/intrusion on/off switch. PDF pp. 277–278 identify the switch indicator output from the SSM. Together with the matching CBF PID this locates the physical LED for a matching fitted SSM, not a dash-cluster or master-lock lamp. A direct observation on the particular van remains separate.

[CBF service layout reference](https://github.com/jglim/CaesarSuite/blob/master/Caesar/Caesar/DiagService.cs).

## HVAC #4–6: checked the standalone definition, not just combined test instructions

Original HZRKL service at 0xB5F4 links basic bit-coded actuator help (CTF 210–211). Pump, valve and fan are input labels CTF 207–209 without individual linked help or ignition/engine/temperature/pressure criteria. Separate release at 0xB53E does not add criteria. The three associated readout descriptions are unset.

- Pump reports an active/inactive bit, not actual coolant flow.
- Valve reports a 16-bit percentage. Its presentation maps 0–1023 to approximately 0–100%; it does not identify the value as measured valve position. The 2003 body manual describes normal duty/flow behavior, not a useful dwell time for the standalone command.
- Fan also reports an active/inactive bit, not RPM. Both the original definition's input title and readout title qualify the output as VR6. This is not proof of the stand-alone path's applicability to the 2003 OM612, nor proof that the 2003 diesel lacks the factory condenser fan documented separately in the 2003 body manual.
