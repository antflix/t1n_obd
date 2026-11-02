# Smaller RAM debug logs and bounded text responses

Prepared firmware: `1.10.37-log-memory-test`.

After the reported .36 outage, status samples showed roughly 68 KB free heap,
minimum 39–43 KB, and a largest allocation of 38,900 bytes. A continuous
observation exceeded 11 minutes without another restart or Wi-Fi disconnect.
Sensor JSON (9,668 bytes), the saved-fault API and the 30,351-byte engine catalog
all returned successfully. This does not reproduce the connected-ECU case:
the current boot received only K-line echo, with no ECU reply. Seven engine
sub-fault values had been saved before this boot. No memory fault is established
by these measurements, and this cleanup is not proof of an outage root cause.

The source still reserved 16 KB of raw debug text and 8 KB of activity text,
predating .36. This change removes 20 KB of that reservation: both recent RAM
logs are now bounded at 2 KB. Appends avoid constructing another newline copy,
and an oversized individual line cannot bypass the bound. Full serial output
and SD measurement/event journals are unchanged. The tradeoff is a shorter RAM
debug-log tail.

Legacy log and DTC-text responses now use the existing WebServer API with an
explicit content length and writes of at most 2 KB. They do not copy the whole
text into a second response String. Sensor JSON streaming, fault JSON streaming,
UART receive isolation, connection initialization, polling and SD catalogs are
unchanged. There is no replacement HTTP transport or new scheduling limit.

`tests/ram_logs.py` compiles the production log appender and text sender. It
checks 10,000 appends, rollover, a 20 KB incoming line, and exact outgoing bodies
through 17 KB with the 2 KB write bound. Sensor streaming, UART isolation and
the production DTC queue/persistence tests also passed. Arduino compilation
passed against the existing OTA partition. Installation and live heap results
must be recorded separately; these are prepared source changes only.

Installed over the existing USB connection on 2026-11-02 under the parked
installation approval. Esptool verified the application hash. The running
API reports .37: free heap was 89,700 bytes after asset checks, versus about
68,000 before, with minimum 68,368 and largest free block 47,092. All four
unchanged SD page assets passed readback hashes; only the matching version
manifest was replaced. Saved codes/sub-faults remain readable and SD reports
no error. The full offline regression suite passed. ECU attempts still have
no reply in this physical configuration; connected-vehicle stability and the
original outage root cause remain unverified.
