#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cassert>
#include "components/core/prakiva_component_configuration.h"
#include "components/drivers/prakiva_ph_sensor_driver.h"
using namespace prakiva;
static unsigned calls = 0;
static uint32_t voltage = 1500;
void pinMode(int pin, int mode) { assert(pin == 1 && mode == INPUT); }
void analogSetPinAttenuation(int pin, int attenuation) { assert(pin == 1 && attenuation == ADC_11db && calls > 0); }
uint32_t analogReadMilliVolts(int pin) {
    assert(pin == 1);
    const auto sample = calls++ % 12;
    return sample == 0 ? 0 : sample == 11 ? 3300 : voltage;
}
namespace prakiva { bool getCurrentUnixTime(uint32_t &now) { now = 1800000000; return true; } }
int main() {
    JsonDocument product;
    auto resource = product["resources"].to<JsonArray>().add<JsonObject>();
    resource["id"] = "ph"; resource["type"] = "gpio"; resource["gpio"] = 1; resource["direction"] = "input";
    auto definition = product["components"].to<JsonArray>().add<JsonObject>();
    definition["resources"]["data"] = "ph";
    auto settings = definition["settings"].to<JsonObject>();
    ComponentConfiguration setup{definition, product["resources"].as<JsonArrayConst>(), product["components"].as<JsonArrayConst>()};
    PhSensorDriver driver; SensorValue reading;
    assert(driver.configure(setup) && driver.begin());
    assert(calls == 1); calls = 0; // discard initialization conversion
    assert(driver.get(reading) && !reading.valid && calls == 0);
    settings["calibrated"] = true;
    assert(!driver.configure(setup));
    settings["buffer_1_mv"] = 1500; settings["buffer_2_mv"] = 2000;
    assert(driver.configure(setup));
    assert(driver.get(reading) && reading.valid && reading.value.numericValue.toDouble() == 7 && calls == 12);
    voltage = 2000;
    assert(driver.get(reading) && reading.valid && reading.value.numericValue.toDouble() == 4);
    voltage = 1750;
    assert(driver.get(reading) && reading.valid && reading.value.numericValue.toDouble() == 5.5);
    settings["buffer_2_mv"] = 1000; assert(driver.configure(setup)); voltage = 1000;
    assert(driver.get(reading) && reading.valid && reading.value.numericValue.toDouble() == 4);
    voltage = 3000; assert(driver.get(reading) && !reading.valid && reading.status == MeasurementStatus::OutOfRange);
    voltage = 0; assert(driver.get(reading) && !reading.valid);
    voltage = 2990; assert(driver.get(reading) && !reading.valid); // beyond pH 14
    settings["buffer_2_mv"] = 1501; assert(!driver.configure(setup));
    resource["direction"] = "output"; assert(!driver.configure(setup));
    puts("pH driver passed: calibration gate, both slopes, trimmed spikes, ADC rails and pH bounds.");
}
