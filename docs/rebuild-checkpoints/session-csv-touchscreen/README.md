# SD-free session CSV touchscreen flow

Health → Charts → Export CSV → select a metric → Create code. On the local Wi-Fi, open the address displayed on the scanner and enter the temporary code. Exports only the selected retained readings in display units, shows active-alert status, and never reads SD or opens a vehicle diagnostic session. Missing readings are blank and elapsed timestamps survive thinning. No code is generated until the button is pressed. A replaced/expired code or new vehicle session cannot access the old snapshot.

Native LVGL framebuffer and actual HTTP route code over host-only sockets passed separately against the same mailbox/serializer. The attached capture uses a dummy address and token. Not physically verified or installed.
