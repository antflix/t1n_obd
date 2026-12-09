# Installed test inventory reconstruction, first group
This scoped delta restores source-backed procedures 2, 4, 5, 6 and 9: A/C clutch
click, coolant circulation pump, coolant valve, front A/C fan and cluster buzzer.
It recovers them from the existing reviewed repo patches, not from new vehicle
activity. The six ATC outputs share their existing bounded cleanup path. The fan
has five actual seconds after its reply. The buzzer uses the pinned cold-entry
packet and cluster cleanup. A reply never substitutes for an observed outcome.

With shared generated assets, this brings the isolated tree to 11 physical tests
plus one previously enabled read-only entry. Seven of the 18 previously installed
physical tests are still not restored: 8 and 52–57. This is not a firmware release.
