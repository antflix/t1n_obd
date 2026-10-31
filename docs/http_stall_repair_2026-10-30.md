# HTTP stalled-reader repair — 2026-10-30

The user reported that opening rail history failed and the scanner stopped responding, requiring two manual reboots on `1.10.20-chart-ui-test`. Read-only inspection after the latest reboot found HTTP responding, uptime approximately 131 seconds, engine disconnected, autonomous monitoring disabled, and zero new history writes since boot. No reset-cause telemetry existed in that image; a spontaneous firmware reset has not been established.

## Reproduced failure

With diagnostics already disconnected, opened one `/api/sensors` TCP request with a 1,024-byte receive buffer and clamped receive window, deliberately leaving the response unread. A second `/api/status` request timed out after three seconds. Closing the stalled reader after four seconds restored HTTP in approximately 40 ms, with uptime continuing. This demonstrates HTTP-loop starvation without requiring a reboot or ECU fault.

Arduino ESP32 core 3.3.12 `NetworkClient::write()` uses up to ten one-second `select()` waits. Partial progress resets its retry counter. `WebServer::sendContent()` ignores short writes, and each 256-byte JSON chunk incurs multiple core writes. The sensor and completed-history responses therefore had no total write deadline. The former bounded JSON encoder bounded memory, not socket blocking time.

## Repair in 1.10.21-bounded-http-test

- One fixed-length HTTP response with raw `MSG_DONTWAIT` sends and a 250 ms absolute write budget, including all chunks. Partial writes retry within that same budget. Failure closes the socket and suppresses all remaining output. No response-sized heap buffer and no repeated chunk-header allocations.
- One serializer counts JSON bytes and emits them. Sensor timestamps and stale classification use a captured snapshot time, preserving identical output length across both passes.
- The same bounded adapter serves sensor/history JSON, read-only text/JSON responses, SD pages/downloads, and embedded HTML/JavaScript. Download disposition and compressed-asset encoding remain explicit. Firmware upload behavior and diagnostic transport are unchanged.
- `/api/status` now exposes uptime, reset reason, free/minimum/largest heap, HTTP timeout/failure counters, and measured maximum response duration. Duration includes socket cleanup; OS/SD operations are not claimed to have a hard 250 ms bound.
- One-hour history reads skip quarter-hour/daily journals; 24-hour reads skip daily. The existing range/tier semantics and retained records are unchanged.

Native regressions cover partial writes, permanently blocked peers, mid-body stalls, slow progress across chunks, disconnects, exact Content-Length including >8 KB JSON, empty bodies, clock rollover, content headers, and close duration. Production history queries run through the same JSON wrapper in native tests, including tier boundary cases. `scripts/check_http_responsiveness.py` repeats the GET-only stalled-reader experiment against installed firmware and checks health latency, uptime continuity, timeout counters, and sensor recovery.

Separate known risk: the existing logger can synchronously flush many sensors at quarter-hour/daily boundaries. That SD latency is not repaired or hidden by this networking change. Extended hardware reliability still requires measurement across such boundaries.

Installation evidence will be appended after the real stalled-reader and browser checks.
