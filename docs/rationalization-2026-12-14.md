# Firmware rationalization - 14 December 2026

This pass preserves the existing automation model, app-facing JSON, saved
configuration formats, driver catalogue, GPIO assignments, timing rules and
explicit reboot boundary. It builds on the working two-controller BLE setup.
No dependencies, product definitions, signing keys or certificate rules changed.

## Changes

- The scheduler borrows a read-only view of the completed control image during
  its owner-loop evaluation. It no longer owns another static SensorSnapshot or
  clones endpoint/event JSON every cycle. Views must never cross acquisition,
  configuration commit or task boundaries. Copying APIs remain for owned snapshots.
- Acquisition exposes an internal publication revision. History copies sensor
  entries only for a new publication or a new aggregation window. Clock/window
  checks and pending-file retries still run independently. Timestamp deduplication,
  held readings at window boundaries, invalid gaps and CSV retention are preserved.
- Policy preparation retains JSON directly instead of serializing each temporary
  policy to an Arduino String and immediately parsing that string again. Policies
  remain owned by the prepared scheduler and validated before activation.
- Procedure ownership/refresh matching uses one shared matcher. Exact channel
  matches need no resolver lookup; aliases resolve their ownership key once per
  query. Commands outside active procedures avoid the ownership scan. GPIO aliases,
  cleanup retention and post-procedure reassertion retain their behavior.
- BLE peer status updates existing JSON entries instead of discarding and rebuilding
  the connection status object every worker turn. Its boot-owned catalogue and
  serialized radio operations are unchanged.
- Actuator retirement uses the common virtual driver interface, removing a concrete
  remote-driver cast from product runtime. Local outputs still apply their safe
  state immediately; remote outputs retain asynchronous safe delivery/retry.
- History and acquisition initialization implement their service methods directly,
  removing redundant free-function forwarding layers. Unused sensor-count/index
  accessors and an unused function-sensor helper were removed after checking callers.
  The initializer's unused input-binding branch was removed; OUT validation remains.

Compatibility migrations, Lua aliases, product simulators and regression fixtures
are retained: they are used features or protect supported stored configurations.
The product/platform boundary and main-loop/worker ownership remain intact.

## Measurements

PlatformIO size reports for the same pinned environments, before/after this pass:

| Environment | Static internal RAM before | After | Flash before | After |
| --- | ---: | ---: | ---: | ---: |
| Aquarium | 83,724 B | 78,276 B | 2,982,994 B | 2,980,826 B |
| Blank ESP32-S3 board | 83,724 B | 78,276 B | 2,978,654 B | 2,976,502 B |

Static internal RAM falls by **5,448 B (5.32 KiB)** in both builds. These are linker
figures, not measurements of free runtime heap or CPU time. JSON-copy and allocation
reductions depend on configuration size. No on-device timing gain is claimed.

The production history test calls record() 10,000 times with two unchanged sensors:
only **two entry copies** occur instead of the previous 20,000. Further assertions
cover actual CSV averages, held samples in the next window, invalid gaps, clock
recovery, failed-write retry, retention and topology remapping. Pipeline tests cover
publication revisions and read-only control-image borrowing under allocation failure.
Procedure tests cover exact/alias lookup counts and distinct components sharing GPIO.

## Validation and deployment

Build both `esp32-s3-devkitc-1` and `esp32-s3-board`. Run:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --skip-build --with-app
```

The suite includes the new production history test, Lua/functions, events,
procedures, frozen debugging, endpoint caches/recovery, revision-safe configuration,
storage/memory failures, diagnostics, authentication and release signing. The BLE
browser check exercises mocked radio requests; it does not establish radio behavior.

Update firmware using the normal profiles. No app update, filesystem upload, erase,
f??actory reset or configuration migration is required for this pass. Recheck both
controllers on hardware: normal cycles, BLE feed/LED reconnect, procedure cleanup,
debug enter/exit, Apply, and OTA admission/upload. Compare diagnostics with the same
configuration; the earlier five-hour soak predates this refactor.

## Remaining scope

The protocol dispatcher is still large, but splitting all handlers would add review
risk without a demonstrated runtime benefit. Lua/procedure image copies at resume
and repeated candidate-product composition during configuration preparation are
possible later targets; they need profiling before additional lifetime/caching changes.
Hot reload, new transports and reduced runtime build profiles remain separate work.
