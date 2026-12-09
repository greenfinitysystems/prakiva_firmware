#include "components/drivers/prakiva_driver_registration.h"
#include "components/drivers/prakiva_dummy_sensor_driver.h"
#include "components/drivers/prakiva_dht11_sensor_driver.h"
#include "components/drivers/prakiva_ds18b20_sensor_driver.h"
#include "components/drivers/prakiva_dummy_actuator_driver.h"
#include "components/drivers/prakiva_pwm_actuator_driver.h"
#include "components/drivers/prakiva_binary_actuator_driver.h"
#include "product/prakiva_product_procedures.h"
#include "components/drivers/prakiva_resource_sensor_driver.h"
#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "components/drivers/prakiva_procedure_actuator_driver.h"

namespace prakiva
{
namespace
{
IComponent *makeDht11TemperatureDriver() { return new Dht11SensorDriver(false); }
IComponent *makeDht11HumidityDriver() { return new Dht11SensorDriver(true); }
IComponent *makeDs18b20SensorDriver() { return new Ds18b20SensorDriver(); }
IComponent *makeDummySensorDriver() { return new DummySensorDriver(); }
IComponent *makeDummyActuatorDriver() { return new DummyActuatorDriver(); }
IComponent *makePwmActuatorDriver() { return new PwmActuatorDriver(); }
IComponent *makeBinaryActuatorDriver() { return new BinaryActuatorDriver(); }
IComponent *makeResourceSensorDriver() { return new ResourceSensorDriver(); }
IComponent *makeRemoteHttpActuatorDriver() { return new RemoteHttpActuatorDriver(); }
IComponent *makeProcedureActuator() { return new ProcedureActuatorDriver(); }
} // namespace

bool registerPlatformDrivers(ComponentRegistry &registry)
{
    if (!registry.registerFactory("ProcedureActuatorDriver", makeProcedureActuator)) return false;
    if (!registry.registerFactory("Dht11TemperatureDriver", makeDht11TemperatureDriver)) return false;
    if (!registry.registerFactory("Dht11HumidityDriver", makeDht11HumidityDriver)) return false;
    if (!registry.registerFactory("Ds18b20SensorDriver", makeDs18b20SensorDriver)) return false;
    if (!registry.registerFactory("DummySensorDriver", makeDummySensorDriver)) return false;
    if (!registry.registerFactory("DummyActuatorDriver", makeDummyActuatorDriver)) return false;
    if (!registry.registerFactory("PwmActuatorDriver", makePwmActuatorDriver)) return false;
    if (!registry.registerFactory("BinaryActuatorDriver", makeBinaryActuatorDriver)) return false;
    if (!registerProductProcedures()) return false;
    if (!registry.registerFactory("ResourceSensorDriver", makeResourceSensorDriver)) return false;
    if (!registry.registerFactory("RemoteHttpActuatorDriver", makeRemoteHttpActuatorDriver)) return false;
    return true;
}
} // namespace prakiva
