# Rewired audio backend checkpoint
These source files and the scoped patch capture the backend integration in the isolated reconstruction tree. Not a complete scanner release. The patch uses the preceding reconstruction state, not GitHub main, as its old side. The vendor ES8311 files and attribution match the earlier speaker checkpoint.

The hardware-independent worker test (run with the reconstruction evidence tree layout) executes the edited firmware task and vendor codec C with mocked GPIO, I2C and I2S. It verifies a silent startup, a queued 15-second preview and release, and compile-time rejection of the GPIO7 conflict. Native and web controls must still be connected. Do not flash this checkpoint.
