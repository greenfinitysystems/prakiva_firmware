# Firmware logging

All PRAKIVA serial messages use `core/prakiva_log.h` and one format:

```text
[I][BOOT] PRAKIVA starting; developer=0 log_level=3
[I][DIAGNOSTICS] Reset reason: POWER_ON (1)
[I][BOOT] Firmware 0.1.0 (fw-201a); hardware=ESP32-S3
[I][BOOT] Ready; controller_cycle_seconds=8
[W][DHT11] GPIO15 invalid: pulse_timeout; pulse=1 capture_us=204 ...
[E][STORAGE] LittleFS mount failed
```

These are illustrative lines, not an exhaustive boot transcript. PlatformIO's
monitor adds timestamps. Tags identify the owning subsystem; severity identifies
whether the line describes an error, a degraded/rejected operation, a useful state
transition, or developer detail.
`BOOT Ready` describes the startup service checks; it does not guarantee every
physical sensor has a valid reading or every remote destination is reachable.

## Windows builds

From the firmware directory in PowerShell:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"
& $pio run -e esp32-s3-devkitc-1
& $pio run -e esp32-s3-devkitc-1-dev
```

| Profile | PRAKIVA level | Arduino level | Intended use |
| --- | --- | --- | --- |
| `esp32-s3-devkitc-1` (default) | INFO | ERROR | Normal operation |
| `esp32-s3-devkitc-1-dev` | DEBUG | INFO | Development and fault diagnosis |

The developer profile retains the same hardware, partitions and optimization
settings. Output is under `.pio/build/<profile>/firmware.bin`. Neither command
uploads firmware. Select the same environment when uploading/monitoring; do not
accidentally upload a different profile's binary.

`custom_developer_logging` in `platformio.ini` is the project-wide switch (0/1).
The early configuration script `scripts/configure_logging.py` sets the profile
before build environments are copied and removes Arduino's later default-zero
logging define, avoiding conflicting definitions. The
default environment remains the normal profile so `pio run` builds only it.

For finer filtering, add `-DPRAKIVA_LOG_LEVEL=N` to `build_flags`:

| N | Included PRAKIVA messages |
| --- | --- |
| 0 | None |
| 1 | Errors |
| 2 | Errors and warnings |
| 3 | Errors, warnings and information |
| 4 | All of the above plus debugging |

An explicit level overrides the profile's PRAKIVA default. It does not override
the framework's independent level. ROM/bootloader output, panic backtraces and
watchdog diagnostics are outside this logger and remain available. API error
payloads, persistent startup records, alerts and the Diagnostics page are also
independent of serial filtering.

## Writing messages

```cpp
#include "core/prakiva_log.h"
PRAKIVA_LOGW("DHT11", "GPIO%d response timed out", pin);
PRAKIVA_LOGD("CONFIG", "Prepared %u bytes", unsigned(bytes));
```

- Use fixed uppercase tags without spaces and literal printf format strings.
- Do not add newline characters: each macro emits one complete line.
- ERROR: a service/operation failed. WARNING: rejected input, missing hardware,
  invalid readings or a degraded/recoverable state. INFO: startup summaries and
  meaningful transitions. DEBUG: inventories, bindings, per-attempt traces and
  periodic heap/stack/timing statistics.
- Do not put required work in a log argument. Disabled messages and their
  arguments are removed by the preprocessor; arguments must be observational.
- Keep production failure messages actionable. Log repeated failures on a state
  transition or with a cooldown; report recovery. DHT warnings retain their
  30-second repeat limit; scheduler driver rejection logs once until recovery.
- Do not log passwords, session tokens, endpoint keys, authenticated headers,
  complete configuration documents or arbitrary script/business payloads, even
  in developer builds. The old boot-time OTA JSON dump is removed; use its API
  or Maintenance diagnostics for structured status.
- Log from ordinary task context, outside interrupts/critical sections and
  preferably outside shared locks. No extra logging task, queue or buffer pool
  is allocated. A macro calls `Serial.printf` once; framework formatting may
  still allocate internally for a long line, so keep messages compact.

`tools/check_logging.py` compiles/preprocesses every level and the developer
default, checks disabled argument/string removal and printf formats, rejects an
invalid level, and audits source ownership of serial output. It executes no
generated test binary. It runs as part of `tools/validate.py`.
After building both profiles, `python tools/check_logging.py --images` additionally
checks the actual images for developer-only DEBUG strings and retained error logs.
CI runs this comparison so a profile cannot silently inherit the wrong log level.
