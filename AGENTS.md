# PRAKIVA firmware

Read `../AGENTS.md` for architecture, wire contracts and resource-binding verification status. Preserve existing working-tree edits.

## Target, dependencies and layout
- ESP32-S3 DevKitC-1, N16R8 hardware (16 MB flash, 8 MB OPI PSRAM); Arduino C++ with PlatformIO environment `esp32-s3-devkitc-1`, `espressif32` platform, QIO flash and `qio_opi` memory. `BOARD_HAS_PSRAM` and `PRAKIVA_OTA_ENABLED=1` are enabled.
- `platformio.ini` declares ArduinoJson, RTClib, Adafruit NeoPixel, Adafruit DHT, OneWire and DallasTemperature. Platform and libraries are not version-pinned; inspect installed versions before upgrades.
- `src/main.cpp`: startup sequencing and cooperative loop. `src/core/` + `include/core/`: Wi-Fi/protocol, storage, identity/auth, clock, acquisition/history/calibration, diagnostics and OTA.
- `src/product/` + `include/product/`: product projections, resource registry/manager, component initialization and capability dispatch. `src/components/core/` defines interfaces/registry; `drivers/` implements hardware, dummy, virtual and remote drivers. `src/scheduler/` + `include/scheduler/`: policy loading/evaluation.
- `product_specs/aquarium_controller.json` is canonical for product `prakiva_aquarium_rev1`, revision `1.0`, resources, components, mappings and capabilities. `scripts/embed_product_spec.py` embeds exact UTF-8 bytes and generates identity from `firmware_identity.json`. Never edit `.pio/build/.../generated_include/` headers.
- `tools/`: Python resource simulator, API/hardware integration checks, OTA checks and release signer. Read each tool's arguments before execution; several change controller state. `lib/` currently contains only its placeholder README.

## Pinout and behavior
GPIO numbers below are ESP32 GPIOs, not connector positions. Keep product resources and driver configuration in sync.

| Function | GPIO | Current implementation |
| --- | --- | --- |
| White / red / green / blue lighting | 4 / 5 / 6 / 7 | PWM, 5 kHz, 8-bit, input 0–100%, starts at zero |
| Fan / CO2 / heater / chiller / filter group | 14 / 15 / 16 / 17 / 18 | Active-high binary, starts LOW; spec records LED-only testing without relay/mains |
| DS3231 RTC SDA / SCL | 8 / 9 | `Wire.begin(8, 9)` in `prakiva_time.cpp`; active despite stale resource descriptions saying reserved |
| DS18B20 water temperature | 10 | OneWire, first probe, asynchronous 12-bit conversion (750 ms), 2 s sample interval |
| DHT11 temperature + humidity | 11 | Shared driver bus/cache, minimum 2200 ms between acquisitions |
| Onboard addressable status LED | 48 | NeoPixel, owned by indicator service |
| pH ADC | 1 | Reserved; current pH component uses a dummy driver |
| Ultrasonic trigger / echo | 12 / 13 | Reserved; no physical ranging driver active |
| Relay master enable | 21 | Reserved, not activated |

Do not infer physical driver support from a GPIO declaration alone. Check component driver assignments; other test/dummy/virtual components remain in the product. GPIO is 3.3 V logic; confirm external sensor voltage, pull-ups and output interface hardware before connecting loads.

## Runtime constraints
- Follow existing `prakiva` namespace, `prakiva_*.h/.cpp` pairing and driver interfaces. Product-specific GPIO/IDs belong in the product specification, not scheduler logic.
- Keep autonomous control running while the app disconnects. The loop updates actuators, acquisition, history, scheduler, HTTP/network, indicator and OTA health. Avoid adding blocking I/O to this path; resource HTTP work uses the resource manager workers.
- Preserve measurement validity/status separately from driver readiness; a disconnected probe must not fabricate readings or prevent boot. History aggregates 300 s windows and retains 288 points, with gaps for unavailable data.
- Use the existing PSRAM JSON allocator for large documents. Loop task stack is 16 KiB; JSON nesting limit is 30, protocol request limit 64 KiB, persisted configuration record limit 48 KiB. Controller cycles allow 1–60 s; remote HTTP intervals allow 1–3600 s (default 5 s).
- Resource registry capacity is 32 total; current product exposes up to 8 user endpoints and three remote sensor/three remote actuator slots. User resource declarations and remote bindings activate at boot; saving configuration does not rebuild the live resource registry. Keep persisted, registered and runtime states distinct.
- Configuration/history use LittleFS on partition label `spiffs`; identity, ownership, Wi-Fi and time settings use Preferences/NVS. Preserve atomic configuration temp/backup verification and `LittleFS.begin(false, ...)` (no automatic destructive format).
- `default_16MB.csv` resolves from the installed Arduino framework, not this repository. Inspected layout: app0/app1 each `0x640000` (6,553,600 bytes); filesystem `0x360000`; separate NVS, OTA data and coredump partitions. `maximum_size=16777216` in PlatformIO is not the OTA image capacity.
- Preserve signed-manifest verification, SHA-256, product/hardware checks, monotonic release sequence, OTA admission interlocks and trial/rollback health checks. Release identity belongs in `firmware_identity.json`; do not store private signing keys in the repository.

## Windows PowerShell commands
The installed PlatformIO executable is outside PATH. Use its explicit location:

```powershell
Set-Location 'C:\Users\Bibhas\Documents\Projects\prakiva\prakiva_firmware'
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1
```

Output: `.pio/build/esp32-s3-devkitc-1/firmware.bin` (and `.elf`). If PlatformIO is on PATH, `pio run -e esp32-s3-devkitc-1` is equivalent. The pre-build script runs automatically; do not run it as a standalone Python script.

```powershell
# Flash only when hardware upload is part of the requested task; confirm actual COM port.
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e esp32-s3-devkitc-1 -t upload --upload-port COM4
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" device monitor --port COM4 --baud 115200
```

`COM4` is the configured monitor port, not a guaranteed device assignment. Monitor filters add timestamps, log files and exception decoding. A compile does not validate sensor wiring, endpoint execution or OTA rollback; use the relevant simulator/device checks when those behaviors change. No automated PlatformIO unit-test suite is configured.
