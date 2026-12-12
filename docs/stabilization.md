# Control and configuration stabilization

This contract extends endpoint v2 and channel-command v1. Update app and firmware together;
no factory reset is needed. Apply never requests a reboot. Existing threshold settings
without failure-handling fields retain their previous hold behavior.

## Command delivery and failed inputs

Remote actuator queue acceptance is not HTTP delivery or physical feedback. The driver
retains pending and accepted commands separately. After a failed exchange it first attempts
its destination-unit safe command, subject to endpoint pacing and bounded retry spacing.
Once that succeeds, it requests the current policy command again, even if unchanged.
BLE disconnects also revoke completed acknowledgements: an unchanged policy target must
be reasserted after safe delivery, rather than assuming a rebooted peer retained its output.
Unsent requests are cancelled and old-link completions cannot restore their caches.
Normal commands cannot bypass safe recovery. Removing a policy defers its requested safe
command until an outstanding operation completes; it is not lost because the queue is busy.
Retiring/rebound destinations continue their separate old-destination safe retirement.
Destinations must accept idempotent state-setting commands. A lost HTTP acknowledgement
does not prove the remote action did not occur; safe recovery/reassertion can repeat a
command. Exactly-once physical execution is not promised. One-shot/non-idempotent actions
must not be modeled as continuous actuator destinations. Explicit endpoint invocations
still have no ordinary automatic retry.

Curve state advances only after driver acceptance. A rejected command remains eligible
for retry; constant curves can recover after asynchronous failures. Small analogue changes
accumulate against the last emitted output rather than the immediately previous evaluation.
Curve math/normalized dispatch retains double precision; physical drivers own quantization.

Threshold inline settings optionally add:

```json
{"failure_mode":"safe","failure_grace_seconds":15,"safe_value":0}
```

`failure_mode` is `hold` or `safe`. Missing mode means legacy `hold`. Safe grace is an integer
0–3600 seconds, measured monotonically from the first failed evaluation. Safe value is a
normalized finite 0–1 command. An uninterrupted failure exceeding the grace dispatches it.
The controller must keep running to evaluate a grace deadline; remote delivery still depends
on transport availability. The grace is assessed at control-cycle boundaries.
Recovery clears the failed-input timer and resets threshold hysteresis after safe fallback:
the safe command remains until a threshold is crossed. Resource-value policies retain their
immediate configured safe fallback. Invalid curves are rejected during preparation.

## Shared process image and sample quality

Sensor acquisition and publication follow the configured controller cycle (1-60 seconds).
Each cycle reads native drivers once, captures endpoint caches, evaluates functions and
derived sensors in dependency order, and publishes one complete image. Readings and sample
IDs remain unchanged between cycles. Nonblocking sensor-driver `update()` work is serviced
at 100 ms intervals; DS18B20 conversions keep their hardware cadence without publishing
between cycles. Asynchronous actuator updates, procedures, live calendar observation and
network service continue independently. Lua evaluation follows that same acquisition cycle;
the scheduler consumes that exact completed image, including endpoint caches and calibrated
sensor inputs, once per image ID. Endpoint workers cannot change a decision halfway through
the captured cycle. Calendar minute transitions retain their independent observation path.

DHT11 temperature/humidity share one bounded GPIO transaction and cache. The 20 ms
start signal yields with interrupts enabled. Response capture uses elapsed-time limits
(200 microseconds per pulse, 8 milliseconds for the full frame), aborts on the first
timeout and always restores interrupts. A missing, stuck, malformed or bad-checksum
sensor reports invalid readings; it does not retry continuously or weaken watchdogs.
`check_control_pipeline.py` injects faults at every data pulse and covers recovery and
microsecond-counter rollover. Electrical timing and long-running stability still need
bench validation; a watchdog/backtrace is required to attribute a particular reset.
The first response LOW is measured only after the release delay, so its remaining
tail has no minimum-width requirement. DHT warnings identify GPIO, failure reason,
pulse index and capture duration; repeated identical failures log at most every
30 seconds, and recovery is reported. Invalid readings remain invalid between logs.

Controller-cycle timing is cached in RAM after its initial NVS read and changes only after
a successful settings write. Prepared policy JSON is retained rather than reparsed each
cycle; numeric function commands are read directly from the validated image.

`get_capability` sensor responses additionally include:

```json
{
  "raw_value":{"numeric_value":"490","value_type":"float64"},
  "sample":{"id":"opaque-sample-id","age_ms":700,"freshness_limit_ms":34000}
}
```

Raw and corrected readings come from the same snapshot entry. `sample.id` is opaque and
must not be interpreted as UTC time. Age uses controller monotonic time; null means unknown.
Positive lifetime expires the sample; zero disables source-age expiry (for example an
endpoint explicitly configured not to expire). Native/derived allowance is at least 15 s,
or two controller cycles plus 4 s. Endpoint sources retain their configured cache lifetime.
Known stale native/local readings are invalidated before scripts/policies consume them.

The app advances received ages using its own monotonic clock and separately watches HTTP
receipt freshness (15 s on the new metadata path). It never subtracts controller UTC from
phone UTC. Stale gauges retain the last value with a warning; invalid/unavailable readings
remain distinct. Older firmware falls back to timestamp-progress detection and separate
optional calibration reads. New firmware needs no extra calibration request per reading.

## Revision-guarded, prepared Apply

Discovery advertises `configuration_contract_version:2` and `configuration_limits`:
48 KiB maximum persisted record and 64 KiB maximum protocol request. Limits include JSON
escaping, UTF-8 and record metadata; 16 individually valid 4 KiB scripts cannot all fit.

`get_configuration` returns `configuration_revision`, `active_configuration_revision`
and `activation_state` (`active`, `pending_reboot` or `startup_failed`) alongside existing fields. Existing
timestamped files without a revision start at revision 0. Every successful save increments
the persisted revision, including multiple saves in the same UTC second. Failed commits
leave the previous revision unchanged. Recovery loads the backup's revision.

`set_configuration` requires `expected_revision`, equal to the revision read for the
reviewed candidate. Missing tokens return `REVISION_REQUIRED`; mismatches return
`CONFIGURATION_CONFLICT` without writing or activating anything. Revision exhaustion is
rejected. Owner authentication remains required.

Before persistence the controller validates proposed declarations, source/failure/curve
settings and budgets, and prepares replacement Lua and scheduler runtimes when topology
is unchanged. Allocation/compilation failure leaves the active runtime intact. The verified
filesystem commit is followed by swapping the already-prepared runtimes; no re-read,
recompile or blanket output reset occurs after saving. Removed policies request safe states.
Boot-owned topology remains pending until an explicit reboot; its old active revision is
reported separately. Startup script/policy failures report `startup_failed` and are included in OTA startup-health checks. Runtime retirement of removed incoming routes/destinations still applies.

Read-only `prepare_configuration` runs the same preparation and releases the candidate;
its response includes canonical configuration, `base_revision`, `reboot_required`, payload
bytes and record limit. It never changes outputs or persists anything. The app reviews
changed areas/budget/reboot impact before Apply, then sends the frozen reviewed candidate
with that revision. Local edits after review invalidate it. Failed/conflicting Apply retains
drafts. Backup rollback only restores if read-back still equals the attempted restore and
uses the current expected revision; it must never overwrite an unrelated concurrent update.

Legacy source/slave migrations remain isolated and necessary for supported backups. They
are not dead runtime code. Legacy channel adapters need free function slots; preflight
reports capacity failure explicitly. Ranges too narrow for the legacy adapter's formatting
require an explicit conversion rather than generating a zero denominator.

## Diagnostics and validation

Lua errors identify dependency collection/ID and unavailable field paths. Function status
includes last successful image/timestamp; after failure `last_valid_values` is explicitly
historical and never used implicitly as a live script result. Snapshot-only status inspection
still never executes a dormant function.

Firmware/platform/framework/library versions in platformio.ini are pinned to the tested
installation. Host tooling is pinned/cached under ignored `.pio/host-tools`; experiments
are not required. From firmware on Windows:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --with-app
```

This builds firmware, runs actual Lua/endpoint/acquisition/scheduler/storage/timing host
checks and validates the sibling app. `--skip-build` is only for an already completed build.
The app's standalone command is `npm.cmd run validate`. None of these commands flash or
contact a controller.

CI workflows are supplied in both repositories. The app workflow requires repository variable
`PRAKIVA_FIRMWARE_REPOSITORY` (`owner/repository`), optionally `PRAKIVA_FIRMWARE_REF` (default
main; set a matching firmware branch/tag for paired changes), and a read-only
`PRAKIVA_CI_TOKEN` secret for private cross-repository checkout. Hosted CI itself must run
after these are configured and changes are pushed; local validation is not a hosted CI result.

Device acceptance still needs long-running tests, disconnect/reconnect, invalid/stale inputs,
safe delivery/recovery, policy removal during an outstanding command, configuration/backup
failure, reboot-owned topology, and OTA. Host fault injection does not simulate power loss
on physical flash or confirm a real load's safe state.

Configuration preparation responses preserve the success envelope and normalized
`data.configuration` through an append-only serializer without duplicating the
configuration tree. ArduinoJson's Arduino `String` writer clears its destination;
never use a second `serializeJson(..., output)` call to append to an existing JSON
response. `check_storage.py` covers empty and 26 KiB preparation responses, metadata,
escaping, and reproduces the destructive writer behavior.
