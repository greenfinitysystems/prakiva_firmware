#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_ota_security.h"
#include "core/prakiva_ota_trust.h"
#include "core/prakiva_device.h"
#include "product/prakiva_product_specification.h"
#include <ArduinoJson.h>
#include "core/prakiva_firmware_identity.h"
#include <cstring>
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
    JsonDocument doc{psramJsonAllocator()}, spec{psramJsonAllocator()}, filter{psramJsonAllocator()};
    if (deserializeJson(doc, manifest) || !doc.is<JsonObject>()) return "OTA_INVALID_MANIFEST";
    if (!doc["manifest_version"].is<uint32_t>() || doc["manifest_version"].as<uint32_t>()!=1 || !doc["release_sequence"].is<uint32_t>() || !doc["size_bytes"].is<uint32_t>() || !doc["sha256"].is<const char*>() || !doc["firmware_version"].is<const char*>() || !doc["firmware_build"].is<const char*>() || !doc["product_version"].is<const char*>()) return "OTA_INVALID_MANIFEST";
    filter["specification"]["product_id"]=true;
    filter["specification"]["hardware_revision"]=true;
    if (deserializeJson(spec, PRAKIVA_PRODUCT_SPEC, DeserializationOption::Filter(filter))) return "OTA_PRODUCT_SPEC_FAILURE";
    for (const char *field : {"product_id", "hardware_revision"}) {
        if (!doc[field].is<const char*>() || !spec["specification"][field].is<const char*>() || doc[field].as<String>() != spec["specification"][field].as<String>()) return "OTA_INCOMPATIBLE_PRODUCT";
    }
    if (!doc["hardware_family"].is<const char*>() || doc["hardware_family"].as<String>() != getDeviceInfo().hardwareFamily) return "OTA_INCOMPATIBLE_PRODUCT";
    if (doc["release_sequence"].as<uint32_t>() <= getFirmwareIdentity().sequence) return "OTA_DOWNGRADE";
    size=doc["size_bytes"].as<uint32_t>(); sha=doc["sha256"].as<String>();
    return nullptr;
}
// Scan the authenticated image bytes, including markers crossing read boundaries.
const char *verifyStagedIdentity(const esp_partition_t *partition, size_t size, const String &manifest) {
    JsonDocument doc{psramJsonAllocator()};
    if (deserializeJson(doc, manifest)) return "OTA_INVALID_MANIFEST";
    uint8_t buffer[1024 + 15];
    size_t carry=0, offset=0, matches=0;
    FirmwareIdentity candidate{};
    // Volatile bytes prevent a second complete marker being emitted in this image.
    const volatile char *magic = getFirmwareIdentity().magic;
    while (offset < size) {
        size_t count = size-offset > 1024 ? 1024 : size-offset;
        if (esp_partition_read(partition, offset, buffer+carry, count)!=ESP_OK) return "OTA_IDENTITY_READ_FAILURE";
        size_t total=carry+count;
        for (size_t i=0; i+16<=total; ++i) {
            size_t j=0;
            while (j<16 && buffer[i+j]==static_cast<uint8_t>(magic[j])) ++j;
            if (j!=16) continue;
            if (++matches!=1) return "OTA_IDENTITY_AMBIGUOUS";
            size_t pos=offset-carry+i;
            if (size-pos<sizeof(candidate)) return "OTA_IDENTITY_INVALID";
            if (esp_partition_read(partition,pos,&candidate,sizeof(candidate))!=ESP_OK) return "OTA_IDENTITY_READ_FAILURE";
        }
        carry=total<15?total:15;
        memmove(buffer,buffer+total-carry,carry);
        offset+=count;
        delay(1); // yield during flash scan
    }
    if (!matches) return "OTA_IDENTITY_MISSING";
    const char *fields[]={candidate.product,candidate.revision,candidate.family,candidate.version,candidate.build,candidate.productVersion};
    const size_t limits[]={64,32,32,32,64,32};
    const char *keys[]={"product_id","hardware_revision","hardware_family","firmware_version","firmware_build","product_version"};
    for (size_t i=0;i<6;++i) {
        const char *end=static_cast<const char*>(memchr(fields[i],0,limits[i]));
        if (!end || end==fields[i]) return "OTA_IDENTITY_INVALID";
        for (const char *q=fields[i];q<end;++q) {
            char c=*q;
            if (!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='+'||c=='-')) return "OTA_IDENTITY_INVALID";
        }
        for (const char *q=end+1;q<fields[i]+limits[i];++q) if (*q) return "OTA_IDENTITY_INVALID";
        if (!doc[keys[i]].is<const char*>() || strcmp(fields[i],doc[keys[i]].as<const char*>())) return "OTA_IDENTITY_MISMATCH";
    }
    if (candidate.sequence!=doc["release_sequence"].as<uint32_t>()) return "OTA_IDENTITY_MISMATCH";
    return nullptr;
}
}
