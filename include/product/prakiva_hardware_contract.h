#pragma once
#include <ArduinoJson.h>
#include <string>
#include <cstring>
#include <cmath>
namespace prakiva {
// The developer catalogue is authoritative. No chip pin-capability inference here.
inline bool composeHardwareComponent(JsonObjectConst declaration,JsonDocument &product,JsonObject component,bool sensor,const char *valueType,std::string &error){
    JsonObjectConst hardware=declaration["hardware"];
    const auto fail=[&](const char *message){error=message;return false;};
    if(hardware.isNull())return fail("Hardware binding must be an object");
    for(JsonPairConst field:hardware)if(strcmp(field.key().c_str(),"driver")&&strcmp(field.key().c_str(),"resources")&&strcmp(field.key().c_str(),"settings"))return fail("Unknown hardware binding field");
    JsonObjectConst driver;
    const JsonArrayConst permittedDrivers=product["hardware_capabilities"]["drivers"].as<JsonArrayConst>();
    for(JsonObjectConst item:permittedDrivers)if(!strcmp(item["id"]|"",hardware["driver"]|""))driver=item;
    if(driver.isNull()||strcmp(driver["kind"]|"",sensor?"sensor":"actuator")||(!sensor&&strcmp(driver["value_type"]|"",valueType)))return fail("Driver is not permitted for this component type");
    JsonObjectConst refs=hardware["resources"],ports=driver["resources"],settings=hardware["settings"];
    if(refs.isNull()||refs.size()!=ports.size()||(!hardware["settings"].isUnbound()&&settings.isNull()))return fail("Assign every required driver resource");
    component["settings"].to<JsonObject>();
    for(JsonPairConst entry:settings)if(driver["settings"][entry.key()].isUnbound())return fail("Unknown driver setting");
    for(JsonPairConst field:driver["settings"].as<JsonObjectConst>()){
        JsonVariantConst value=settings[field.key()].isUnbound()?field.value()["default"]:settings[field.key()];
        const char *type=field.value()["type"]|"";
        if(!strcmp(type,"bool")){if(!value.is<bool>())return fail("Driver setting must be Boolean");}
        else if(!strcmp(type,"number")){
            if(value.is<bool>()||!value.is<double>()||!std::isfinite(value.as<double>())||value.as<double>()<(field.value()["min"]|-1e12)||value.as<double>()>(field.value()["max"]|1e12))return fail("Driver setting is outside the declared range");
        }else if(!strcmp(type,"string")){
            if(!value.is<const char*>())return fail("Driver setting must be text");
            bool allowed=field.value()["options"].size()==0;for(JsonVariantConst option:field.value()["options"].as<JsonArrayConst>())if(option==value)allowed=true;
            if(!allowed)return fail("Unsupported driver setting option");
        }else return fail("Unknown driver setting schema");
        component["settings"][field.key()].set(value);
    }
    for(JsonPairConst port:ports){
        const char *reference=refs[port.key()]|"",*role=port.value()|"";
        JsonObject resource;for(JsonObject item:product["resources"].as<JsonArray>())if(!strcmp(item["id"]|"",reference))resource=item;
        if(resource.isNull()||resource["user_assignable"]!=true||resource["type"]!="gpio")return fail("Resource is not available for user hardware");
        const JsonArrayConst capabilities=resource["capabilities"].as<JsonArrayConst>();
        bool supported=false;for(JsonVariantConst capability:capabilities)if(!strcmp(capability|"",role))supported=true;
        if(!supported)return fail("Resource does not advertise the required driver capability");
        const bool output=!strcmp(role,"digital_output")||!strcmp(role,"pwm_output");const char *direction=output?"output":"input";
        if(resource["direction"]!="available"&&resource["direction"]!=direction)return fail("GPIO is already assigned in another direction");
        for(JsonObjectConst other:product["components"].as<JsonArrayConst>()){
            if(other["id"]==component["id"])continue;
            for(JsonPairConst assigned:other["resources"].as<JsonObjectConst>())if(!strcmp(assigned.value()|"",reference)){
                if(!other["user_defined"].as<bool>()||(output&&resource["allow_multiple_writers"]!=true)||other["driver"]!=hardware["driver"]||other["settings"]!=component["settings"])return fail("GPIO is owned by an incompatible driver configuration");
            }
        }
        resource["direction"]=direction;component["resources"][port.key()]=reference;
    }
    component["driver"].set(driver["id"]);component["component_type"]=sensor?"sensor":"physical_actuator";
    component.remove("resource_binding");if(sensor)component["source_editable"]=false;
    return !product.overflowed();
}
inline std::string actuatorOwnershipKey(JsonObjectConst product,const char *id){
    for(JsonObjectConst component:product["components"].as<JsonArrayConst>())if(!strcmp(component["id"]|"",id)){
        const char *output=component["resources"]["output"]|"";
        if(*output)return std::string("gpio:")+output;
    }
    return id?id:"";
}
}
