#include "components/drivers/prakiva_driver_registration.h"
#include "product/prakiva_product_extension.h"
#include "components/drivers/prakiva_pwm_actuator_driver.h"
#include "components/drivers/prakiva_binary_actuator_driver.h"
#include "product/prakiva_product_procedures.h"
#include "components/drivers/prakiva_resource_sensor_driver.h"
#include "components/drivers/prakiva_gpio_sensor_driver.h"
#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "components/drivers/prakiva_procedure_actuator_driver.h"

namespace prakiva
{
namespace
{
IComponent *makeDigitalInput(){return new GpioSensorDriver(false);}
IComponent *makeAdcInput(){return new GpioSensorDriver(true);}
IComponent *makePwmActuatorDriver() { return new PwmActuatorDriver(); }
IComponent *makeBinaryActuatorDriver() { return new BinaryActuatorDriver(); }
IComponent *makeResourceSensorDriver() { return new ResourceSensorDriver(); }
IComponent *makeRemoteHttpActuatorDriver() { return new RemoteHttpActuatorDriver(); }
IComponent *makeProcedureActuator() { return new ProcedureActuatorDriver(); }
} // namespace

bool registerPlatformDrivers(ComponentRegistry &registry)
{
    if (!registry.registerFactory("ProcedureActuatorDriver", makeProcedureActuator)) return false;
    if (!registerProductDrivers(registry)) return false;
    if(!registry.registerFactory("DigitalInputDriver",makeDigitalInput)||!registry.registerFactory("AdcInputDriver",makeAdcInput))return false;
    if (!registry.registerFactory("PwmActuatorDriver", makePwmActuatorDriver)) return false;
    if (!registry.registerFactory("BinaryActuatorDriver", makeBinaryActuatorDriver)) return false;
    if (!registerProductProcedures()) return false;
    if (!registry.registerFactory("ResourceSensorDriver", makeResourceSensorDriver)) return false;
    if (!registry.registerFactory("RemoteHttpActuatorDriver", makeRemoteHttpActuatorDriver)) return false;
    return true;
}
} // namespace prakiva
