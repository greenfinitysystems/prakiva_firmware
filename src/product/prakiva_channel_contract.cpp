#include "product/prakiva_channel_contract.h"
#include <cstring>
#include <cstdio>
#include <cmath>
#if !defined(PRAKIVA_HOST_TEST)
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_product_specification.h"
#endif
namespace prakiva {
namespace {
std::string number(double value){char text[64];snprintf(text,sizeof(text),"%.9f",value);return text;}
}
bool validateFixedSensorSources(JsonObjectConst configuration,JsonArrayConst declarations,std::string &error) {
    for(JsonObjectConst declaration:declarations)if(declaration["source_editable"]==false) {
        const char *id=declaration["id"]|"";JsonVariantConst source=configuration["sensor_sources"][id];
        if(!source.isUnbound()&&!(source["resource_id"]==std::string("local:")+id && source["return_field"]=="value")){error=std::string("Fixed built-in sensor source cannot be rebound: ")+id;return false;}
    }
    return true;
}
bool migrateChannelCommands(JsonObject config,JsonObjectConst product,std::string &error) {
    if(!config["channel_command_version"].isUnbound()&&config["channel_command_version"]!=CHANNEL_COMMAND_VERSION){error="Unsupported channel command contract";return false;}
    JsonObject controls=config["app_configuration"]["controls"].as<JsonObject>();
    const JsonObjectConst userActuators=config["user_actuators"].as<JsonObjectConst>();
    for(JsonPair control:controls) {
        JsonObject policies=control.value()["channelPolicies"].as<JsonObject>();
        for(JsonPair policy:policies) {
            if(std::string(policy.value()|"")!="slave")continue;
            JsonObject setting=control.value()["inlineConfigurations"][policy.key()].as<JsonObject>();
            const std::string resource=setting["resource_id"]|"",field=setting["return_field"]|"";
            const std::string type=config["user_resources"][resource]["returns"][field]|"";
            double minimum=0,maximum=1;bool binary=true;
            for(JsonObjectConst capability:product["capabilities"].as<JsonArrayConst>())if(std::string(capability["id"]|"")==control.key().c_str())for(JsonObjectConst channel:capability["channels"].as<JsonArrayConst>())if(std::string(channel["id"]|"")==policy.key().c_str()){minimum=channel["min"]|0.0;maximum=channel["max"]|1.0;binary=std::string(channel["valueType"]|"")=="binary";}
            for(JsonPairConst actuator:userActuators) {
                const JsonObjectConst definition=actuator.value().as<JsonObjectConst>();
                if(std::string(definition["capability_id"]|"")!=control.key().c_str())continue;
                minimum=definition["min"]|0.0;
                maximum=definition["max"]|1.0;
                binary=std::string(definition["value_type"]|"")=="binary";
            }
            if(resource.empty()||field.empty()||(type!="float"&&type!="int"&&type!="bool")||maximum<=minimum){error="Cannot migrate legacy channel source";return false;}
            if(!binary&&(number(maximum-minimum)=="0.000000000"||number(minimum)==number(maximum))){error="Legacy channel range is too small for automatic migration; use an explicit float conversion function";return false;}
            double safe=setting["safe_value"]|0.0;
            safe=binary?(safe>0?1:0):(safe-minimum)/(maximum-minimum);
            safe=std::fmax(0.0,std::fmin(1.0,safe));
            const std::string value="resources[\""+resource+"\"][\""+field+"\"]";
            std::string source="-- Migrated channel command; edit the logic in this function.\nlocal x="+value+(type=="bool"?" and 1.0 or 0.0":"")+"\n";
            source+="if x < "+number(minimum)+" or x > "+number(maximum)+(binary?" or (x ~= 0 and x ~= 1)":"")+" then return {command="+number(safe)+"} end\n";
            source+="return {command="+(binary?"x":("(x-("+number(minimum)+"))/("+number(maximum-minimum)+")"))+"}";
            uint32_t hash=2166136261U;for(unsigned char c:std::string(control.key().c_str())+"."+policy.key().c_str())hash=(hash^c)*16777619U;
            char name[40];snprintf(name,sizeof(name),"migration_command_%08lx",static_cast<unsigned long>(hash));
            std::string id=name;
            for(unsigned suffix=1;!config["functions"][id].isUnbound()&&std::string(config["functions"][id]["source"]|"")!=source;++suffix)id=std::string(name)+"_"+std::to_string(suffix);
            if(config["functions"][id].isUnbound()&&config["functions"].size()>=16){error="Legacy command migration needs a free function slot";return false;}
            JsonObject function=config["functions"][id].to<JsonObject>();function["source"]=source;function["returns"]["command"]="float";function["dependencies"].to<JsonArray>();function["sensor_dependencies"].to<JsonArray>();function["actuator_dependencies"].to<JsonArray>();function["resource_dependencies"].to<JsonArray>().add(resource);
            setting.clear();setting["source"]["resource_id"]=std::string("function:")+id;setting["source"]["return_field"]="command";setting["safe_value"]=safe;
            policy.value().set("resource_value");
        }
    }
    config["channel_command_version"]=CHANNEL_COMMAND_VERSION;return true;
}
#if !defined(PRAKIVA_HOST_TEST)
bool migrateChannels(JsonObject configuration,String &error) {
    JsonDocument product{psramJsonAllocator()};
    if(deserializeJson(product,PRAKIVA_PRODUCT_SPEC)){error="Cannot load channel metadata";return false;}
    std::string message;bool ok=migrateChannelCommands(configuration,product.as<JsonObjectConst>(),message);error=message.c_str();return ok;
}
#endif
}
