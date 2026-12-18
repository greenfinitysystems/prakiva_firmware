# Aquarium product

Start with [../START_HERE.md](../START_HERE.md).
This directory owns its `product.json`, `build.json`, `registration.cpp`, `drivers/` and
`procedures/`, plus `release.json` and public `ota_public.pem`. Platform code is shared from the repository's src/include directories.
Selected by `custom_product_dir = products/aquarium` in platformio.ini.

See [../RELEASING.md](../RELEASING.md) for versioning, first USB flash and signed OTA.

`build.json` selects shipped implementations through `drivers.platform`. The local
`drivers/` folder is reserved for custom implementations selected through `drivers.product`;
the supplied product currently needs none. See [BUILD_AND_RECOVERY](../BUILD_AND_RECOVERY.md).

Native procedures register through the single `registerProductProcedures()` in
`registration.cpp`. Individual procedure files expose helpers called from there.
Lua procedures need no C++ registration.

Analogue pH module wiring and required two-buffer calibration: [PH_SENSOR.md](PH_SENSOR.md).
