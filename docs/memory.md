# Firmware memory allocation

Bulk application state belongs in PSRAM. `psramJsonAllocator()` owns JSON pools;
`makePsramObject<T>()` owns constructed C++ objects, calls their destructors, and
releases them with the matching capability allocator. Both explicitly request
PSRAM and do not silently consume internal RAM on allocation failure. Check
allocation/JSON overflow before publishing state or writing persistent data.
Construct PSRAM objects during service startup, after PSRAM initialization.

The memory pass moves acquisition's two snapshots/native progress table,
calibration entries, and endpoint runtime entries from internal static storage to
stable PSRAM allocations. Endpoint worker context addresses remain fixed for
their boot-owned lifetime; task stacks, semaphores and control scheduling are
unchanged. Remote HTTP mapping snapshots also explicitly allocate in PSRAM.

Alerts, boot logs, calibration, history metadata and OTA JSON now use the existing
PSRAM allocator. Alert persistence serializes its existing mailbox directly rather
than constructing another full mailbox tree. Failed alert operations retain a
rollback copy in PSRAM and restore it by moving ownership rather than allocating
another copy. Stored mailbox/calibration formats and API payloads are unchanged.

The 16 KiB multipart OTA buffer is allocated only for an authenticated chunk
upload and freed after handling, on abort, or before another upload starts.
It deliberately stays in internal RAM for the flash-write path. Allocation failure
rejects the chunk with `OTA_NO_MEMORY`; the sender must not advance its offset.
Signature, digest, offset, size, admission and activation checks remain intact.

Do not globally redirect malloc/new, move task stacks, or relocate ISR/DMA/cache-
disabled data merely because PSRAM is available. Arduino String and standard
container allocations have independent allocator policies: locating their owner
in PSRAM does not force nested buffers there. Preserve explicit size limits.
Small portable endpoint-contract validation temporaries still use default JSON
allocation; network/framework allocations need a separate capability-aware review.

Run `python tools/validate.py` for the board build and all host checks, including
`check_memory.py` for real persistent services with allocation/write fault injection.
Linker RAM usage measures static storage, not runtime free heap. After flashing,
compare internal free/minimum/largest-block and task stack high-water marks with
the same saved configuration: idle, a full alert queue, configuration preview/
Apply, concurrent OUT requests, and OTA upload/abort/retry. The moved allocations
must not prevent autonomous control or correct status/freshness handling.

The pinned ESP32-S3 build's static internal RAM decreases from 125,588 to 77,476
bytes: 48,112 bytes (about 47 KiB) recovered. This does not include configuration-
dependent runtime savings from JSON/alert copies, nor does it predict a measured
device heap value. OTA temporarily needs its 16 KiB internal upload buffer again.

Shared product v3 additionally retains one canonical JSON document in PSRAM and borrows stable strings in the resolver, replacing both serialized product views and repeated metadata parses. Procedures allocate only declared slots, use PSRAM VMs/images and collect suspended threads on completion/cancellation. No extra task stacks are created.
The completed v3/procedure build uses 72,900 bytes of static internal RAM (22.2% of 327,680), a further 4,576 bytes below the memory-pass baseline above. Flash usage is 2,271,514 bytes (34.7% of the application partition). Runtime heap and procedure peaks still require measurement on the controller.

Routine asynchronous sign-in now adds one lazy 4096-byte **internal** worker stack,
task control block, mutex and small bounded mailbox/HMAC context. The task remains
allocated after first use; it is not part of the Lua/procedure task model above.
Do not move this stack to PSRAM. There is one job/result, not one task per request.
See `authentication.md`; compare heap and worker stack reserve on the controller.

NimBLE host allocation now uses the library's supported PSRAM branch through a
project-owned per-file override. The pinned SDK's INTERNAL default must be removed
after loading nimconfig.h; simply defining EXTERNAL does not win precedence.
Controller/NPL allocations, task stacks and general malloc remain unchanged.
A runtime probe verifies the actual linked allocator before radio initialization.
See `ble-endpoints.md` for rollback and matched before/after measurements. No
specific byte saving is claimed until the same BLE workload is tested on hardware.
