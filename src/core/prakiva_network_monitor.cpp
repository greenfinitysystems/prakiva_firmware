#include "core/prakiva_log.h"
#include "core/prakiva_cycle_settings.h"
#include "core/prakiva_network_monitor.h"
#include "core/prakiva_wifi.h"
#include "core/prakiva_alerts.h"
#include <WiFi.h>
#include <Preferences.h>
#include <ping/ping_sock.h>
#include <lwip/inet.h>

namespace prakiva {
namespace {
constexpr char NAMESPACE[] = "prakiva_monitor";
bool enabled = false;
bool useGateway = true;
String address;
uint32_t intervalCycles = 10;
uint32_t intervalMs = 10000;
uint32_t nextCheck = 0;
uint8_t failures = 0;
bool alarmActive = false;
bool inFlight = false;
volatile bool completed = false;
volatile bool pingSucceeded = false;
esp_ping_handle_t session = nullptr;
String lastTarget;

void onSuccess(esp_ping_handle_t, void*) { pingSucceeded = true; }
void onTimeout(esp_ping_handle_t, void*) { /* onEnd handles the result */ }
void onEnd(esp_ping_handle_t, void*) { completed = true; }

void recordResult(bool success, const String &target) {
    if (success) {
        failures = 0;
        if (alarmActive) {
            alarmActive = false;
            queueAlert("NETWORK_MONITOR_RECOVERED", target, "Connectivity monitor recovered");
            PRAKIVA_LOGI("NETWORK", "Recovered: %s", target.c_str());
        }
    } else {
        if (failures < 3) ++failures;
        if (failures == 3 && !alarmActive) {
            alarmActive = true;
            queueAlert("NETWORK_MONITOR_FAILED", target, "Three consecutive connectivity checks failed");
            PRAKIVA_LOGW("NETWORK", "Unreachable: %s", target.c_str());
        }
    }
}
void discardSession() {
    if (session) { esp_ping_delete_session(session); session = nullptr; }
    inFlight = false;
    completed = false;
    pingSucceeded = false;
}
void resetRuntime() {
    discardSession();
    failures = 0;
    alarmActive = false;
    nextCheck = millis() + intervalMs;
}
}
void beginNetworkMonitor() {
    Preferences p;
    if (p.begin(NAMESPACE, true)) {
        enabled = p.getBool("enabled", false);
        useGateway = p.getBool("gateway", true);
        address = p.getString("address", "");
        const uint32_t legacySeconds = p.getUInt("interval", 10);
        const uint32_t cycleSeconds = controllerCycleSeconds();
        intervalCycles = p.isKey("cycles") ? p.getUInt("cycles", 10) :
                         (legacySeconds + cycleSeconds - 1) / cycleSeconds;
        intervalMs = intervalCycles * cycleSeconds * 1000UL;
        p.end();
    }
    if (intervalCycles < 1 || intervalCycles > 3600) intervalCycles = 10;
    intervalMs = intervalCycles * controllerCycleSeconds() * 1000UL;
    nextCheck = millis() + intervalMs;
}
bool configureNetworkMonitor(bool newEnabled, bool newGateway, const String &newAddress, uint32_t cycles, String &error) {
    if (cycles < 1 || cycles > 3600) { error = "interval_cycles must be between 1 and 3600"; return false; }
    IPAddress parsed;
    if (!newGateway && !parsed.fromString(newAddress)) { error = "monitor_address must be an IPv4 address"; return false; }
    Preferences p;
    if (!p.begin(NAMESPACE, false)) { error = "Cannot open network monitor settings"; return false; }
    bool ok = p.putBool("enabled", newEnabled) == 1;
    ok = (p.putBool("gateway", newGateway) == 1) && ok;
    ok = (p.putString("address", newAddress) == newAddress.length()) && ok;
    ok = (p.putUInt("cycles", cycles) == 4) && ok;
    p.end();
    if (!ok) { error = "Could not persist network monitor settings"; return false; }
    enabled = newEnabled;
    useGateway = newGateway;
    address = newAddress;
    intervalCycles = cycles;
    intervalMs = cycles * controllerCycleSeconds() * 1000UL;
    resetRuntime();
    return true;
}
void updateNetworkMonitor() {
    // Apply a changed logical cycle without blocking the responsive main loop.
    const uint32_t requiredInterval = intervalCycles * controllerCycleSeconds() * 1000UL;
    if (intervalMs != requiredInterval) {
        intervalMs = requiredInterval;
        nextCheck = millis() + intervalMs;
    }
    // AP/recovery mode never performs connectivity probes.
    if (!enabled || String(wifiModeName()) != "STA" || WiFi.getMode() != WIFI_STA) return;
    if (inFlight && completed) {
        const bool success = pingSucceeded;
        discardSession();
        recordResult(success, lastTarget);
    }
    if (inFlight || (int32_t)(millis() - nextCheck) < 0) return;
    nextCheck = millis() + intervalMs;
    IPAddress target = useGateway ? WiFi.gatewayIP() : IPAddress();
    if (!useGateway) target.fromString(address);
    lastTarget = target.toString();
    if (WiFi.status() != WL_CONNECTED || target == IPAddress(0,0,0,0)) {
        recordResult(false, lastTarget);
        return;
    }
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.count = 1;
    cfg.interval_ms = 1000;
    cfg.timeout_ms = 1000;
    cfg.target_addr.type = IPADDR_TYPE_V4;
    cfg.target_addr.u_addr.ip4.addr = static_cast<uint32_t>(target);
    esp_ping_callbacks_t callbacks = {};
    callbacks.on_ping_success = onSuccess;
    callbacks.on_ping_timeout = onTimeout;
    callbacks.on_ping_end = onEnd;
    completed = false;
    pingSucceeded = false;
    if (esp_ping_new_session(&cfg, &callbacks, &session) != ESP_OK || !session) {
        recordResult(false, lastTarget);
        return;
    }
    inFlight = true;
    if (esp_ping_start(session) != ESP_OK) {
        discardSession();
        recordResult(false, lastTarget);
    }
}
void addNetworkMonitorStatus(JsonObject data) {
    data["enabled"] = enabled;
    data["target_mode"] = useGateway ? "gateway" : "custom";
    data["monitor_address"] = address;
    data["interval_cycles"] = intervalCycles;
    data["interval_seconds"] = intervalMs / 1000;
    data["controller_cycle_seconds"] = controllerCycleSeconds();
    data["failure_threshold"] = 3;
    data["consecutive_failures"] = failures;
    data["alert_active"] = alarmActive;
    data["effective_target"] = useGateway ? WiFi.gatewayIP().toString() : address;
    data["monitoring_active"] = enabled && String(wifiModeName()) == "STA" && WiFi.getMode() == WIFI_STA;
}
}
