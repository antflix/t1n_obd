# T1N Sprinter DRB operator guide

20 short procedures. The index accounts for all 51 audited paths: 20 operator cards, 23 workshop procedures and 8 specific setup, fitment or result questions. Match the fitted equipment first. Only Blower Stage 1 is confirmed on this van; the other cards use factory or decoded evidence. On the original DRB, selecting an actuator can start it immediately. Finish setup before selecting it. [DRB III Technician Guide](https://diysprinter.co.uk/reference/Sprinter_DRB_III_Tech_Guide.pdf#page=17)

## Operator procedures

### BLOWER STAGE 1 · ATC

- **Setup** Park and set the parking brake. Key RUN, engine off. Vents open, blower and A/C off.
- **Run Test** Click **Run Test** after checking baseline airflow.
- **Watch or listen for** Low-speed fan sound and air at a dash vent.
- **Stop Test** Click **Stop Test** after checking airflow, or immediately for grinding or a burning smell. Check speed 1 on the normal knob, then turn it off.
- **If not** If HIGH works but 1 does not, check the low-speed resistor and connector. If both fail, check blower power, ground and motor.

### RECIRCULATED AIR · ATC

- **Setup** Park outside, set the brake, and leave the engine idling for vacuum. A/C off, blower medium, dash vents open, fresh air selected.
- **Run Test** Click **Run Test**.
- **Watch for** You may hear the flap move or the blower pitch change. The button light alone does not show movement.
- **Stop Test** Click **Stop Test**. Use the dash button to confirm fresh air and recirc both work.
- **If not** If the request changes but the flap does not, check the vacuum supply, actuator hose and flap.

### INSTRUMENT POINTER · Cluster

- **Setup** Park and set the parking brake. Key RUN, engine off. Note where the needles sit.
- **Run Test** Click **Run Test**.
- **Watch for** Needles go to zero, then sweep to full scale in about six seconds.
- **Stop Test** Click **Stop Test** after the sweep. Confirm the needles return to normal.
- **If not** Note which needle sticks. If none move, check that the cluster replied.

### INDICATOR LAMPS · Cluster

- **Setup** Park, key RUN, engine off. Let the normal bulb check finish.
- **Run Test** Click **Run Test**.
- **Watch for** Dash warning lamps change. SRS is not included.
- **Stop Test** Click **Stop Test**. Confirm the lamps return to their starting state.
- **If not** Note which lamp didn’t change. A lit lamp does not test the system behind it.

### INSTRUMENT LCD · Cluster

- **Setup** Park, key RUN, engine off. Note the normal odometer or trip display.
- **Run Test** Click **Run Test**.
- **Watch for** Two display patterns. The second pattern isn’t Stop.
- **Stop Test** Click **Stop Test** after both patterns. Confirm the odometer or trip display returns.
- **If not** Note any missing or stuck segments.

### ACTUAL VALUES · Shift Lever Assembly

- **Setup** Park, leave the selector in Park and switch ignition to RUN with the engine off. Open **Actual Values**.
- **Run Test** Click **Run Test** to start the readout.
- **Watch or listen for** Park position, supply voltage and input/output readings. Leave the selector in Park.
- **Back** Click **Back** after recording the values.
- **If not** Check for a fresh reply. Record any mismatch between the displayed position and the lever.

### READ FAULTS · Shift Lever Assembly

- **Setup** Keep the van stationary, ignition RUN and engine off. Choose a shifter fault-read screen.
- **Run Test** Click **Run Test** to retrieve faults.
- **Watch or listen for** Codes and descriptions, or a no-fault result after a successful read. Record the screen name too.
- **Back** Click **Back** after recording the result. Leave the fault memory intact.
- **If not** Record a failed read as a communication failure.

### READ CODING · Transmission Control Module

- **Setup** Park with ignition RUN and engine off. Select **Read Coding** on the responding TCM.
- **Run Test** Click **Run Test** to read the record.
- **Watch or listen for** Coding data or **Not Coded**.
- **Back** Click **Back** after recording the result.
- **If not** Check module identity and communication if the read fails.

### READ DATA SET · Transmission Control Module

- **Setup** Park with ignition RUN and engine off. Select **Read Data Set** on the responding TCM.
- **Run Test** Click **Run Test** and let the reads finish.
- **Watch or listen for** Manufacturer data, program set, data set and CVN.
- **Back** On the final prompt, click **Back** after recording the results.
- **If not** Save partial results and note which field failed. Check module identity and communication.

### FUEL RAIL PRESSURE SENSOR · Guided read

- **Setup** Select the matching guided sensor check. Turn the key ON and leave the engine OFF.
- **Run Test** Click **Run Test**, then accept the second prompt for the sensor reading.
- **Watch or listen for** The reported sensor voltage. Expected: 0.46–0.54 V, key on and engine off.
- **Back** Click **Back** to leave or cancel before continuing at either prompt.
- **If not** Record the out-of-range value or failed read. Consult the matched sensor diagnostic procedure.

### WARNING BUZZER · Cluster

- **Setup** Park, key RUN, engine off. Confirm the cluster buzzer is quiet.
- **Run Test** Select **Warning Buzzer** and click **Run Test**.
- **Watch** Listen for a tone from the cluster.
- **Stop Test** Click **Stop Test** once you can tell whether it sounded. Confirm it goes quiet.
- **If not** Confirm the cluster replied. Compare with the normal headlight reminder.

### DRIVER DOOR · CTM

- **Setup** Park, key RUN, engine off. Confirm the original CTM and driver lock. Keep the key with you and a window open.
- **Run Test** Select **Driver Door** and click **Run Test**.
- **Watch** Look for the driver’s lock to move.
- **Stop Test** Click **Stop Test**. Check the driver’s lock with the normal control.
- **If not** If the other locks work, check this door’s linkage and actuator.

### PASSENGER/OTHER DOORS · CTM

- **Setup** Park, key RUN, engine off. Identify the passenger, sliding and rear locks fitted. Keep the key with you and a window open.
- **Run Test** Select **Passenger/Other Doors** and click **Run Test**.
- **Watch** Check each fitted lock for movement.
- **Stop Test** Click **Stop Test**. Check each affected lock with the normal control.
- **If not** Note which lock failed to move. Check the local actuator or door contacts if the others move.

### MASTER LOCK DRV LED · CTM

- **Setup** Park, key RUN, engine off. Identify the driver-side LED on the original master-lock switch and note its state.
- **Run Test** Select **Master Lock DRV LED** and click **Run Test**.
- **Watch** Look for that LED to change.
- **Stop Test** Click **Stop Test**. Check that the LED returns to its normal indication.
- **If not** Compare with the LED during normal locking and check the switch circuit.

### MASTER LOCK PASS LED · CTM

- **Setup** Park, key RUN, engine off. Identify the fitted passenger-side LED on the original master-lock switch and note its state.
- **Run Test** Select **Master Lock Pass LED** and click **Run Test**.
- **Watch** Look for that LED to change.
- **Stop Test** Click **Stop Test**. Check that the LED returns to its normal indication.
- **If not** Check the passenger indicator and its circuit if the driver-side LED works.

### TURN SIGNAL LAMPS · SSM

- **Setup** Park, key RUN, engine off. Confirm the original optional SSM and switch hazards and indicators off.
- **Run Test** Select **Turn Signal Lamps** and click **Run Test**.
- **Watch** Check the exterior turn lamps for a change.
- **Stop Test** Click **Stop Test**. Check that ordinary signals and hazards work again.
- **If not** Record which lamps responded. If the test timed out, verify ordinary signal operation before driving.

### INDICATOR DISPLAY · SSM

- **Setup** Park with the factory alarm disarmed. Key RUN, engine off. Find the LED on the towing/intrusion switch.
- **Run Test** Click **Run Test**.
- **Watch** Look for the switch LED to turn on and off, not a dash-cluster lamp.
- **Stop Test** Click **Stop Test** and check that the switch LED returns to its starting state.
- **If not** Confirm the optional SSM replied. Check the switch LED circuit if it did.

### DISPLAY LIGHT · Original radio

- **Setup** Park, key RUN, engine off. Confirm an original diagnostic radio and leave the dimmer steady.
- **Run Test** Select **Display Light** and click **Run Test**.
- **Watch** Look for a change in actual display brightness.
- **Stop Test** Click **Stop Test**. Check that normal dimming responds afterward.
- **If not** Compare normal dimmer response and verify the radio identity.

### DISTANCE DISPLAY ACTUATION · Rear parking assist

- **Setup** Park, key RUN, engine off. Confirm the original optional RFH module and its distance display.
- **Run Test** Click **Run Test**, or press Enter at the original prompt.
- **Watch** Use the arrows to change the simulated distance. Check that the display follows.
- **Back** Press **Back** to end the simulation. Check that the display returns to normal.
- **If not** Record the set value and the displayed value. Check RFH and display faults.

### REVERSING LAMP · Guided Shift Lever Assembly test

- **Setup** Secure the parked van. Key RUN, engine off, selector in Park. Arrange a rear view or reflection.
- **Run Test** Open the guided **Reversing Lamp** screen and choose **On** (**Yes** on the DRB).
- **Watch** Look at both white reversing lamps. Compare actual light with the displayed state.
- **Stop Test / Back** Choose **Off** (**No** on the DRB) and confirm the lamps go out, then press **Back**. Back sends no Off command.
- **If not** Record the mismatch. If only one lamp responds, check that bulb or socket first.

### Sequence and evidence

| Check | Sequence and status |
|---|---|
| Recirculated Air | Start `30 10 07 FF 08`; DRB Off `30 10 07 FF 00`. Separate Xentry release `30 10 00`. `21 64` flags bit 4 reports the request, not flap movement. [2003 recirc diagnostic chart](https://www.manualslib.com/manual/1776292/Mercedes-Benz-Sprinter-2003.html?page=173). |
| IC buzzer, #9 | First direct entry `31 23 01 00 00 00 00 00`; after earlier writes the tail depends on history. Stop `32 23 01`. |
| CTM driver / other locks, #13–14 | Driver `31 11` / `31 10`; other doors `31 21` / `31 20`. The second command also runs on normal Stop. `21 40` reads door status. |
| CTM master LEDs, #15–16 | `31 12 → 32 12` / `31 22 → 32 22`. No linked LED readback. |
| Radio, #17 | `31 02 01 ↔ 31 02 02`; separate exit `31 02 00`. |
| RFH distance, #18 | Enter starts the simulated value, initially twice at `n=0x15`. Arrows adjust `30 11 07 n`; Back releases with `30 11 00`. |
| SSM signals, #20 | On `2F 00 01 01`; Off `2F 00 01 00`. Normal Stop sends Off. Timeout followed by declining restart bypasses that send. |
| SSM status LED, #21 | On `2F 00 02 01`; DRB Off `2F 00 02 00`. Normal Stop sends Off; timeout/No skips it. Xentry separately defines release `2F 00 02`. [2003 Body manual](https://diysprinter.co.uk/reference/2003SprinterManuals.zip), PDF pp. 18, 277–278. |
| SLA guided reverse lamp, #28 | Explicit On `2F 00 04 01` and Off `2F 00 04 00`. Poll `2A 01 01`; Back exits the read loop. |
| Blower Stage 1 | Start `30 10 07 FF 02`; DRB Off `30 10 07 FF 00`. Separate Xentry release `30 10 00`. Airflow confirmed on this van. |
| Instrument Pointer | Start `31 23 02`; Stop `32 23 01`. Sweep documented for matching Xentry routine; not observed on this van. |
| Indicator Lamps | Start `31 23 06`; Stop `32 23 01`. Factory excludes SRS; not observed on this van. |
| Instrument LCD | Start `31 23 03 00`; second pattern `31 23 03 01`; Stop `32 23 01`. Exact segment patterns not verified. |
| Shift Lever Actual Values | Poll `2A 01 01` → Back, no extra command. A failed poll can leave an older reading on screen. |
| Shift Lever Read Faults | Read `A1` → selected screen filter → Back. The two views can show different lists from the same reply. |
| TCM Read Coding | `1A 86` → `1A 90` → `21 B1` for selector ≥ `0x51`, otherwise `30 01 01` → `1A 96`. This legacy branch reads coding; it does not write coding. |
| TCM Read Data Set | Selector ≥ `0x51`: `21 D1` → `1A 8A` → `1A 8B`; lower: `21 50` → `1A 94` → `1A 95`. Skip the data-set read if the program-set read fails. Both branches finish with CVN `1A 97`. |
| Rail Pressure Sensor | First prompt: `21 12`. Second prompt: `21 20`. Back cancels before the next read. No output command. |

[Existing Step-by-Step Guide][original] · [Verified Ordinary Host Audit][audit] · [Factory transmission diagnostics](https://diysprinter.co.uk/reference/2006-VA-Transmission.pdf#page=2).

## Reference only

The index separates workshop procedures from ones that need a specific fact before operator steps can be written. The [Branch Kit][audit] holds the mapped command paths for both.

## Consolidated index · 51 audited paths

Row numbers distinguish duplicate factory labels. “Reference” is not an instruction to run the test. “Workshop” names a procedure that needs factory service conditions.

| # | Factory path | Type | Fitment and disposition |
|---:|---|---|---|
| 1 | ATC BLOWER STAGE 1 | Active | Matching HZRKL, row 39. Operator block. |
| 2 | ATC COMPRESSOR CLUTCH | Active | Workshop reference. Standalone enable conditions and reliable refrigerant pressure and temperature cutouts are not verified. |
| 3 | ATC RECIRCULATED AIR | Active | Matching vacuum-operated flap, row 43. Operator block. Vacuum-operated flap; commanded state does not prove movement. |
| 4 | ATC CIRCULATION PUMP | Active | Reference. The pump may hum when driven; sound does not prove coolant flow. Standalone enable conditions are unverified. |
| 5 | ATC WATER CYCLE VALVE | Active | Reference. 0% requests open and 100% requests closed. The display does not measure valve position; no verified observation time. |
| 6 | ATC A/C AUXILIARY FAN | Active | Reference. Watch for the front condenser fan, not cabin airflow. Standalone ignition and engine conditions are unverified; the matching Xentry fan label specifies VR6. |
| 7 | ATC HEATER BOOSTER | Active | Matching original booster, row 56. Workshop reference. Confirm start gates, shutdown and cooldown. |
| 8 | Guided ATC Function Test (Tempmatik) | Active | Matching factory ATC/A/C. Workshop reference. The [2003 Body manual](https://diysprinter.co.uk/reference/2003SprinterManuals.zip), PDF p. 14, gives entry conditions. Confirm fitted behavior on completion and Back, which are distinct from explicit Stop. |
| 9 | IC WARNING BUZZER | Active | Operator block. Direct-entry Start is known; later entries use the documented buffer history. |
| 10 | IC INSTRUMENT POINTER | Active | Matching cluster, row 69. Operator block. Fitted sweep not observed. |
| 11 | IC INDICATOR LAMPS | Active | Matching cluster, row 71. Operator block. SRS excluded; exact icon list unverified. |
| 12 | IC INSTRUMENT LCD | Active | Original cluster display, row 73. Operator block. Exact patterns unverified. |
| 13 | CTM DRIVER DOOR | Active | Operator block. Original driver lock and CTM; row 16. |
| 14 | CTM PASSENGER/OTHER DOORS | Active | Operator block. Original passenger, sliding and rear locks as fitted; row 18. |
| 15 | CTM MASTER LOCK DRV LED | Active | Operator block. Original master-lock driver indicator; row 20. |
| 16 | CTM MASTER LOCK PASS LED | Active | Operator block. Original master-lock passenger indicator; row 22. |
| 17 | RADIO DISPLAY LIGHT | Active | Operator block for supported original radios, generally 2004-on. Does not apply to aftermarket radios. |
| 18 | RFH Distance Display Actuation | Active, simulated display | Operator block. Only for fitted RFH with its original distance display. |
| 19 | RFH Sensor Wiring Test | Active, circuit routine | Reference. Start, Stop and the factory verdict rule are mapped. A real RFH reply is needed to confirm which data reaches that verdict on the fitted module. |
| 20 | SSM TURN SIGNAL LAMPS | Active | Operator block. Original optional SSM. A timeout followed by No skips the normal Off command. |
| 21 | SSM INDICATOR DISPLAY | Active | Operator block. Original SSM towing/intrusion switch LED; row 16. |
| 22 | HBM Dosing Pump Prime | Active | Matching fuel-fired HBM, workshop reference. Confirm prime prerequisites, actual delivery criteria and shutdown. |
| 23 | HBM Dosing Pump Output | Active | Matching fuel-fired HBM, workshop reference. Confirm fitted delivery measurement and shutdown criteria. |
| 24 | HBM Glow Pin | Active | Matching fuel-fired HBM, workshop reference. Confirm physical glow circuit response and abnormal shutdown. |
| 25 | HBM Combustion Fan | Active | Matching fuel-fired HBM, workshop reference. Confirm response at requested settings, physical stop and cooldown. |
| 26 | HBM Heater Field/Function Mode | Active | Matching fuel-fired HBM, workshop reference. Factory host has no local Stop or cutoff on the accepted branch. Obtain the fitted heater's safe termination and cooldown procedure. |
| 27 | SLA BACKUP LAMP, generic | Active | Reference. Generic path differs from guided: normal Stop can send On before Off. Restore to ordinary control is not established. |
| 28 | SLA Reversing Lamp, guided | Active | Operator block. Guided: select Off before Back; Back sends no output command. |
| 29 | SLA Actual Values, guided | Read-only | Matching EWM shift-lever module. Operator block. |
| 30 | TCM Read Coding | Read-only | Supported original NAG1 TCM, selector-dependent read. Operator block. |
| 31 | TCM Read Data Set | Read-only | Supported original NAG1 TCM, selector-dependent read. Operator block. |
| 32 | SLA Read Faults / fault display | Read-only | Matching shift-lever module 2. Operator block. |
| 33 | J2190 FUEL QUANTITY | Active | J2190 engine-service row 46. Workshop reference. Confirm fitted engine support, prerequisites and release. |
| 34 | J2190 EGR SOLENOID | Active | J2190 row 49. Workshop reference. Confirm fitted solenoid response and release. |
| 35 | J2190 GLOW-PLUG RELAY | Active | J2190 row 52. Workshop reference. Confirm fitted relay circuit, operating conditions and release. |
| 36 | J2190 AC CONTROL RELAY | Active | J2190 row 57. Workshop reference. Confirm relay fitment, compressor protection and release. |
| 37 | J2190 GLOW-PLUG AUX. RLY | Active | J2190 row 60. Workshop reference. Identify the auxiliary relay and verify release. |
| 38 | J2190 GLOW-PLUG DISPLAY | Active | J2190 row 64. Reference. Confirm lamp fitment, actual indication and release. |
| 39 | J2190 FUEL SHUT-OFF SOL | Active | J2190 row 67. Workshop reference. Confirm fitted shut-off hardware, safe conditions and release. |
| 40 | J2190 DIAG/GLOW PLUG LAMP | Active | J2190 row 70. Reference. Identify the indicator and verify display restoration. |
| 41 | J2190 CRUISE CONTROL LAMP | Active | J2190 row 75. Reference. Confirm fitted indicator and release without engaging cruise. |
| 42 | J2190 LOW SPEED RAD FAN | Active | J2190 row 78. Workshop reference. The adjacent request commands high speed. Dedicated OFF and restoration need verification. |
| 43 | J2190 HIGH SPEED RAD FAN | Active | J2190 row 79. Workshop reference. The adjacent request commands low speed. Dedicated OFF and restoration need verification. |
| 44 | J2190 LOW/HIGH RAD FAN | Active | J2190 row 80. Workshop reference. The host uses both forced requests. Dedicated OFF and restoration need verification. |
| 45 | CR2 EGR POSITIONER, row 220 | Active | Selectors 2/3. Workshop reference. Confirm fitted response and restoration across both outcomes of the shared exit gate. |
| 46 | CR2 BOOST PRESSURE SOL, row 225 | Active | Selectors 2/3. Workshop reference. Confirm fitted prerequisites, boost-control response and release. |
| 47 | CR2 FUEL PUMP SOLENOID, row 231 | Active | Selectors 2/3. Workshop reference. Confirm physical fuel-control restoration across relevant exits. |
| 48 | CR2 EGR POSITIONER, row 235 | Active | Selector 4. Workshop reference. Verify fitted support and restoration after the category-11 action and conditional exit. |
| 49 | CR2 BOOST PRESSURE SOL, row 243 | Active | Selector 4. Workshop reference. Verify fitted control, readbacks and restoration. |
| 50 | CR2 FUEL PUMP RELAY, row 249 | Active | Selector 4. Workshop reference. Verify the fitted relay and physical restoration. |
| 51 | Guided FUEL RAIL PRESSURE SENSOR | Read-only | Matching CR2 guided key-on / engine-off branch. Operator block. |

The CR2 shared exit is conditional. On the J2190 fan paths, the adjacent request changes speed, not Off. A return to menu does not prove release. [Ordinary Host Audit][audit]

[original]: https://chatgpt.com/library?file_id=libfile_2009303213d88191baeddcc021d83c9c&account_id=personal
[audit]: https://chatgpt.com/library?file_id=libfile_54b393d95a488191929863eeac6e1210&account_id=personal

## Physical-validation checklist · not requested now

- Save module IDs, fitted options and the read-only fault baseline.
- Record the baseline, screen result, physical response and behavior after Stop.
- Confirm ordinary controls resume. Record any partial or unresolved result.
- Keep brake, running-engine, fuel and combustion-heater checks within the matched workshop procedure.
