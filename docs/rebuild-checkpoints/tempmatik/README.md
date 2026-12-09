# Restore the guided HVAC function test

Scoped source delta against the isolated reconstruction after the native dropdown checkpoint. The shared catalog enables #8 for Web and native. Its operator setup was cross-checked against the [2003 factory body diagnostic manual, page 14](https://www.manualslib.com/manual/1776292/Mercedes-Benz-Sprinter-2003.html?page=14). No automatic fault-code clearing is added.

Only the existing HVAC route is used. The fixed routine starts once, monitors communication in a bounded 90-second window, then attempts the factory cancel and closes the session. No inferred phase order, pass/fail result, or measured ECU timing. Lost replies do not retry Start. Failed cancellation retains the existing recovery lock.

Offline runner, actual transport adapter, production HTTP route and native framebuffer fixtures passed. Native fixture verifies full setup fits without scrolling. No scanner contact or install.
