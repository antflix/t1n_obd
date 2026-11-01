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

## Build and installed checks

Code commit: 24be7b8147db42b7d666af60a537284cf398ba49.
Built with Arduino ESP32 3.3.12, ESP32 Dev Module / min_spiffs.
Image: 1,358,032 bytes, below the 1,966,080-byte OTA limit.
SHA-256: 61624448fc2e1adfee513300f750cfb5f711f11b6e3b2f692d5daeee33e418d3.

Installed through the existing CP2102 USB connection on the development host;
esptool verified the flash hashes. Only app0 and the OTA selector were written.
Matching mobile, advanced and Pi pages were installed and readback-verified on
SD. NVS, Wi-Fi settings, partition table, bootloader and history were preserved.
The working .17 source and binary remain in t1n-bounded-http-20261031.

At uptime 37 seconds, the installed .33 reported CR2 connected and polling,
49 valid measurements in a correctly parsed 10,279-byte sensor response,
68,720 bytes free heap and 4,496 bytes minimum loop stack. The previous sensor
response took 88 ms; there were no sensor failures or slow-response counts.
The SD history API reported UTC valid, 97 successful writes and zero write
errors. This is an initial installation check, not a sustained vehicle trial.
Private deployment artifacts and detailed installed API evidence are in the
ignored dist directory; they are not committed or published.
