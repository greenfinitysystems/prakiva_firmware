#include "core/prakiva_log.h"
#include "scripting/prakiva_procedures.h"
#include "core/prakiva_psram_allocator.h"
#include <atomic>
#include "core/prakiva_ota.h"
#include "core/prakiva_ota_security.h"
#include "core/prakiva_device.h"
#include "core/prakiva_firmware_identity.h"
#include "product/prakiva_product_specification.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <esp_partition.h>
#include <sdkconfig.h>
#include <mbedtls/md.h>
#include "core/prakiva_config.h"
#include "core/prakiva_reboot.h"

extern "C" bool verifyRollbackLater() {
    return true;
}

namespace prakiva
{
    namespace
    {
        enum class Stage { Idle, Receiving, Staged, Failed };
        Stage stage = Stage::Idle;
        const esp_partition_t *stagedPartition = nullptr;
        String stagedOwner;
        std::atomic<bool> activationPending{false};
        std::atomic<bool> trial{false};
        bool startupHealthy = false;
        uint32_t healthStart = 0;
        constexpr uint32_t TRIAL_DEADLINE_MS = 120000;
        esp_timer_handle_t trialDeadline = nullptr;
        void trialDeadlineExpired(void *) {
            // Do not depend on the Arduino loop, logging or storage locks.
            // A pending image is rolled back by the bootloader on restart.
            esp_restart();
        }
        bool armTrialDeadline() {
            esp_timer_create_args_t args = {};
            args.callback = trialDeadlineExpired;
            args.dispatch_method = ESP_TIMER_TASK;
            args.name = "ota_trial";
            if (esp_timer_create(&args, &trialDeadline) != ESP_OK) return false;
            if (esp_timer_start_once(trialDeadline, uint64_t(TRIAL_DEADLINE_MS) * 1000) == ESP_OK) return true;
            esp_timer_delete(trialDeadline);
            trialDeadline = nullptr;
            return false;
        }
        void disarmTrialDeadline() {
            if (!trialDeadline) return;
            esp_timer_stop(trialDeadline);
            esp_timer_delete(trialDeadline);
            trialDeadline = nullptr;
        }
        const char *healthState = "NOT_PENDING";
#if defined(PRAKIVA_OTA_ENABLED) && PRAKIVA_OTA_ENABLED && defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
        constexpr bool productionEnabled = true;
#else
        constexpr bool productionEnabled = false;
#endif
        esp_ota_handle_t handle = 0;
        bool opened = false;
        String owner, expectedHash, verifiedManifest;
        size_t expected = 0, received = 0;
        uint32_t lastActivity = 0;
        constexpr uint32_t RECEIVE_TIMEOUT_MS = 60000;
        constexpr uint32_t STAGED_TIMEOUT_MS = 300000;
        bool otaAvailable() {
            const auto *running = esp_ota_get_running_partition();
            const auto *next = esp_ota_get_next_update_partition(nullptr);
            return productionEnabled && running && next && running->address != next->address;
        }
        mbedtls_md_context_t digest;
        bool digestOpen = false;
        const char *lastError = "";
        void cleanup(Stage next, const char *error) {
            if (opened) esp_ota_abort(handle);
            opened = false;
            if (digestOpen) mbedtls_md_free(&digest);
            digestOpen = false;
            stage = next; lastError = error;
            owner = ""; verifiedManifest = "";
            if (next != Stage::Staged) { stagedPartition = nullptr; stagedOwner = ""; }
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

    bool otaActivationPending() { return activationPending; }
    bool otaTrialPending() { return trial; }
    OtaInterlockPhase otaInterlockPhase() {
        pollOta();
        if (activationPending || trial) return OtaInterlockPhase::ActivationOrTrial;
        if (stage == Stage::Receiving || stage == Stage::Staged) return OtaInterlockPhase::Transfer;
        return OtaInterlockPhase::Normal;
    }
    void beginOtaHealth() {
        esp_ota_img_states_t state;
        const auto *running = esp_ota_get_running_partition();
        trial = running && esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
        if (trial) {
            healthState = "PENDING_STARTUP";
            if (!armTrialDeadline()) {
                PRAKIVA_LOGE("OTA", "Trial watchdog arm failed; restarting");
                esp_restart();
            }
            PRAKIVA_LOGI("OTA", "Trial boot: pending verification");
            PRAKIVA_LOGI("OTA", "Trial watchdog armed: %lu ms", (unsigned long)TRIAL_DEADLINE_MS);
#if defined(PRAKIVA_OTA_TEST_HANG_STARTUP) && PRAKIVA_OTA_TEST_HANG_STARTUP
            PRAKIVA_LOGI("OTA", "TEST: startup stalled");
            for (;;) delay(1000);
#endif
        }
    }
    void completeOtaStartup(bool healthy) {
        if (!trial) return;
#if defined(PRAKIVA_OTA_TEST_FAIL_HEALTH) && PRAKIVA_OTA_TEST_FAIL_HEALTH
        healthy = false;
#endif
        if (!healthy) {
            healthState = "ROLLBACK_REQUESTED";
            PRAKIVA_LOGE("OTA", "Startup health failed; requesting rollback"); Serial.flush();
            esp_err_t result = esp_ota_mark_app_invalid_rollback_and_reboot();
            PRAKIVA_LOGE("OTA", "Rollback returned: %d", (int)result);
            healthState = "ROLLBACK_FAILED";
            return;
        }
        startupHealthy = true; healthStart = millis(); healthState = "OBSERVING";
#if defined(PRAKIVA_OTA_TEST_HANG_OBSERVATION) && PRAKIVA_OTA_TEST_HANG_OBSERVATION
        PRAKIVA_LOGI("OTA", "TEST: observation stalled");
        for (;;) delay(1000);
#endif
    }
    void pollOtaHealth() {
        if (!trial || !startupHealthy || uint32_t(millis()-healthStart)<30000) return;
        startupHealthy = false;
        esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
        if (result == ESP_OK) {
            disarmTrialDeadline();
            trial = false; healthState = "VALID";
            PRAKIVA_LOGI("OTA", "Trial watchdog disarmed");
            PRAKIVA_LOGI("OTA", "Trial accepted");
        }
        else { healthState = "VALIDATION_FAILED"; PRAKIVA_LOGE("OTA", "Validation failed: %d", (int)result); }
    }
    const char *commitOta(const String &token) {
        pollOta();
        if (!isOwnerSessionValid(token)) return "UNAUTHENTICATED";
        if (!otaAvailable()) return "OTA_ACTIVATION_DISABLED";
        if (activationPending || trial || controllerRebootPending()) return "OTA_BUSY";
        if (stage != Stage::Staged || !stagedPartition) return "OTA_NOT_STAGED";
        if (token != stagedOwner) return "UNAUTHENTICATED";
        if (esp_ota_set_boot_partition(stagedPartition) != ESP_OK) return "OTA_BOOT_PARTITION_FAILURE";
        activationPending = true;
        scheduleControllerReboot();
        return nullptr;
    }
    void pollOta() {
        if (activationPending || trial) return;
        const bool receivingExpired = stage == Stage::Receiving &&
            (!isOwnerSessionValid(owner) || uint32_t(millis() - lastActivity) >= RECEIVE_TIMEOUT_MS);
        const bool stagedExpired = stage == Stage::Staged &&
            (!isOwnerSessionValid(stagedOwner) || uint32_t(millis() - lastActivity) >= STAGED_TIMEOUT_MS);
        if (receivingExpired || stagedExpired) {
            cleanup(Stage::Idle, "OTA_EXPIRED");
            expected = received = 0;
            PRAKIVA_LOGW("OTA", "Transaction expired");
        }
    }
    const char *beginOta(const String &token, const String &manifest, const String &signature) {
        pollOta();
        if (!isOwnerSessionValid(token)) return "UNAUTHENTICATED";
        if (proceduresBusy()) return "PROCEDURE_BUSY";
        if (!productionEnabled) return "OTA_DISABLED";
        if (stage == Stage::Receiving || stage == Stage::Staged || activationPending || trial || controllerRebootPending()) return "OTA_BUSY";
        size_t size=0; String sha;
        if (const char *error=verifyOtaManifest(manifest, signature, size, sha)) return error;
        const auto *running = esp_ota_get_running_partition();
        const auto *next = esp_ota_get_next_update_partition(nullptr);
        if (!running || !next || running->address == next->address) return "OTA_NO_PARTITION";
        if (!size || size > next->size || sha.length() != 64) return "INVALID_REQUEST";
        for (size_t i=0; i<64; ++i) {
            char c=sha[i]; if (!((c>='0' && c<='9') || (c>='a' && c<='f') || (c>='A' && c<='F'))) return "INVALID_REQUEST";
        }
        stagedPartition = nullptr; stagedOwner = "";
        verifiedManifest=manifest; expected=size; received=0; expectedHash=sha; expectedHash.toLowerCase(); owner=token;
        mbedtls_md_init(&digest); digestOpen=true;
        if (mbedtls_md_setup(&digest, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) || mbedtls_md_starts(&digest)) return fail("OTA_HASH_FAILURE");
        if (esp_ota_begin(next, size, &handle) != ESP_OK) return fail("OTA_BEGIN_FAILURE");
        stagedPartition=next;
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
        if (const char *error=verifyStagedIdentity(stagedPartition, expected, verifiedManifest)) return fail(error);
        PRAKIVA_LOGI("OTA", "Staged firmware identity verified");
        stagedOwner=token; lastActivity=millis();
        cleanup(Stage::Staged, ""); return nullptr;
    }
    const char *abortOta(const String &token) {
        if (!isOwnerSessionValid(token)) return "UNAUTHENTICATED";
        if (activationPending || trial) return "OTA_BUSY";
        pollOta();
        if (stage == Stage::Receiving && !authorized(token)) return "UNAUTHENTICATED";
        if (stage == Stage::Staged && token != stagedOwner) return "UNAUTHENTICATED";
        stagedPartition=nullptr; stagedOwner="";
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
        JsonDocument spec{psramJsonAllocator()};
        JsonDocument filter{psramJsonAllocator()};
        filter["specification"]["product_id"] = true;
        filter["specification"]["hardware_revision"] = true;
        DeserializationError error = deserializeJson(spec, PRAKIVA_PRODUCT_SPEC,
            DeserializationOption::Filter(filter));
        if (!error) {
            data["product_id"] = spec["specification"]["product_id"].as<String>();
            data["hardware_revision"] = spec["specification"]["hardware_revision"].as<String>();
        }
        data["ota_partition_available"] = available;
        data["upgrade_enabled"] = productionEnabled && available;
        data["bench_activation_enabled"] = false;
        data["activation_pending"] = activationPending.load();
        const auto phase = otaInterlockPhase();
        data["administrative_operations_blocked"] = phase != OtaInterlockPhase::Normal;
        data["external_actuator_operations_blocked"] = phase == OtaInterlockPhase::ActivationOrTrial;
        data["health_state"] = healthState;
        data["trial_watchdog_armed"] = trialDeadline != nullptr;
        data["trial_watchdog_timeout_ms"] = TRIAL_DEADLINE_MS;
        data["signed_manifest_required"] = true;
        data["release_sequence"] = getFirmwareIdentity().sequence;
        data["product_version"] = getFirmwareIdentity().productVersion;
        data["staging_enabled"] = productionEnabled && available;
        data["receive_timeout_ms"] = RECEIVE_TIMEOUT_MS;
        data["staged_timeout_ms"] = STAGED_TIMEOUT_MS;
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
        data["bootloader_rollback_verified"] = nullptr; // Unknown for this installed bootloader.
        esp_ota_img_states_t state;
        const esp_err_t result = running ? esp_ota_get_state_partition(running, &state) : ESP_ERR_INVALID_ARG;
        data["running_image_state_result"] = static_cast<int>(result);
        if (result == ESP_OK) data["running_image_state"] = static_cast<unsigned>(state);
        else data["running_image_state"] = nullptr;
    }

    void logOtaStatus()
    {
        const auto &identity=getDeviceInfo();
        PRAKIVA_LOGI("BOOT", "Firmware %s (%s); hardware=%s",identity.firmwareVersion,identity.firmwareBuild,identity.hardwareFamily);
        PRAKIVA_LOGD("OTA", "enabled=%d health=%s trial_watchdog=%d",productionEnabled,healthState,trialDeadline!=nullptr);
    }
}
