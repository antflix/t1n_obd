# Restore KM20 ABS warning lamp and return pump

Scoped reconstruction after the auxiliary heater fan. Restores the two originally offered fixed KM20 tests to the shared catalog, not the experimental qualification endpoint or any new raw API. Original factory recipes and qualification transport are reused. Start requires a matching connected KM20 controller, operator setup, and fresh stopped pump, stationary wheels and zero engine-speed replies. A pending marker is saved before the program transfer. No automatic retransmission or recovery Start. Each test attempts its own Off; the pump requires a stopped-status response to clear the pending state. A timeout or lost response never qualifies as a successful mechanical outcome. Engine and other controllers do not receive these output requests.

Checked using offline unit, real runner HTTP/DOM and native emulator, and fake serial transport for framing and pending/negative replies. No vehicle or physical braking outcome was tested.
