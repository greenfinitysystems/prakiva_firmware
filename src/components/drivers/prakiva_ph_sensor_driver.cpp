#include "components/drivers/prakiva_ph_sensor_driver.h"
#include "components/core/prakiva_component_configuration.h"
#include "core/prakiva_time.h"
#include <algorithm>
#include <cmath>

namespace prakiva {
bool PhSensorDriver::configure(const ComponentConfiguration &setup) {
    if (!setup.gpio("data", "input", _gpio)) return false;
    JsonObjectConst settings = setup.definition["settings"];
    _calibrated = settings["calibrated"] | false;
    _mv1 = settings["buffer_1_mv"] | 0.0;
    _mv2 = settings["buffer_2_mv"] | 0.0;
    _ph1 = settings["buffer_1_ph"] | 7.0;
    _ph2 = settings["buffer_2_ph"] | 4.0;
    return !_calibrated || (std::isfinite(_mv1) && std::isfinite(_mv2) &&
        std::isfinite(_ph1) && std::isfinite(_ph2) &&
        _mv1 > 10 && _mv1 < 3000 && _mv2 > 10 && _mv2 < 3000 &&
        std::abs(_mv2 - _mv1) >= 20 && _ph1 >= 0 && _ph1 <= 14 &&
        _ph2 >= 0 && _ph2 <= 14 && _ph1 != _ph2);
}
bool PhSensorDriver::begin() {
    if (_gpio < 0) return false;
    pinMode(_gpio, INPUT);
    // Arduino 3 creates the ADC bus on its first read; per-pin attenuation
    // cannot be configured before that registration exists.
    (void)analogReadMilliVolts(_gpio);
    analogSetPinAttenuation(_gpio, ADC_11db);
    _status = ComponentStatus::Ready;
    return true;
}
bool PhSensorDriver::get(SensorValue &reading) {
    reading = SensorValue{};
    reading.unit = "pH";
    uint32_t now = 0;
    reading.timestamp = getCurrentUnixTime(now) ? now : 0;
    if (_status != ComponentStatus::Ready) return false;
    if (!_calibrated) return true;

    // One bounded burst per acquisition; discard two extremes at either end.
    // No delays, background polling, heap allocation or random fallback.
    uint32_t samples[12];
    for (auto &sample : samples) sample = analogReadMilliVolts(_gpio);
    std::sort(samples, samples + 12);
    if (samples[2] <= 10 || samples[9] >= 3000) {
        reading.status = MeasurementStatus::OutOfRange;
        return true;
    }
    double mv = 0;
    for (unsigned i = 2; i < 10; ++i) mv += samples[i];
    mv /= 8;
    const double ph = _ph1 + (mv - _mv1) * (_ph2 - _ph1) / (_mv2 - _mv1);
    if (!std::isfinite(ph) || ph < 0 || ph > 14) {
        reading.status = MeasurementStatus::OutOfRange;
        return true;
    }
    char value[32];
    snprintf(value, sizeof(value), "%.6f", ph);
    reading.value.numericValue = value;
    reading.value.valueType = ValueType::Float64;
    reading.valid = true;
    reading.status = MeasurementStatus::Ok;
    return true;
}
}
