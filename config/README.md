# Platform configuration

Product development and release settings live in `products/<name>/`.
Each product owns `product.json`, `release.json` and `ota_public.pem`.
The former shared public key was preserved unchanged in both supplied products.

Root `firmware_identity.json` contains the shared platform version/build/hardware family;
product versions and OTA release sequences are in each product's release.json.
Private signing keys stay outside the repository. See `products/RELEASING.md` for
first USB installation, subsequent USB/OTA updates and deliberate key rotation.
