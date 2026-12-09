# Asynchronous owner sign-in

Authentication contract version **2** is advertised by capabilities. This prototype
requires matching app and firmware. The existing salted 48-byte owner verifier,
legacy verifier read fallback, SHA-256, 100,000 PBKDF2 iterations and 32-byte result
are unchanged. There is no password reset or NVS migration for this change.

## JSON API

Use the existing `/api/v1` request/response envelope and `protocol_version:"0.1"`.
`authenticate_owner` takes `user_id` (3–32 UTF-8 bytes) and `password` (8–64 bytes).
Strings containing embedded NUL are rejected. An accepted request returns:

```json
{"device_id":"...","authentication_pending":true,"authentication_id":"32 lower-case hex characters","poll_after_ms":250}
```

Send `get_authentication_result` with only `authentication_id` (and the normal
request envelope). No owner session is required: the unpredictable 128-bit ID is
a short-lived bearer credential and must not be logged or persisted. Pending polls
return the same shape/ID. Successful polling returns the established login result:

```json
{"device_id":"...","authenticated":true,"owner_user_id":"...","session_token":"64 lower-case hex characters"}
```

Success consumes the ticket once and creates/replaces the RAM-only owner session
on the main loop. Wrong password or username returns `INVALID_CREDENTIALS`; unknown,
consumed, expired or invalidated IDs return `AUTHENTICATION_EXPIRED`. Other errors:
`AUTHENTICATION_BUSY`, `AUTHENTICATION_NO_MEMORY`, `CRYPTO_FAILURE`, `STORAGE_FAILURE`,
`CONFIG_NOT_READY`, `NOT_CLAIMED`, and existing malformed-request errors. There is
no synchronous fallback if task creation or allocation fails.

## Ownership and bounds

* One admitted job/result system-wide; further sign-in requests receive Busy.
  Admission cooldown is one second. No unbounded request/password queue exists.
* Admission expires after 60 seconds; a completed/failed result is retained for at
  most 10 seconds, also bounded by that admission deadline. Wi-Fi maintenance
  services expiry even if the client never polls. Main-loop mailbox reads never
  block: contention is treated as Pending/Busy or unavailable diagnostics.
* A lazily created `auth_crypto` task runs at priority 1 on core 0. Its 4096-byte
  internal stack/task/mutex remain until reboot. It sleeps on notification when
  idle and yields one RTOS tick between batches of at most 128 PBKDF2 rounds.
* Only copied password/salt bytes and derived bytes cross the mailbox. The worker
  never reads NVS, issues sessions, mutates configuration/control state, builds
  JSON, or touches the main-loop timing trace. Input, derivation and result buffers
  are explicitly cleared. The HMAC context is freed on completion/error/cancellation.
* Main-loop state owns verifier comparison, ticket lifetime and credential epochs.
  Credential replacement, reset and session invalidation cancel pending jobs;
  stale results cannot issue a session. Cancellation survives mailbox contention
  through an atomic marker and is checked before each batch and publication.
* Incorrect usernames still undergo derivation. Existing sessions remain valid
  during failed or pending login; successful new login replaces the old session.

The app submits credentials once, polls every 250 ms (bounded 100–1000 ms), and
stops accepting the result when login navigation is cancelled or its 60-second
deadline expires. A result arriving after cancellation is not saved or used to navigate.
The server releases abandoned work by timeout; no public cancellation API exists.
An already processed successful poll may have rotated the server session even if
the client navigates away before receiving its response.
Biometric cancellation and temporary Busy errors must not erase saved credentials.
Integration tools use `tools/prakiva_auth_client.py` for the same polling contract.

## Diagnostics and limits

`get_system_diagnostics.authentication_worker` reports `created`, `sample_available`;
when available: `busy`, `state` (`IDLE`, `HASHING`, `RESULT_READY`, `FAILED`),
`started`, `completed`, `failed`, `cancelled`, `last_duration_us`, `max_duration_us`,
`max_batch_us`, `iterations`, `batch_rounds`, `stack_bytes`, `core` and nullable
`stack_min_free_bytes`. Counts/timings are since boot; no secrets or job IDs appear.
Elapsed job duration includes scheduled yields. It is separate from main-loop
timings and is not a measure of continuous CPU occupation.

Claim, password change and reset-PIN verification still use synchronous derivation.
This change isolates routine sign-in only. It does not make HTTP service fully
asynchronous, change transport security, move network buffers to PSRAM or guarantee
hardware latency. Verify worker stack reserve, network coexistence and control
cadence on the controller before considering this performance correction accepted.

## Windows checks

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/check_authentication.py
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" tools/validate.py --skip-build
# From prakiva_app:
npm.cmd run validate
```

The host test compiles real config/worker code with a threaded RTOS substitute and
compares the derived bytes with Windows BCrypt PBKDF2 at 100,000 rounds. It tests
admission, expiry, wrong credentials, crypto/storage/task failures, one-use tickets,
revocation/password changes, cancellation contention and owner-loop progress.
