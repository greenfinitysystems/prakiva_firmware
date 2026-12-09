// Product extension points. Add custom factories here; never edit platform startup.
#include "product/prakiva_product_extension.h"
#include "drivers/prakiva_dht11_sensor_driver.h"
#include "drivers/prakiva_ds18b20_sensor_driver.h"
#include "drivers/prakiva_dummy_sensor_driver.h"
#include "drivers/prakiva_dummy_actuator_driver.h"

namespace prakiva {
namespace {
IComponent *temperature(){return new Dht11SensorDriver(false);}
IComponent *humidity(){return new Dht11SensorDriver(true);}
IComponent *waterTemperature(){return new Ds18b20SensorDriver();}
IComponent *simulatedSensor(){return new DummySensorDriver();}
IComponent *simulatedActuator(){return new DummyActuatorDriver();}
}
bool registerProductDrivers(ComponentRegistry &registry) {
    return registry.registerFactory("Dht11TemperatureDriver",temperature)&&
        registry.registerFactory("Dht11HumidityDriver",humidity)&&
        registry.registerFactory("Ds18b20SensorDriver",waterTemperature)&&
        registry.registerFactory("DummySensorDriver",simulatedSensor)&&
        registry.registerFactory("DummyActuatorDriver",simulatedActuator);
}
}
