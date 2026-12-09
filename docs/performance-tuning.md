# Phase II performance investigation

The initial controller report showed a 5711.965 ms loop peak, with 5708.034 ms
inside Wi-Fi/API/discovery handling. Additional on-device instrumentation identified
`authenticate_owner`: 5712.284 ms HTTP total, 5702.167 ms API processing and
**5695.845 ms password/PIN hashing in one call** (99.7% of HTTP time). This is a
measured synchronous password-verification stall, not a first-loop initialization
or socket-timeout diagnosis.

## Correction

Routine sign-in now derives the same 100,000-round PBKDF2-HMAC-SHA256 verifier on
one lazy FreeRTOS worker. It runs on core 0, priority 1, with a 4096-byte internal
stack and yields between batches of 128 rounds. Main-loop protocol handling only
admits/polls the job and publishes a successful owner session. NVS, configuration,
control state and session ownership remain serialized. See `authentication.md` for
the exact wire protocol, bounds and invalidation rules.

The app polls with a short-lived bearer ID, sending credentials once. Firmware and
app must be updated together. Existing stored credentials are unchanged; no factory
reset is needed. Authentication diagnostics expose worker elapsed/batch/stack metrics
separately from main-loop traces. Login still takes time and may take longer because
of deliberate yields; the goal is autonomous-control responsiveness, not weaker
password hashing. This adds one worker stack after first sign-in, retained until reboot.

Claim, password-change and reset-PIN administrative hashes remain synchronous.
HTTP framework waits and other operations have not been declared fixed by this change.

## Diagnostic build

Each retained `max_iteration` / `last_slow_iteration` now has `network`:

| Field | Elapsed time or identity from that same loop |
| --- | --- |
| `maintenance_us` | Pending Wi-Fi switching/reconnect/status and OTA polling |
| `http_server_us` | Complete `server.handleClient()` call |
| `handler`, `handler_entered` | Selected route category and whether its final callback ran |
| `operation` | Fixed allowlisted operation label; unlisted/invalid operations become `other` |
| `before_handler_us` | Time from HTTP entry to final callback: request read/parsing/dispatch |
| `handler_us` | Final callback, including its processing and response |
| `api_processing_us` | JSON API parsing, validation, execution and response construction |
| `password_hash_us`, `password_hash_calls` | Password/PIN derivation within that iteration |
| `response_send_us` | Calls sending HTTP responses, including early IN admission rejections |
| `after_handler_us` | Remaining server work after the final callback |
| `discovery_us` | UDP discovery handling |

Times are microseconds on the wire. The app converts once to milliseconds. **These
are nested timings, not independent values to add together**: password derivation is
inside API processing, which is inside the handler/HTTP total. Framework time can also
include body callbacks, waiting, task preemption and connection cleanup. If the final
handler never ran, before/handler/after timings are not an attribution of all HTTP time;
inspect `handler_entered:false` and the HTTP total instead.

Records are fixed RAM, captured with the existing monotonic clock and copied with their
parent loop. Fast subsequent loops cannot overwrite the peak record's operation/hash
timing. There are no per-request logs, dynamic trace buffers or flash writes. Request
bodies, raw operation strings, credentials, tokens, endpoint paths and keys are never
retained. Trace mutation remains in the serialized Arduino loop context.

## Controller acceptance measurement

1. Build/upload matching firmware and app. No factory reset is required.
2. Let the controller operate before connecting the app. Capture an initial diagnostics
   snapshot if useful, but do not treat setup time as a loop sample.
3. Perform one fresh sign-in (explicit sign-out/sign-in if the app would otherwise reuse
   a session). Biometric and password sign-in should both be tested eventually.
4. After the dashboard loads, open **Diagnostics & Alerts > System > Processing & timing >
   Slowest recorded loop > Wi-Fi & HTTP breakdown**. Check the most recent slow loop too
   if it differs. Refresh again to include the preceding diagnostics request.
5. Record the operation, HTTP total, before-handler time, API processing, password/PIN
   hashing and call count, response sending, cleanup and discovery. Also retain the
   iteration number, uptime, controller cycle and free/minimum heap and stack reserve.

The existing read-only `tools/prakiva_system_diagnostics_test.py` captures the retained
network breakdown in its endurance CSV. Do not run it without the operator's intended
controller connection/credentials. Its --once output also prints the full response.

## Acceptance after correction

Compare the same fresh password and biometric login workload on matching firmware/app.
Watch a live sensor and a running procedure throughout authentication; acquisition
must keep its configured CC cadence and procedures must continue servicing waits.
Then inspect the retained loop peak and the separate Authentication worker panel.
Routine login should no longer show multi-second `password_hash_us` on the main loop.
The worker should show one completed derivation, 100,000 iterations, bounded batch
latency and adequate stack reserve. Record free/minimum/largest heap as well.

Test wrong credentials, back navigation during sign-in, repeat/concurrent login and
logout. A failed/cancelled/expired job must never create a session. Confirm subsequent
Apply and OTA behavior under the usual resource load. Host and browser checks cannot
establish real ESP32 task scheduling, stack reserve or sensor/procedure timing;
these post-correction device results are pending.

If a different slow operation remains, use before-handler/handler/send/discovery
attribution before changing transport settings. Preserve IN request limits, flood
control and OTA multipart behavior; never blindly shorten installed library timeouts.

## Documentation sequence

After performance tuning and acceptance, prepare three source-verified wikis:

1. **Developer guide:** product definition, drivers/resources, native extensions, Lua,
   build/test/OTA/release workflow and examples for a new product.
2. **App user guide:** adoption/login, configuration/drafts/Apply/reboot, objects and
   policies, dashboards, diagnostics, backup/restore and maintenance.
3. **Architecture reference:** runtime lifecycle, modules/tasks, contracts, process image,
   dependencies/events/policies/procedures, ownership, persistence, security, memory,
   networking/OTA, limits and failure/recovery behavior.

These follow successful hardware validation of tuning.
