# ESP32-P4 LVGL health dashboard

The P4-only initial dashboard uses LVGL 8.3.11 (upstream commit
`74d0a816a440eea53e030c4f1af842a94f7ce3d3`, MIT licensed). Install that
version with `arduino-cli lib install lvgl@8.3.11`. The project supplies
`firmware/t1n_obd/lv_conf.h`; compile with `build.extra_flags` set to
`-DLV_CONF_INCLUDE_SIMPLE`. The board settings are ESP32P4, 32 MB flash,
PSRAM enabled, post-v3 chip, and app5M_fat24M_32MB partition scheme.

The existing LT7381 and GSL1680 wiring remains unchanged. A low-priority
display task owns LVGL and the screen; the diagnostic loop publishes only a
small, numeric snapshot. Display updates do not request ECU sessions or use
browser-collected measurements. Invalid or 24-second-old values show `--`.
The health page has coolant and oil gauges with pressure and voltage tiles; the sensors button switches to a six-tile view. A touch on a card shows the reading age. Boost is absolute MAP, not gauge boost. Gauge ranges are display scales, not alarm limits.

This first screen is a test build, not a complete dashboard. History charts,
fault details, persistent alert acknowledgment, and the full-screen critical
alert require subsequent work and hardware verification. Do not treat the
color-coded coolant reading as a replacement for the existing warning system.
