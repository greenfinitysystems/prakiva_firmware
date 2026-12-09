# System diagnostics: storage and elapsed loop timing

Authenticated `get_system_diagnostics` remains a read-only, on-demand snapshot. The app
uses Diagnostics & Alerts > System > Refresh; opening disclosures makes no new request.
No partition layout, filesystem format, credentials, OTA signing/activation or scheduler
cadence changes are involved. Diagnostics never initialize/erase NVS, mount/format a
filesystem, verify a full firmware image, create a worker, or write telemetry to flash.

## Storage

`data.storage` contains:

| Field | Meaning |
| --- | --- |
| `flash_bytes` | Physical flash chip capacity |
| `filesystem` | LittleFS label, format, partition capacity, usable total/used/free byte counters and `available` |
| `nvs` | NVS partition capacity, used/free/available/total entry counts, namespace count and `available` |
| `firmware_slots[]` | App partition label/address/capacity, running/boot/next-update roles, image length and capacity minus image length |

The current `default_16MB.csv` table reserves app0 and app1 at **6.25 MiB each**, a
**3.375 MiB** data partition labelled `spiffs` (mounted as LittleFS), and **20 KiB** NVS.
Other reserved regions include OTA selection metadata and a core-dump partition. The
API discovers capacities/roles at runtime; it does not hardcode these sizes or assume
app0 is running. Filesystem mounting and diagnostics share `STORAGE_PARTITION_LABEL`.

LittleFS counters are queried only if storage is ready. Query failure, inconsistent
sizes or an unmounted filesystem produce `available:false` and null byte counters.
The UI must never turn unavailable data into "zero free". Partition capacity remains
visible independently of filesystem statistics.

NVS uses `nvs_get_stats("nvs", ...)`. **Available entries** are SDK-reported entries
available for data, whereas **free entries** also include reserved entries. NVS uses
variable entry/page overhead: do not multiply entry counts into a claimed number of
free user bytes. NVS failure produces unavailable/null statistics.

Firmware slot space is not file storage. An OTA update replaces its target image; it
does not need the new image to fit beside the old one. `image_bytes` comes from bounded
image metadata inspection (`esp_image_get_metadata`), not `ESP.getSketchSize()` or a full
checksum/hash/signature verification. `remaining_bytes` is capacity minus metadata image
length, not an integrity result or a guaranteed maximum signed OTA package size.

Slot `image_state` is one of:

* `metadata_read`: image length is available and within the partition bounds.
* `no_image_header`: no image magic was detected. This does not assert that every byte
  of the partition is erased or that a partial image is usable.
* `unavailable`: metadata/read failure, zero image length or an out-of-bounds length.
* `ota_busy`: inactive-slot inspection is deferred during OTA transfer/activation/trial.

Unknown image length and remaining capacity are null. The app displays roles and reserved
capacity even when image metadata is unavailable. No OTA verification policy is weakened.

## Main-loop timing

Existing `samples`, `last_us`, `average_us` and `max_us` remain **microseconds**; the app
divides by 1000 exactly once for milliseconds. These are elapsed durations across all
fast loop iterations, not controller-cycle durations or CPU-usage measurements.
The intentional `delay(2)`, task scheduling, synchronous HTTP handling and developer
diagnostic logging are included. `setup()` initialization remains outside the loop timer.

Main-loop statistics additionally contain:

```json
{
  "slow_threshold_us":100000,
  "slow_samples":1,
  "max_iteration":{
    "sample":1,
    "start_uptime_ms":4000,
    "duration_us":5709950,
    "slowest_stage":"wifi_api",
    "slowest_stage_us":5700000,
    "stages_us":{"wifi_api":5700000,"yield":2000}
  }
}
```

This abbreviated example illustrates the shape; the firmware reports every stage.
Before the first completed iteration both records are null. `max_iteration` identifies
the largest elapsed loop; `last_slow_iteration` identifies the latest loop at or above
the **100 ms diagnostic threshold**. A later, smaller stall updates the latter without
overwriting the peak. With one slow iteration both records describe that iteration.
The threshold is not a watchdog deadline or a failure alarm.

Stages: actuator servicing, procedures, acquisition/snapshot, history recording, history
flush, scheduler, Wi-Fi/API/discovery, network monitor, pending reboot, indicator, OTA
health, loop yield and diagnostic logging. Their durations belong to the same recorded
iteration. The slowest stage locates elapsed time, not necessarily uninterrupted CPU
execution. The nested network breakdown additionally identifies selected API operations;
neither measurement by itself proves a root cause.

The profiler uses fixed RAM and the existing 64-bit monotonic ESP timer. It performs no
per-loop allocation, flash write or new log emission. Records reset on reboot. Small
timing-instrumentation overhead is included in the measured elapsed time. Control
processing continues to cover the first part of the loop through scheduler evaluation.

An API response is generated during the current iteration and therefore shows previously
completed loop timings. Refresh again to see whether the prior request caused a new
maximum. Iteration **1** confirms a first-loop delay; the start uptime distinguishes
that from time spent in `setup()`.

## Verification

`authentication_worker` separately reports lazy worker creation, nonblocking sample
availability, job counts, elapsed/batch timing and internal stack reserve. See
`authentication.md` for fields and ownership. Routine login derivation is outside
the main loop; administrative claim/password-change/reset hashing still appears in
the nested API hash timing. The app displays a separate Authentication worker section
and supports absent/unavailable samples. Never add worker elapsed time to loop time.

From firmware on Windows:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_system_diagnostics.py
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --skip-build
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1
```

The host check compiles the real diagnostics service with SDK substitutes. It exercises
filesystem errors, NVS reserve accounting, OTA metadata exclusion, partition-role changes,
missing/oversized images, initial/later loop stalls, preserved peak/latest records and
timer values beyond 32-bit microseconds. The app's `npm.cmd run validate` includes
`check:diagnostics`, strict parser/units tests and existing regressions.

`tools/prakiva_system_diagnostics_test.py` remains a read-only, authenticated hardware
endurance tool. Its CSV now includes filesystem free bytes, NVS available entries and
the peak iteration/uptime/stage and separate authentication worker metrics. It creates a new output file rather than overwriting
an earlier log. Hardware values and actual slow-loop causes require device verification.
