#include "core/prakiva_ota.h"
#include "core/prakiva_ota_security.h"
#include "core/prakiva_device.h"
#include "product/prakiva_product_specification.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <sdkconfig.h>
#include <mbedtls/md.h>
#include "core/prakiva_config.h"

namespace prakiva
{
    namespace
    {
        enum class Stage { Idle, Receiving, Staged, Failed };
        Stage stage = Stage::Idle;
        esp_ota_handle_t handle = 0;
        bool opened = false;
        String owner, expectedHash;
        size_t expected = 0, received = 0;
        uint32_t lastActivity = 0;
        mbedtls_md_context_t digest;
        bool digestOpen = false;
        const char *lastError = "";
        void cleanup(Stage next, const char *error) {
            if (opened) esp_ota_abort(handle);
            opened = false;
            if (digestOpen) mbedtls_md_free(&digest);
            digestOpen = false;
            stage = next; lastError = error;
            owner = "";
        }
        bool authorized(const String &token) {
            return isOwnerSessionValid(token) && token == owner;
        }
        const char *fail(const char *error) { cleanup(Stage::Failed, error); return error; }
        const char *stageName() {
            switch(stage) {
                case Stage::Receiving: return "RECEIVING";
                case Stage::Staged: return "IMAGE_STAGED";
                case Stage::Failed: return "FAILED";
                default: return "IDLE";
            }
        }
        void describePartition(JsonObject parent, const char *key, const esp_partition_t *partition)
        {
            if (!partition) { parent[key] = nullptr; return; }
            JsonObject out = parent[key].to<JsonObject>();
            out["label"] = partition->label;
            out["address"] = partition->address;
            out["size_bytes"] = partition->size;
            out["subtype"] = static_cast<unsigned>(partition->subtype);
        }
    }

    void pollOta() {
        if (stage == Stage::Receiving && (!isOwnerSessionValid(owner) ||
            uint32_t(millis() - lastActivity) >= 60000)) fail("OTA_EXPIRED");
    }
    const char *beginOta(const String &token, const String &manifest, const String &signature) {
        pollOta();
        if (!isOwnerSessionValid(token)) return "UNAUTHENTICATED";
        if (stage == Stage::Receiving) return "OTA_BUSY";
        size_t size=0; String sha;
        if (const char *error=verifyOtaManifest(manifest, signature, size, sha)) return error;
        const auto *running = esp_ota_get_running_partition();
        const auto *next = esp_ota_get_next_update_partition(nullptr);
        if (!running || !next || running->address == next->address) return "OTA_NO_PARTITION";
        if (!size || size > next->size || sha.length() != 64) return "INVALID_REQUEST";
        for (size_t i=0; i<64; ++i) {
            char c=sha[i]; if (!((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) return "INVALID_REQUEST";
        }
        expected=size; received=0; expectedHash=sha; expectedHash.toLowerCase(); owner=token;
        mbedtls_md_init(&digest); digestOpen=true;
        if (mbedtls_md_setup(&digest, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) || mbedtls_md_starts(&digest)) return fail("OTA_HASH_FAILURE");
        if (esp_ota_begin(next, size, &handle) != ESP_OK) return fail("OTA_BEGIN_FAILURE");
        opened=true; stage=Stage::Receiving; lastActivity=millis(); lastError="";
        return nullptr;
    }
    const char *writeOtaChunk(const String &token, size_t offset, const uint8_t *bytes, size_t size) {
        pollOta();
        if (!authorized(token)) return "UNAUTHENTICATED";
        if (stage != Stage::Receiving) return "OTA_NOT_RECEIVING";
        if (offset != received || !size || size > OTA_CHUNK_MAX || size > expected-received) return "OTA_INVALID_CHUNK";
        if (esp_ota_write(handle, bytes, size) != ESP_OK) return fail("OTA_WRITE_FAILURE");
        if (mbedtls_md_update(&digest, bytes, size)) return fail("OTA_HASH_FAILURE");
        received += size; lastActivity=millis(); return nullptr;
    }
    const char *finishOta(const String &token) {
        pollOta();
        if (!authorized(token)) return "UNAUTHENTICATED";
        if (stage != Stage::Receiving || received != expected) return "OTA_INCOMPLETE";
        unsigned char hash[32]; char hex[65];
        if (mbedtls_md_finish(&digest, hash)) return fail("OTA_HASH_FAILURE");
        for (size_t i=0;i<32;++i) snprintf(hex+2*i,3,"%02x",static_cast<unsigned>(hash[i]));
        if (expectedHash != hex) return fail("OTA_HASH_MISMATCH");
        esp_err_t result=esp_ota_end(handle); opened=false;
        if (result != ESP_OK) return fail("OTA_IMAGE_INVALID");
        cleanup(Stage::Staged, ""); return nullptr;
    }
    const char *abortOta(const String &token) {
        if (!isOwnerSessionValid(token)) return "UNAUTHENTICATED";
        if (stage == Stage::Receiving && !authorized(token)) return "UNAUTHENTICATED";
        cleanup(Stage::Idle, ""); expected=received=0; return nullptr;
    }
    void appendOtaStatus(JsonObject data)
    {
        const auto *running = esp_ota_get_running_partition();
        const auto *boot = esp_ota_get_boot_partition();
        const auto *next = esp_ota_get_next_update_partition(nullptr);
        const bool available = running && next && running->address != next->address;
        data["firmware_version"] = getDeviceInfo().firmwareVersion;
        data["firmware_build"] = getDeviceInfo().firmwareBuild;
        data["hardware_family"] = getDeviceInfo().hardwareFamily;
        JsonDocument spec;
        JsonDocument filter;
        filter["specification"]["product_id"] = true;
        filter["specification"]["hardware_revision"] = true;
        DeserializationError error = deserializeJson(spec, PRAKIVA_AQUARIUM_PRODUCT_SPEC,
            DeserializationOption::Filter(filter));
        if (!error) {
            data["product_id"] = spec["specification"]["product_id"].as<String>();
            data["hardware_revision"] = spec["specification"]["hardware_revision"].as<String>();
        }
        data["ota_partition_available"] = available;
        data["upgrade_enabled"] = false;
        data["signed_manifest_required"] = true;
        data["release_sequence"] = OTA_RELEASE_SEQUENCE;
        data["staging_enabled"] = available;
        data["transfer_state"] = stageName();
        data["expected_bytes"] = expected;
        data["received_bytes"] = received;
        data["max_chunk_bytes"] = OTA_CHUNK_MAX;
        data["last_error"] = lastError;
        data["max_image_bytes"] = available ? next->size : 0;
        describePartition(data, "running_partition", running);
        describePartition(data, "boot_partition", boot);
        describePartition(data, "update_partition", next);
#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
        data["rollback_config_enabled"] = true;
#else
        data["rollback_config_enabled"] = false;
#endif
        // The application SDK configuration is not proof of the flashed bootloader.
        data["bootloader_rollback_verified"] = false;
        esp_ota_img_states_t state;
        const esp_err_t result = running ? esp_ota_get_state_partition(running, &state) : ESP_ERR_INVALID_ARG;
        data["running_image_state_result"] = static_cast<int>(result);
        if (result == ESP_OK) data["running_image_state"] = static_cast<unsigned>(state);
        else data["running_image_state"] = nullptr;
    }

    void logOtaStatus()
    {
        JsonDocument status;
        appendOtaStatus(status.to<JsonObject>());
        Serial.print("[OTA] ");
        serializeJson(status, Serial);
        Serial.println();
    }
}
