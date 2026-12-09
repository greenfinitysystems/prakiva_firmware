# Platform/release settings

Normal product development happens in `product/`. This directory is for deliberate
platform/release administration, not driver implementation.

`ota_public.pem` is the **public** EC P-256 trust anchor embedded during the build.
The existing trust anchor was moved here unchanged. Private keys never belong in
this repository and builds never generate keys. See `product/START_HERE.md` for
OpenSSL generation, signing, backup and explicit key rotation.

Version/build/sequence remain in root `firmware_identity.json`; board, dependencies,
serial ports and platform build settings remain in root `platformio.ini`.
