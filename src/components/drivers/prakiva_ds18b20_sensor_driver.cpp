#include "components/core/prakiva_component_configuration.h"
#include "core/prakiva_log.h"
#include "components/drivers/prakiva_ds18b20_sensor_driver.h"
#include "core/prakiva_time.h"
#include <Arduino.h>
#include <cmath>

namespace prakiva {
namespace {
constexpr uint32_t CONVERSION_MS = 750; // DS18B20 12-bit worst-case
constexpr uint32_t SAMPLE_INTERVAL_MS = 2000;
}

bool Ds18b20SensorDriver::configurePin(int gpio) {
    if (_status != ComponentStatus::NotInitialized || gpio < 0 || gpio > 48) return false;
    _gpio = gpio;
    return true;
}

bool Ds18b20SensorDriver::begin() {
    if (_gpio < 0) { _status = ComponentStatus::Error; return false; }
    _wire = new OneWire(static_cast<uint8_t>(_gpio));
    _bus = _wire ? new DallasTemperature(_wire) : nullptr;
    if (!_bus) { _status = ComponentStatus::Error; return false; }
    _bus->begin();
    _bus->setWaitForConversion(false);
    _probePresent = _bus->getAddress(_address, 0);
    if (_probePresent) {
        _bus->setResolution(_address, 12);
        PRAKIVA_LOGD("DS18B20", "Probe discovered on GPIO%d (12-bit)", _gpio);
        startConversion(millis());
    } else {
        PRAKIVA_LOGW("DS18B20", "No probe found on GPIO%d; will retry", _gpio);
    }
    _status = ComponentStatus::Ready; // disconnected is a measurement state, not boot failure
    return true;
}

void Ds18b20SensorDriver::startConversion(uint32_t now) {
    if (!_probePresent || !_bus) return;
    _bus->requestTemperaturesByAddress(_address);
    _conversionStarted = now;
    _converting = true;
}

void Ds18b20SensorDriver::update() {
    if (_status != ComponentStatus::Ready || !_bus) return;
    const uint32_t now = millis();
    if (_converting && static_cast<uint32_t>(now - _conversionStarted) >= CONVERSION_MS) {
        const float measured = _bus->getTempC(_address);
        _converting = false;
        _hasFinished = true;
        _lastFinished = now;
        _valid = std::isfinite(measured) && measured != DEVICE_DISCONNECTED_C &&
                 measured >= -55.0f && measured <= 125.0f && measured != 85.0f;
        if (_valid) _temperature = measured;
        else { _probePresent = false; PRAKIVA_LOGW("DS18B20", "Invalid/disconnected probe reading"); }
    }
    if (!_converting && (!_hasFinished || static_cast<uint32_t>(now - _lastFinished) >= SAMPLE_INTERVAL_MS)) {
        if (!_probePresent) {
            _bus->begin();
            _probePresent = _bus->getAddress(_address, 0);
            if (_probePresent) {
                _bus->setResolution(_address, 12);
                PRAKIVA_LOGI("DS18B20", "Probe connected");
            }
        }
        if (_probePresent) startConversion(now);
        else { _valid = false; _hasFinished = true; _lastFinished = now; }
    }
}

bool Ds18b20SensorDriver::get(SensorValue &reading) {
    if (_status != ComponentStatus::Ready || !_bus) return false;
    update();
    reading = SensorValue{};
    reading.unit = "deg C";
    uint32_t epoch = 0;
    reading.timestamp = getCurrentUnixTime(epoch) ? epoch : 0;
    reading.valid = _valid;
    reading.status = _valid ? MeasurementStatus::Ok : MeasurementStatus::SensorDisconnected;
    if (_valid) {
        reading.value.numericValue = String(_temperature, 4);
        reading.value.valueType = ValueType::Float32;
    }
    return true;
}
}

namespace prakiva {
bool Ds18b20SensorDriver::configure(const ComponentConfiguration &setup) {
    int pin=-1;
    return String(setup.definition["component_type"]|"")=="sensor"&&setup.gpio("data","input",pin)&&configurePin(pin);
}
}
