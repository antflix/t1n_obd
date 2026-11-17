# Engine clear-button availability

The user confirmed parked, engine stopped, and requested removal of the
RPM/speed lockout. Removed the two live-measurement gates from
`faultClearBlocked()`: fresh RPM/speed and exact zero RPM/speed.

The existing explicit operator confirmation remains. A connected engine session
and no busy transaction/pending fault scan are still required. Both interfaces
consume the same API availability result, so no UI asset replacement is needed.
The fixed clear request, ECU acknowledgment, and actual fault readback remain
unchanged. No clear command is sent as part of installation verification.

Profile: `1.10.47-abs-manual-start-stop-r2`; ABS Start/Stop behavior unchanged.
Focused checks: `python3 tests/fault_actions.py` and
`node tests/clear_feedback.cjs` passed.
