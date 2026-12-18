#include "components/drivers/prakiva_driver_registration.h"
#include "product/prakiva_selected_drivers.h"
#include "product/prakiva_product_procedures.h"
#include "components/drivers/prakiva_resource_sensor_driver.h"
#include "components/drivers/prakiva_remote_http_actuator_driver.h"
#include "components/drivers/prakiva_procedure_actuator_driver.h"
namespace prakiva {
namespace {
IComponent *resourceSensor(){return new ResourceSensorDriver();}
IComponent *remoteActuator(){return new RemoteHttpActuatorDriver();}
IComponent *procedureActuator(){return new ProcedureActuatorDriver();}
}
bool registerPlatformDrivers(ComponentRegistry &registry) {
    return selected_build::registerDrivers(registry)&&registerProductProcedures()&&
        registry.registerFactory("ResourceSensorDriver",resourceSensor)&&
        registry.registerFactory("RemoteHttpActuatorDriver",remoteActuator)&&
        registry.registerFactory("ProcedureActuatorDriver",procedureActuator);
}
}
