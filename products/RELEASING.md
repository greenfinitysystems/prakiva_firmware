# Product releases and OTA: start to finish

## Which file owns each value?

| File | Fields / purpose |
| --- | --- |
| Root `firmware_identity.json` | `firmware_version` (platform version), `firmware_build` (platform build label), `hardware_family` |
| `products/<name>/release.json` | `product_version`, `release_sequence` |
| `products/<name>/product.json` | Product ID and physical hardware revision, plus the automation product definition |
| `products/<name>/ota_public.pem` | Public EC P-256 key trusted by this product's firmware |
| External protected key storage | Matching private key and its backup; never copied to firmware, app or Git |

The selected PlatformIO profile combines these into the firmware. The app shows
platform and product versions separately. Updating only product drivers, procedures
or built-in definitions can leave the platform version unchanged: update that
product's version and sequence. A platform change can update the shared version;
increase each product's sequence when releasing it with that platform change.

Sequences are positive 32-bit integers. OTA accepts only a sequence strictly greater
than the running image. Version strings are descriptive; they do not decide order.
Do not use hardware_revision as a software version: OTA requires matching product ID,
hardware family and hardware revision. A different hardware revision needs a matching
initial installation, rather than bypassing the compatibility check.

Both supplied products start with product version `0.1.0` and sequence `11632`.
These preserve the existing deployment baseline; never reset them to 1. For the next
OTA, choose at least 11633, or higher than the actual installed sequence. Builds do
not increment sequences automatically. Separate product sequences may evolve independently.

## Existing controllers: preserve their trust

The former `config/ota_public.pem` was copied unchanged to both product directories.
They are separate files but initially trust the same key. Use its original matching
private key. File reorganization does not install or rotate keys on a controller.
No private key was generated or moved by this restructuring.

The public key is compiled into firmware, not installed separately in NVS. The app
only transports signed packages. This uses a public/private key pair, not an X.509
certificate: there is no certificate expiry, CSR or self-signed certificate step.

## A new product's first USB installation

1. Copy `products/bare` into `products/my_product`, change its product ID/hardware
   settings and add a PlatformIO profile selecting that directory.
2. Decide whether the new product shares an existing trust key or gets its own.
   Copying the template also copies its public key; it does not create a new pair.
3. For a genuinely new independent trust key, generate it once before first flash.
   The following example intentionally replaces only the NEW product's template public key:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"
$python = "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
$openssl = 'C:\Program Files\Git\usr\bin\openssl.exe'
$product = 'products/my_product'
$keyDirectory = Join-Path $env:USERPROFILE 'prakiva-signing/my_product'
New-Item -ItemType Directory -Force -Path $keyDirectory | Out-Null
$privateKey = Join-Path $keyDirectory 'ota_private.pem'
if (Test-Path -LiteralPath $privateKey) { throw 'Private key already exists: keep it.' }
& $openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -aes-256-cbc -out $privateKey
if ($LASTEXITCODE -ne 0) { throw 'Key generation failed.' }
& $openssl pkey -in $privateKey -pubout -out "$product/ota_public.pem"
if ($LASTEXITCODE -ne 0) { throw 'Public key export failed.' }
& $pio run -e my-product -t upload
```

Run from the firmware repository root. OpenSSL prompts for a passphrase. Keep it and
protected backups of the private key outside the repository. The public key belongs
in Git. Never use the example to casually replace an already deployed product's key.

USB installs firmware.bin, including its embedded public key; there is no separate
"upload key" step and no .prkfw signature requirement on this USB path. This is the
application OTA mechanism, not ESP32 Secure Boot or a promise to restrict physical USB access.

## Further USB development uploads

Edit, build and upload using the same profile. The selected public key is embedded
again on every build. Changing its source file affects only newly installed firmware;
it does not change controllers already running another image. Preserve it unless
you deliberately intend a trust change. Normal firmware upload does not require
filesystem upload or factory reset.

## Build and sign a production OTA update

1. Update the selected product's release.json. Increase product_version as appropriate
   and always increase release_sequence for a new OTA release.
2. Change the shared platform version/build only when appropriate to the platform.
3. Build, then sign using that product's private key:

```powershell
& $pio run -e esp32-s3-devkitc-1
& $python products/prakiva_sign_release.py .pio/build/esp32-s3-devkitc-1/firmware.bin --product-dir products/aquarium --key 'C:\keys\aquarium_private.pem' --output .pio/releases/aquarium-11633/update.prkfw

# Bare-board release instead:
& $pio run -e esp32-s3-board
& $python products/prakiva_sign_release.py .pio/build/esp32-s3-board/firmware.bin --product-dir products/bare --key 'C:\keys\bare_private.pem' --output .pio/releases/bare-11633/update.prkfw
```

The signer defaults to the selected product's ota_public.pem. It checks private/public
key agreement, the built image's public key and embedded product identity, and verifies
the resulting signature. The built image is authoritative for the signed version and
sequence; editing JSON after a build does not change that image. Rebuild after changes.

The output contains firmware.bin, manifest.json and manifest.sig in one .prkfw archive.
Select .prkfw in the app. It checks package integrity and preliminary compatibility;
the running controller verifies the signed manifest using its CURRENT embedded public
key, checks product/hardware/sequence, verifies image hash and embedded identity, then
stages the image. Explicit activation/reboot and existing trial/rollback checks remain.
The private key is never sent to the app or controller.

Use a fresh output directory per release. Existing outputs are preserved unless
--force is explicitly supplied. OpenSSL is discovered on PATH or through Git for
Windows; --openssl can select another executable. Do not put passphrases on command lines.

## First OTA from the earlier identity format

The existing 244-byte firmware identity prefix and manifest_version 1 are retained.
Product version is appended to the binary identity and added to the signed manifest.
Older Prakiva firmware verifies the unchanged prefix and signature/hash, allowing the
transition update when its key, product/hardware and increasing sequence match.
After transition, Prakiva also requires product_version and verifies it against the
staged binary. Do not sign old-format images with the new signer; rebuild them first.
No hardware OTA transition was performed by these automated checks.

## Deliberate key rotation by OTA

Keep private/public key A available. Generate key pair B separately, then put public
key B in the selected product's ota_public.pem. Increase its release sequence and build.
Sign this transition image with PRIVATE KEY A, explicitly declaring both public keys:

```powershell
& $python products/prakiva_sign_release.py .pio/build/esp32-s3-devkitc-1/firmware.bin --product-dir products/aquarium --key 'C:\keys\old_private.pem' --public-key 'C:\keys\old_public.pem' --image-public-key products/aquarium/ota_public.pem --output .pio/releases/aquarium-key-transition/update.prkfw
```

Running firmware A authenticates the update with public key A. Once firmware B boots
and validates, it trusts B; future releases are signed with private key B. Retain A
for devices not upgraded and devices rolled back to firmware A. Verify a successful
trial before treating a device as migrated.

If the currently trusted private key is lost, generating another key cannot authorize
OTA on that old firmware. Recovery requires physical USB installation of an appropriate
image containing a known public key. Protect and back up private keys accordingly.
