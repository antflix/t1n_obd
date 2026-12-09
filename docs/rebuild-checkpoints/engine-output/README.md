# Restore the two OM612 engine output tests

Scoped reconstruction patch atop the guided HVAC output checkpoint. Restores EGR Positioner and Boost Pressure Solenoid to the shared guide catalog and existing CR2 runner. The [DRB III Sprinter technician guide](https://www.diysprinter.co.uk/reference/Sprinter_DRB_III_Tech_Guide.pdf#page=17) shows the corresponding factory menu; the pinned row and common release mapping in the reconstruction notes supplies the specific implementation.

The selector-3 recipes use separate fixed commands; no OM647 aliases, new handshake or access routine. Five seconds is the scanner observation window, not a measured ECU duration. An acknowledged position is not physical feedback. In a normal original session the second position precedes the common release attempt. Do not send a position during recovery after loss or reboot. Unconfirmed release retains the existing recovery lock.

The production HTTP handler, transport adapter, runner fixtures, and touchscreen framebuffer passed offline. No vehicle, scanner, or production firmware was contacted.
