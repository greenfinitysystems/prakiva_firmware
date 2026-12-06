#include "scripting/prakiva_sensor_source_migration.h"
#if !defined(PRAKIVA_HOST_TEST)
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_product_specification.h"
#endif
#include <stdio.h>
#include <math.h>
namespace prakiva {
static std::string decimal(double value) {char text[64];snprintf(text,sizeof(text),"%.9f",value);return text;}
bool migrateSensorSourcesDocument(JsonObject configuration,JsonArrayConst components,std::string &error) {
    JsonVariant legacy=configuration["virtual_sensors"];
    if(legacy.isUnbound())return true;
    if(!legacy.is<JsonObject>()){error="Legacy virtual_sensors must be an object";return false;}
    for(JsonPair pair:legacy.as<JsonObject>()) {
        const char *id=pair.key().c_str();JsonObjectConst old=pair.value();
        if(!configuration["sensor_sources"][id].isUnbound()) {error="Both legacy and new source bindings exist";return false;}
        JsonObject target=configuration["sensor_sources"][id].to<JsonObject>();
        if(old["function_id"].is<const char *>()) {
            target["resource_id"]=std::string("function:")+old["function_id"].as<const char *>();target["return_field"].set(old["return_field"]);
        } else if(old["resource_id"].is<const char *>()) {
            target.set(old);
        } else if(old["parameters"].is<JsonObjectConst>()) {
            JsonObjectConst component;
            for(JsonObjectConst item:components)if(std::string(item["id"] | "")==id)component=item;
            if(component.isNull() || std::string(component["driver"] | "")!="DummySensorDriver"){error="Unsupported legacy calculation driver; migrate it explicitly";return false;}
            JsonObjectConst defaults=component["simulation"], parameters=old["parameters"];
            for(JsonPairConst field:parameters) {
                std::string key=field.key().c_str();
                if((key!="random" && key!="value" && key!="min" && key!="max") || !field.value().is<double>() || !isfinite(field.value().as<double>())) {error="Invalid legacy simulator parameters";return false;}
            }
            auto number=[&](const char *key)->double{return parameters[key].isUnbound()?defaults[key].as<double>():parameters[key].as<double>();};
            double lo=number("min"),hi=number("max"),value=number("value");
            if(lo>hi){error="Invalid legacy simulator range";return false;}
            std::string functionId=std::string("migrated_")+id;
            if(functionId.size()>60)functionId=functionId.substr(0,60);
            std::string base=functionId;
            for(unsigned suffix=1;!configuration["functions"][functionId].isUnbound();++suffix) {
                if(suffix>16){error="Cannot allocate migrated function ID";return false;}
                functionId=base+std::to_string(suffix);
            }
            std::string source;
            const double oldLo=defaults["min"] | 0.0, oldHi=defaults["max"] | 1.0;
            if(number("random")==1 && hi>lo && oldHi>oldLo) {
                source="-- Migrated simulator; constants are editable here.\nlocal minimum="+decimal(lo)+"\nlocal maximum="+decimal(hi)+"\nlocal sample=resources[\"local:"+std::string(id)+"\"].value\nreturn {value=minimum+(sample-("+decimal(oldLo)+"))/("+decimal(oldHi-oldLo)+")*(maximum-minimum)}";
            } else source="-- Migrated simulator constant.\nreturn {value="+decimal(value)+"}";
            configuration["functions"][functionId]["source"]=source;
            configuration["functions"][functionId]["returns"]["value"]="float";
            target["resource_id"]=std::string("function:")+functionId;target["return_field"]="value";
        } else {error="Unrecognised legacy sensor setting";return false;}
    }
    configuration.remove("virtual_sensors");
    configuration["sensor_source_migration"]="resource-sources-v1";
    return true;
}
#if !defined(PRAKIVA_HOST_TEST)
bool migrateSensorSources(JsonObject configuration,String &error) {
    if(configuration["virtual_sensors"].isUnbound())return true;
    JsonDocument product{psramJsonAllocator()};
    if(deserializeJson(product,PRAKIVA_AQUARIUM_PRODUCT_SPEC)){error="Cannot read source defaults";return false;}
    std::string message;
    bool ok=migrateSensorSourcesDocument(configuration,product["components"].as<JsonArrayConst>(),message);
    error=message.c_str();return ok && !product.overflowed();
}
#endif
}
