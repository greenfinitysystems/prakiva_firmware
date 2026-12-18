# Custom product drivers

This folder is intentionally empty of implementations. Select shipped drivers through
`drivers.platform` in `../build.json`; do not copy their files here.

For a custom driver, copy and adapt the sensor or actuator template from root `examples/`,
add its descriptor to `catalog.json`, and select its ID in `drivers.product`. Headers and
sources in this catalogue are relative to this product folder (`drivers/MySensor.h`,
`drivers/MySensor.cpp`). Dependencies use explicit `platform:ID` or `product:ID` references.

Use the same unqualified ID in `../product.json`. See [START_HERE](../../START_HERE.md)
and [BUILD_AND_RECOVERY](../../BUILD_AND_RECOVERY.md) for examples and promotion guidance.
Only selected custom driver sources compile; native procedures belong in `../procedures/`.
