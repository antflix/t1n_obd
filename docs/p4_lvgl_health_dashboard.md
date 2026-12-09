# ESP32-P4 LVGL health dashboard

The P4-only initial dashboard uses LVGL 8.3.11 (upstream commit
`74d0a816a440eea53e030c4f1af842a94f7ce3d3`, MIT licensed). Install that
version with `arduino-cli lib install lvgl@8.3.11`. The project supplies
`firmware/t1n_obd/lv_conf.h`; build with `python3 scripts/build_p4.py`.
The script sets the C and C++ compiler extra flags without replacing Arduino's
board flags. Replacing `build.extra_flags` discards `BOARD_HAS_PSRAM` even when
the menu says PSRAM is enabled. The board settings are ESP32P4, 32 MB flash,
PSRAM enabled, post-v3 chip, and app5M_fat24M_32MB partition scheme.

Before compiling P4 firmware, run `npm ci --prefix design/pi-health-preview`
and `node design/pi-health-preview/build-live.mjs` to generate the compressed
shared chart runtime in program flash. The P4 serves it with an ETag for browser
caching; sensor history continues to be stored on microSD.

The bounded 128 KiB LVGL arena prefers PSRAM and falls back to internal RAM.
It is reserved and checked before LVGL initialization. If neither allocation
succeeds, the display task exits while the logger and web UI remain available.
`/api/display/status` reports UI readiness and actual memory location.

The existing LT7381 and GSL1680 wiring remains unchanged. A low-priority
display task owns LVGL and the screen; the diagnostic loop publishes only a
small, numeric snapshot. Display updates do not request ECU sessions or use
browser-collected measurements. Invalid or 24-second-old values show `--`.
The health page has coolant and oil gauges with pressure and voltage tiles; the sensors button switches to a six-tile view. A touch on a card shows the reading age. Boost is absolute MAP, not gauge boost. Gauge ranges are display scales, not alarm limits.

This first screen is a test build, not a complete dashboard. History charts,
fault details, persistent alert acknowledgment, and the full-screen critical
alert require subsequent work and hardware verification. Do not treat the
color-coded coolant reading as a replacement for the existing warning system.

The health screen offers six configurable tiles and an optional chart mode.
Selections are stored in NVS. The display keeps a bounded, in-memory sample
cache for the current CR2 diagnostic connection; samples are spaced five
seconds apart initially and older points are decimated over longer sessions.
It is cleared on reconnect or scanner restart and is not recovered from SD.
The SD history logger is independent of this display cache.
