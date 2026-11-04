# Saved module values — 2026-11-04

Development version: `1.10.44-saved-values-test`.

The WebUI previously retained only module snapshots received by that particular
browser. Opening a module before the browser caught its scheduled visit produced
empty cards even when that module had records on SD. That browser module cache
has been removed. The mobile interface now requests the selected module's last
saved measurements from the ESP32. The Pi loads saved engine/transmission values
between visits. Fresh live readings remain available independently of storage.

## Persistence and bounded resources

`GET /api/history/latest?module=N&offset=N` returns at most 32 saved measurements
per page, with module/sensor identity, UTC recording timestamp, units and source.
There is no new persistent history store. The last recent record for each key is
recovered during the existing checksum-validated journal recovery pass. It reuses
`HistorySensor.lastSaved` and `lastWrite`, adding fixed record ownership and unit
metadata. New entries enter the cache only after successful SD writes. Ring-slot
overwrite or partial writes invalidate entries whose backing record was lost.
The endpoint performs no full journal scan; an SD open/read probe and existing
storage errors prevent returning cache data as an invisible storage fallback.
Records no longer retained in the recent journal are not fabricated from daily
averages; aggregate history remains available through the history chart API.

Additional static RAM: 1,280 bytes across the existing 160-slot table. JSON is
streamed through the existing 256-byte writer, with 32 items per response and a
client limit of 160 records. Sensor streaming retains its existing 2 KB packet
limit. The cache contains compact values, not strings or prebuilt JSON bodies.
There is no card formatting, journal migration, or history deletion.

Recorded values show their actual age, or unknown age when clock quality does
not establish it. They are not used as fresh live vehicle-health evidence.
Stable units are supplied by metadata from the existing numeric decoders;
ambiguous legacy units remain explicitly unknown until a new persisted sample
establishes them. Current history records contain hashes and numeric values, so
this change does not invent historical strings/enums or unsupported units.

## UART work remains separate

No diagnostic connection or scheduling behavior changed in this build. Engine,
EGS and HVAC still use the established schedule; ABS remains disabled and KI/EWM
are not newly scheduled. Browser selection still changes only the displayed
module. It does not initiate a connection or change polling priority yet.

The audit confirmed one UART2 object with globally shared session/address,
keepalive, poll deadlines and DTC-progress state. `allRelaysOff()` also ends the
selected UART and drives every transceiver TX idle. Those operations must become
per-session before retaining independent engine and EGS connections. UART0 also
carries Serial debug output; it must not transmit diagnostic log text into a
K-line. HVAC/KI use timing-compensated software transmit/receive, so replacing
that path with a normal hardware UART is not qualified. The next milestone is
separate bounded transport/session state and measured keepalive timing before
enabling additional hardware UARTs or browser priority requests. GPIO reassignment
alone is insufficient and has not been shipped as concurrency.

## Verification

Native production-code tests cover recovery without module contact, paging,
missing/failed SD reads, corrupted records, ring rollover invalidation, bounded
memory and invalid clocks. Shared-client tests cover paging, malformed data,
duplicate records and storage failure without cached fallback. Chromium/WebKit
fixtures open transmission data before an EGS visit, reload and retrieve the
same SD values; Pi fixtures also recover its saved transmission temperature.
Existing history, streaming JSON, UART isolation, fault actions and other offline
checks are retained. Build/verification/deployment artifacts are under
`dist/saved-values/`. Physical multi-UART qualification is not claimed.

## Installed result

Firmware and all six matching SD UI files were uploaded and SHA256-readback
verified. Actual-device Chromium checks loaded a 72°C transmission record from
SD, reloaded the same timestamp/value, then displayed nine HVAC records. There
had been no EGS/HVAC connections since reboot. The Pi page independently loaded
the saved transmission temperature. These browser checks made no POST requests
and reported no JavaScript errors. First-page responses measured 153 ms for
32 transmission records and 67 ms for nine HVAC records.

The device remained online with zero history read/write errors, no sensor-table
overflow and no failed sensor-JSON sends. However CR2 did not answer the
automatic reconnect attempts after OTA; ignition/OBD context was requested.
Current autonomous logging has therefore not been hardware-verified on this
installation. The scanner's stored values remain viewable independently. No
ECU-init or UART timing changes were made, and no active tests or DTC clearing
were performed. Exact installation/health evidence is under `dist/saved-values/`.
