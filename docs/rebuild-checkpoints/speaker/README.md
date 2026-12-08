Recovered audio source reference, not deployable firmware. The rewired profile
is from the earlier 1.10.51 build. It documents ABS TX on GPIO23 with polling
touch, and codec I2C1, I2S output, and amplifier pins. Do not use its release ID
or treat initial versions of the recovered files as the later 1.10.57 code.

ES8311 silicon driver is from the exact Waveshare example commit listed in
upstream-provenance.json (matching Git blob IDs); original code is Apache-2.0.
Local adjustments retain bounded initialization transactions and reject short reads.
The recovered application adapter and inert HAL fixtures still need integration
with the final audio policies, settings, routes, and shared GPIO declarations.
