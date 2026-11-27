#include "core/prakiva_ota_security.h"
#include "core/prakiva_ota_trust.h"
#include "core/prakiva_device.h"
#include "product/prakiva_product_specification.h"
#include <ArduinoJson.h>
#include <mbedtls/pk.h>
#include <mbedtls/md.h>
namespace prakiva {
namespace {
int nibble(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    return -1;
}
}
const char *verifyOtaManifest(const String &manifest, const String &sig, size_t &size, String &sha) {
    if (!manifest.length() || manifest.length()>2048 || !sig.length() || sig.length()>144 || sig.length()%2) return "OTA_INVALID_MANIFEST";
    unsigned char signature[72], hash[32];
    for (size_t i=0;i<sig.length()/2;++i) {
        int a=nibble(sig[2*i]), b=nibble(sig[2*i+1]);
        if (a<0 || b<0) return "OTA_INVALID_SIGNATURE";
        signature[i]=static_cast<unsigned char>((a<<4)|b);
    }
    if (mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), reinterpret_cast<const unsigned char*>(manifest.c_str()), manifest.length(), hash)) return "OTA_HASH_FAILURE";
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    int rc=mbedtls_pk_parse_public_key(&key, reinterpret_cast<const unsigned char*>(OTA_PUBLIC_KEY), sizeof(OTA_PUBLIC_KEY));
    if (!rc && !mbedtls_pk_can_do(&key, MBEDTLS_PK_ECDSA)) rc=-1;
    if (!rc) rc=mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, sizeof(hash), signature, sig.length()/2);
    mbedtls_pk_free(&key);
    if (rc) return "OTA_INVALID_SIGNATURE";
    JsonDocument doc, spec, filter;
    if (deserializeJson(doc, manifest) || !doc.is<JsonObject>()) return "OTA_INVALID_MANIFEST";
    if (!doc["manifest_version"].is<uint32_t>() || doc["manifest_version"].as<uint32_t>()!=1 || !doc["release_sequence"].is<uint32_t>() || !doc["size_bytes"].is<uint32_t>() || !doc["sha256"].is<const char*>() || !doc["firmware_version"].is<const char*>() || !doc["firmware_build"].is<const char*>()) return "OTA_INVALID_MANIFEST";
    filter["specification"]["product_id"]=true;
    filter["specification"]["hardware_revision"]=true;
    if (deserializeJson(spec, PRAKIVA_AQUARIUM_PRODUCT_SPEC, DeserializationOption::Filter(filter))) return "OTA_PRODUCT_SPEC_FAILURE";
    for (const char *field : {"product_id", "hardware_revision"}) {
        if (!doc[field].is<const char*>() || !spec["specification"][field].is<const char*>() || doc[field].as<String>() != spec["specification"][field].as<String>()) return "OTA_INCOMPATIBLE_PRODUCT";
    }
    if (!doc["hardware_family"].is<const char*>() || doc["hardware_family"].as<String>() != getDeviceInfo().hardwareFamily) return "OTA_INCOMPATIBLE_PRODUCT";
    if (doc["release_sequence"].as<uint32_t>() <= OTA_RELEASE_SEQUENCE) return "OTA_DOWNGRADE";
    size=doc["size_bytes"].as<uint32_t>(); sha=doc["sha256"].as<String>();
    return nullptr;
}
}
