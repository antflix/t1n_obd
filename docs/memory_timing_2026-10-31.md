# 1.10.33 memory and timing repair

Port the bounded memory fixes from the working 1.10.17-bounded-http-test
source into 67ce642, the latest shared SD-history / automatic CR2 branch.
The experimental .31/.32 task/queue architecture is not included.

- Reuse the fixed global 2,048-byte sensor packet and four-measurement batches.
  The full response is never allocated. Preserve the latest moduleId, uptimeMs
  and one shared freshness snapshot, required by both dashboards.
- Reuse the working RAM log limits: 16 KiB raw, 8 KiB activity, trimming before
  growth and reserving buffers at boot.
- Retain the latest receive/timing isolation: HTTP is only serviced in loop(),
  never in a K-line receive or handshake timing wait.
- Reuse sensor request count, maximum duration, slow/failed counts and main-loop
  heartbeat diagnostics. Existing heap/stack/reset fields remain available.
- Reuse the working station association/IP/disconnect and AP client counters.
- Standard WebServer chunked sending remains unchanged; no socket replacement,
  deadlines, worker tasks or compatibility history fallback is added.

Checks exercise the actual sender with 500 escaped records, the 2-KiB bound,
valid JSON on packet overflow, shared API metadata and source timestamps.
The UART regression and shared SD-history/client checks also pass.
Build/installation evidence is appended after deployment. These checks do not
establish long-run hardware stability.
