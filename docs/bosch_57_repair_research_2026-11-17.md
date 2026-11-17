# Sprinter Bosch 5.7 repair research

Read-only web research; no firmware changes, ECU sessions or actuator commands.

## Updated measurement context

The user confirms the pump was disconnected. The meter was connected between
the module's own positive and ground contacts, not chassis ground. That input
voltage stayed steady while the motor-output contacts energized only briefly.
The motor had previously run much more strongly on direct power.

This excludes the disconnected motor drawing excess current during this
particular light-load test. It does not prove full motor-current capacity,
verify every separate supply, establish a normal load for the controller, or
prove the internal power device failed. No reliable Sprinter-specific source
was found establishing that a ~0.1-second output is normal with a test light.

## Primary sources and established failure/repair paths

* [ECU Testing: Sprinter Bosch 5.7](https://www.ecutesting.com/common-faults/mercedes/sprinter-abs-pump/):
  identifies frequent Sprinter C1401 return-pump faults, describes loaded bench
  testing/rebuilding and retention of the original coding. Its service listing
  does not identify the failed transistor in this user's module.
* [ACTRONICS: Bosch ABS 5.7](https://www.actronics.co.uk/news/bosch-abs-5-7):
  reports Sprinter fluid-ingress problems near the washer-filler location and
  defective internal bond connections. Its process uses ultrasonic rebonding,
  protective gel, a sealed cover and functional bench testing. These are
  documented family-level mechanisms, not a diagnosis from the user's photo.
* [2003 factory chassis diagnostics](https://www.mercedes.gen.in/Downloads/Sprinter%202003%20Svs%20Manual/18865-va-chassis_sgmldiag.pdf):
  PUMP MOTOR, printed pp. 37–39, checks connector condition, the fused
  optional-equipment-relay output feed, both fused B+ feeds and ground circuits.
  Its feed/ground checks use a 12-V test light. It monitors pump-voltage and
  relay/slowdown behavior; it does not supply a component-level hybrid schematic.
* [Firsthand T1N motor-brush repair](https://www.sprinter-forum.de/files_ext/anleitungen/Reparatur_ABS_Pumpe.pdf):
  records a C1401 repair on a different T1N unit, A0004465189, by addressing
  motor brushes. Useful for motor-related faults; not proof that this user's
  module electronics or brushes are defective.
* [RH Electronics: Sprinter Bosch 5.7](https://rhelectronics.de/en/repair/unit/car/abs-esp-control-unit-a/type-a24-2):
  requests the complete controller/hydraulic assembly for functional testing.
  [ACTRONICS' product page](https://www.actronics.co.uk/abs-ecu/bosch-5-7)
  likewise requests the entire unit. Check acceptance of an already opened
  module before selecting a service; no provider was contacted.

## Practical troubleshooting sequence

1. With power disconnected, inspect the connector, accessible motor-contact
   interfaces and high-current interconnect path under magnification. Do not
   scrape gel, tug/prod the fine bond wires or blanket-reflow the hybrid board.
   The existing photo does not establish a particular broken wire or burned die.
2. Verify all factory-specified feeds and ground paths with a suitable load.
   For the actuation result itself, use the actual motor and normal assembly
   connections where possible; an isolated test light is not a motor-equivalent
   load. Do not bridge a powered module output to an external battery feed.
3. Capture supply voltage and voltage across the motor pair during a separately
   authorized brief command; a scope/current measurement is more informative
   than visual brightness or a slow meter for a short event. This research does
   not authorize another command while the module is exposed.
4. If external supplies/grounds are sound, distinguish loss of internal power-
   switch control from failure of the output path while drive remains asserted.
   The first points to command/protection/control behavior; the second points
   to the device/interconnect path. Exact internal probe points and device
   identity must be established first. They have not been established here.

Repair follows the demonstrated defect: connector/contact repair, professional
rebonding, replacement of an identified failed power-stage component, motor
repair if independently proven, or replacement when damage is not repairable.
Any electronics repair requires functional/load testing and proper protection
and resealing afterward. There is no verified universal part number or solder-
jumper repair to prescribe for the pictured hybrid.

## Sources deliberately not generalized

The public BMW Bosch 5.7 DSC teardown referenced by
[rusefi/BrakeModule](https://github.com/rusefi/BrakeModule) discusses a separate
pre-charge pump and reproduces a handwritten MOSFET diagram from a forum post.
It is not a verified Sprinter return-pump pinout or component map. The original
forum article could not be retrieved in full. Bosch 9.0 failure documents are
also a different generation and were not used to infer this unit's parts.

Open-load shutdown, a missing enable condition and the exact sustained-output
semantics of the copied factory request remain hypotheses. The actual manual
profile sends no timed OFF after acknowledged ON; that alone does not validate
the ECU's output duration. Do not label the brief output a confirmed internal
hardware failure without the additional measurements.
