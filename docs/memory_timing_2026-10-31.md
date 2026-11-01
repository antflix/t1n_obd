# 1.10.33 memory and timing repair

Based on 67ce642, the latest shared SD-history / automatic CR2 branch.
The experimental .31/.32 task/queue architecture is not included.

- Sensors stream through the standard WebServer API in fixed 2,048-byte
  chunks, without allocating the whole JSON response. History keeps its
  existing 256-byte encoder buffer to avoid increasing nested stack use.
- RAM raw logs are capped at 8,192 bytes and activity at 4,096 bytes.
  Both reserve their capacity at boot and trim before appending.
- The existing removal of HTTP handling from K-line receive/timing waits
  is retained. Only the main loop calls web.handleClient().
- Existing heap/stack/reset diagnostics remain. /api/status adds last/max
  HTTP service and sensor response duration, slow service call count,
  sensor response count and byte count. These are observations, not deadlines.
- /api/wifi adds disconnect count and retains the last disconnect reason and
  uptime across reconnection. The Wi-Fi callback only writes scalar fields.

The existing fixture suite passes, including exact JSON equivalence between
256-byte and 2-KiB encoder chunks for a response over 8 KiB, and the production
UART regression where nested HTTP makes the previous receive loop miss a reply.
Firmware size and installation verification are recorded after the build.
No claim of long-run hardware stability is implied by these checks.
