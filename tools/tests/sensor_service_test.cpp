#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include "components/drivers/prakiva_ds18b20_sensor_driver.h"
#include "components/core/prakiva_component_configuration.h"
HostSerial Serial;static uint32_t tick=0;
uint32_t millis(){return tick;}
namespace prakiva {bool getCurrentUnixTime(uint32_t &now){now=1800000000+tick/1000;return true;}}
int main(){using namespace prakiva;
 JsonDocument config;auto definition=config["definition"].to<JsonObject>();definition["component_type"]="sensor";definition["resources"]["data"]="probe";
 auto resources=config["resources"].to<JsonArray>();auto probe=resources.add<JsonObject>();probe["id"]="probe";probe["type"]="gpio";probe["direction"]="input";probe["gpio"]=49;
 Ds18b20SensorDriver sensor;ComponentConfiguration setup{definition,resources,{}};
 assert(!sensor.configure(setup));probe["gpio"]=4;assert(sensor.configure(setup)&&sensor.begin());assert(conversionRequests==1);
 tick=749;sensor.update();assert(conversionReads==0);
 tick=750;sensor.update();assert(conversionReads==1);
 // Background conversions finish even without a cycle-level get() call.
 measuredTemperature=26;tick=2750;sensor.update();assert(conversionRequests==2&&conversionReads==1);
 tick=3500;sensor.update();assert(conversionReads==2);
 SensorValue value;assert(sensor.get(value)&&value.valid&&value.value.numericValue.toDouble()==26);
 measuredTemperature=DEVICE_DISCONNECTED_C;tick=5500;sensor.update();tick=6250;sensor.update();
 assert(sensor.get(value)&&!value.valid&&value.status==MeasurementStatus::SensorDisconnected);
 measuredTemperature=25;tick=8250;sensor.update();tick=9000;sensor.update();
 assert(sensor.get(value)&&value.valid&&value.value.numericValue.toDouble()==25);
 puts("DS18B20 servicing passed: nonblocking conversion completion, latest cached value, disconnection and recovery independent of publication cadence.");
}
