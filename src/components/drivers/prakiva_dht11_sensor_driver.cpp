#include "components/drivers/prakiva_dht11_sensor_driver.h"
#include "core/prakiva_time.h"
#include <Arduino.h>
#include <DHT.h>
#include <cmath>

namespace prakiva {
namespace {
constexpr uint32_t SAMPLE_INTERVAL_MS = 2200;
DHT *sensor = nullptr;
int activePin = -1;
uint32_t lastAttemptMs = 0;
bool attempted = false;
bool valid = false;
float temperature = NAN;
float humidity = NAN;

void acquireIfDue() {
    const uint32_t now = millis();
    if (attempted && static_cast<uint32_t>(now - lastAttemptMs) < SAMPLE_INTERVAL_MS)
        return;
    attempted = true;
    lastAttemptMs = now;
    // Adafruit DHT caches consecutive reads; read both channels in one sampling cycle.
    const float h = sensor->readHumidity();
    const float t = sensor->readTemperature();
    valid = std::isfinite(h) && std::isfinite(t) &&
            h >= 0.0f && h <= 100.0f && t >= 0.0f && t <= 50.0f;
    if (valid) { humidity = h; temperature = t; }
    else Serial.println("[DHT11] Invalid reading or sensor disconnected");
}
} // namespace

bool Dht11SensorDriver::configurePin(int gpio) {
    if (_status != ComponentStatus::NotInitialized || gpio < 0 || gpio > 48)
        return false;
    _gpio = gpio;
    return true;
}

bool Dht11SensorDriver::begin() {
    if (_gpio < 0 || (activePin >= 0 && activePin != _gpio)) {
        _status = ComponentStatus::Error;
        return false;
    }
    if (!sensor) {
        sensor = new DHT(static_cast<uint8_t>(_gpio), DHT11);
        if (!sensor) { _status = ComponentStatus::Error; return false; }
        sensor->begin();
        activePin = _gpio;
        Serial.printf("[DHT11] Initialized on GPIO%d\n", _gpio);
    }
    _status = ComponentStatus::Ready;
    return true;
}

bool Dht11SensorDriver::get(SensorValue &reading) {
    if (_status != ComponentStatus::Ready || !sensor) return false;
    acquireIfDue();
    reading = SensorValue{};
    reading.unit = _humidity ? "%" : "°C";
    uint32_t epoch = 0;
    reading.timestamp = getCurrentUnixTime(epoch) ? epoch : 0;
    reading.valid = valid;
    reading.status = valid ? MeasurementStatus::Ok : MeasurementStatus::Error;
    if (valid) {
        reading.value.numericValue = String(_humidity ? humidity : temperature, 1);
        reading.value.valueType = ValueType::Float32;
    }
    return true;
}
}
