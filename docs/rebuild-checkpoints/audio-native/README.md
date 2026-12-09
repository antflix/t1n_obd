# Native sound controls recovery
Reference checkpoint atop the rewired audio backend, not a complete scanner release.
The sound controls open under Critical Alerts in a full-screen modal shield. They
retain the critical visual UI, use the same settings boundary, and show 0–100
volume and the independent 15-second preview. The production LVGL framebuffer
test renders the modal, exercises Save and Preview messages, checks failure
recovery and existing critical visuals, and reopens repeatedly without exhausting
the memory pool. No physical device contact. Web assets remain a separate unit.
