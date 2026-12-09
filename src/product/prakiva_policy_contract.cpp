#include "product/prakiva_policy_contract.h"
#include "scheduler/prakiva_curve_evaluators.h"
#include "core/prakiva_psram_allocator.h"
#include <cstring>
namespace prakiva {
bool validateCurveDeclarations(JsonObjectConst configuration,JsonArrayConst capabilities,std::string &error) {
    for(JsonPairConst control:configuration["app_configuration"]["controls"].as<JsonObjectConst>()) {
        for(JsonPairConst policy:control.value()["channelPolicies"].as<JsonObjectConst>()) {
            const char *type=policy.value()|"";
            if(strcmp(type,"analog_curve")&&strcmp(type,"binary_curve"))continue;
            JsonObjectConst channel;
            for(JsonObjectConst capability:capabilities)if(!strcmp(capability["id"]|"",control.key().c_str()))for(JsonObjectConst item:capability["channels"].as<JsonArrayConst>())if(!strcmp(item["id"]|"",policy.key().c_str()))channel=item;
            JsonVariantConst curve;
            if(!strcmp(type,"binary_curve"))curve=control.value()["inlineConfigurations"][policy.key()]["curve"];
            else for(JsonObjectConst item:control.value()["curves"].as<JsonArrayConst>())if(!strcmp(item["id"]|"",policy.key().c_str()))curve=item;
            JsonDocument data{psramJsonAllocator()};data["minimum"]=channel["min"]|0.0;data["maximum"]=channel["max"]|1.0;data["points"].set(curve["points"]);
            if(channel.isNull()||!validateCurvePolicy(data.as<JsonVariantConst>())){error=std::string("Invalid curve: ")+control.key().c_str()+"."+policy.key().c_str();return false;}
        }
    }
    return true;
}
}
