#include "components/core/prakiva_component_configuration.h"
#include "core/prakiva_log.h"
#include "components/drivers/prakiva_dht11_sensor_driver.h"
#include "prakiva_dht11_reader.h"
#include "core/prakiva_time.h"
#include <Arduino.h>
#include <esp_timer.h>
#include <cmath>
#include <cstring>

namespace prakiva {
namespace {
constexpr uint32_t SAMPLE_INTERVAL_MS = 2200;
int activePin = -1;
uint32_t lastAttemptMs = 0;
bool attempted = false;
bool valid = false;
float temperature = NAN;
float humidity = NAN;
Dht11FrameStatus lastFrame;
bool failureReported=false;
uint32_t lastFailureLogMs=0;
const char *lastFailureReason="none";

struct DhtInput {
    uint32_t micros() const {return uint32_t(esp_timer_get_time());}
    bool high() const {return digitalRead(activePin)==HIGH;}
};
class CaptureInterruptLock {
public:
    CaptureInterruptLock(){noInterrupts();}
    ~CaptureInterruptLock(){interrupts();}
    CaptureInterruptLock(const CaptureInterruptLock &)=delete;
    CaptureInterruptLock &operator=(const CaptureInterruptLock &)=delete;
};
bool acquireFrame(uint8_t (&bytes)[5]) {
    pinMode(activePin,OUTPUT);digitalWrite(activePin,LOW);
    delay(20); // Start signal yields with interrupts enabled.
    pinMode(activePin,INPUT_PULLUP);
    CaptureInterruptLock capture;
    delayMicroseconds(55);
    DhtInput input;
    return readDht11Frame(input,bytes,lastFrame);
}

void acquireIfDue() {
    const uint32_t now = millis();
    if (attempted && static_cast<uint32_t>(now - lastAttemptMs) < SAMPLE_INTERVAL_MS)
        return;
    attempted = true;
    lastAttemptMs = now;
    // One bounded transaction supplies both logical channels. A malformed pulse
    // aborts immediately, restores interrupts and leaves the shared sample invalid.
    uint8_t bytes[5];
    const bool received=acquireFrame(bytes);
    const float h=received?bytes[0]+bytes[1]*0.1f:NAN;
    const float t=received?bytes[2]+(bytes[3]&0x0f)*0.1f:NAN;
    valid = received && !(bytes[3]&0x80) && std::isfinite(h) && std::isfinite(t) &&
            h >= 0.0f && h <= 100.0f && t >= 0.0f && t <= 50.0f;
    if (valid) {
        humidity = h; temperature = t;
        if(failureReported)PRAKIVA_LOGI("DHT11", "GPIO%d reading recovered",activePin);
        failureReported=false;
    } else {
        const char *reason=received?"out_of_range":lastFrame.reason;
        if(!failureReported||strcmp(reason,lastFailureReason)||uint32_t(now-lastFailureLogMs)>=30000) {
            PRAKIVA_LOGW("DHT11", "GPIO%d invalid: %s; pulse=%u capture_us=%lu (pulse 0/1=response, 2-81=data)",activePin,reason,lastFrame.pulse,(unsigned long)lastFrame.elapsedUs);
            lastFailureLogMs=now;lastFailureReason=reason;
        }
        failureReported=true;
    }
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
    if (activePin < 0) {
        activePin = _gpio;
        pinMode(activePin,INPUT_PULLUP);
        PRAKIVA_LOGD("DHT11", "Initialized on GPIO%d", _gpio);
    }
    _status = ComponentStatus::Ready;
    return true;
}

bool Dht11SensorDriver::get(SensorValue &reading) {
    if (_status != ComponentStatus::Ready || activePin != _gpio) return false;
    acquireIfDue();
    reading = SensorValue{};
    reading.unit = _humidity ? "%" : "deg C";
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

namespace prakiva {
bool Dht11SensorDriver::configure(const ComponentConfiguration &setup) {
    int pin=-1;
    // One physical acquisition cache serves both logical channels. Never share
    // its wire with another protocol or configure the channels on different pins.
    const String own=setup.definition["resources"]["data"]|"";
    for(JsonObjectConst peer:setup.components) {
        const String driver=peer["driver"]|"",data=peer["resources"]["data"]|"";
        const bool dht=driver=="Dht11TemperatureDriver"||driver=="Dht11HumidityDriver";
        if((dht&&data!=own)||(!dht&&!own.isEmpty()&&data==own))return false;
    }
    return String(setup.definition["component_type"]|"")=="sensor"&&setup.gpio("data","input",pin)&&configurePin(pin);
}
}
