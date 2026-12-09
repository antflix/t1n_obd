# Display timing integration

Restored counters in the actual LVGL task: refresh size, flush window setup and transfer wait, touch polling, periodic UI update, and timer-handler time outside the blocking flush. Counters are display-task-owned. The existing clock, transfer size, one DMA buffer, LVGL refresh/input intervals and display task cadence are unchanged. No performance gains measured or claimed. No scanner/device contact.

The mock runs production flush and input code, exercises each register/enqueue failure, and checks that only the display task returns the buffer to LVGL after completion. The framebuffer harness separately verifies the current UI.

References: [LVGL 8.3 display interface](https://lvgl.io/docs/open/8.3/porting/display) and [ESP32-P4 esp_lcd API](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32p4/api-reference/peripherals/lcd/index.html).
