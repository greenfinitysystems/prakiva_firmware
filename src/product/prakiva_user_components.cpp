#include "product/prakiva_user_components.h"
#include "product/prakiva_hardware_contract.h"
#include <cmath>
#include <cstring>
#if !defined(PRAKIVA_HOST_TEST)
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_product_specification.h"
#endif
namespace prakiva {
namespace {
bool identifier(const char *id) {
    if(!id || !*id || strlen(id)>64 || !strcmp(id,"__proto__") || !strcmp(id,"constructor") || !strcmp(id,"prototype"))return false;
    for(size_t i=0;id[i];++i)if(!((id[i]>='A'&&id[i]<='Z')||(id[i]>='a'&&id[i]<='z')||id[i]=='_'||(i&&id[i]>='0'&&id[i]<='9')))return false;
    return true;
}
bool hasId(JsonArrayConst entries,const char *id) {for(JsonObjectConst entry:entries)if(!strcmp(entry["id"]|"",id))return true;return false;}
void addDependency(JsonArray array,const char *id){for(JsonVariantConst value:array)if(!strcmp(value|"",id))return;array.add(id);}
bool finite(JsonVariantConst v){return v.is<double>()&&std::isfinite(v.as<double>());}
}
bool migrateUserComponentsDocument(JsonObject config,JsonObjectConst product,std::string &error) {
    JsonObject functions=config["functions"].as<JsonObject>();
    JsonObjectConst endpoints=config["user_resources"].as<JsonObjectConst>();
    // Materialize legacy access into explicit declarations before enforcing access.
    const bool migrateDependencies=config["script_dependencies_version"].isUnbound();
    for(JsonPair function:functions) {
        const char *source=function.value()["source"]|"";
        for(const char *kind:{"resource_dependencies","actuator_dependencies","sensor_dependencies"})if(function.value()[kind].isUnbound() || (migrateDependencies && !strcmp(kind,"sensor_dependencies"))) {
            JsonArray dependencies=function.value()[kind].is<JsonArray>()?function.value()[kind].as<JsonArray>():function.value()[kind].to<JsonArray>();
            const bool endpoint=!strcmp(kind,"resource_dependencies"),sensor=!strcmp(kind,"sensor_dependencies");
            if(endpoint) {
                if(strstr(source,"resources")) {
                    bool matched=false;
                    for(JsonPairConst resource:endpoints)if(resource.value()["returns"].size()>0&&strstr(source,resource.key().c_str())){addDependency(dependencies,resource.key().c_str());matched=true;}
                    if(!matched&&!strstr(source,"local:"))for(JsonPairConst resource:endpoints)if(resource.value()["returns"].size()>0)addDependency(dependencies,resource.key().c_str());
                }
            }
            else {
                const char *collection=sensor?"sensors":"actuators";
                if(!strstr(source,collection))continue;
                for(JsonObjectConst component:product["components"].as<JsonArrayConst>()) {
                    const char *id=component["id"]|"",*type=component["component_type"]|"";
                    if((sensor?!strcmp(type,"sensor"):strstr(type,"actuator")!=nullptr)&&strstr(source,id))addDependency(dependencies,id);
                }
                JsonObjectConst definitions=config[sensor?"user_sensors":"user_actuators"].as<JsonObjectConst>();
                for(JsonPairConst component:definitions)if(strstr(source,component.key().c_str()))addDependency(dependencies,component.key().c_str());
                for(JsonObjectConst component:product["legacy_user_components"]["components"].as<JsonArrayConst>()) {
                    const char *id=component["id"]|"";bool oldSensor=!strcmp(component["driver"]|"","ResourceSensorDriver");
                    if(sensor==oldSensor&&strstr(source,id))addDependency(dependencies,id);
                }
            }
        }
    }
    config["script_dependencies_version"]=1;
    if(!config["user_components_migration"].isUnbound())return true;
    for(JsonObjectConst component:product["legacy_user_components"]["components"].as<JsonArrayConst>()) {
        const char *id=component["id"]|"";const bool sensor=!strcmp(component["driver"]|"","ResourceSensorDriver");
        const char *capId="";for(JsonObjectConst mapping:product["legacy_user_components"]["mappings"].as<JsonArrayConst>())if(!strcmp(mapping["component_id"]|"",id))capId=mapping["capability_id"]|"";
        bool used=strlen(sensor?(config["sensor_sources"][id]["resource_id"]|""):(config["remote_actuators"][id]["resource_id"]|""))>0;
        JsonObjectConst control=config["app_configuration"]["controls"][capId];
        for(JsonPairConst policy:control["channelPolicies"].as<JsonObjectConst>())if(strlen(policy.value()|""))used=true;
        for(JsonPairConst widget:control["sensorWidgets"].as<JsonObjectConst>())if(strcmp(widget.value()|"none","none"))used=true;
        used=used||control["curves"].size()>0||control["inlineConfigurations"].size()>0||control["profilesByControlId"].size()>0||!control["workspace"].isNull();
        used=used||config["app_configuration"]["presentation"]["capabilityLabels"][capId].is<const char *>();
        for(JsonPair f:functions) {
            JsonObjectConst definition=f.value().as<JsonObjectConst>();
            const char *source=definition["source"]|"";if(strstr(source,id))used=true;
            for(JsonVariantConst dep:definition["sensor_dependencies"].as<JsonArrayConst>())if(!strcmp(dep|"",id))used=true;
        }
        for(JsonPairConst resource:endpoints)for(JsonObjectConst mapping:resource.value()["request"]["sensor_mappings"].as<JsonArrayConst>())if(!strcmp(mapping["component_id"]|"",id))used=true;
        if(!used)continue;
        const char *collection=sensor?"user_sensors":"user_actuators";
        if(!config[collection][id].isUnbound())continue;
        JsonObjectConst capability;for(JsonObjectConst c:product["legacy_user_components"]["capabilities"].as<JsonArrayConst>())if(!strcmp(c["id"]|"",capId))capability=c;
        if(capability.isNull()){error="Legacy component metadata is missing";return false;}
        JsonObject declaration=config[collection][id].to<JsonObject>();JsonObjectConst channel=capability["channels"][0];
        declaration["capability_id"]=capId;declaration["name"].set(capability["name"]);declaration["unit"].set(channel["unit"]);
        declaration["min"]=channel["min"]|0.;declaration["max"]=channel["max"]|100.;
        if(!sensor){
            const char *policy=control["channelPolicies"]["output"]|"";
            const bool binary=*policy&&strcmp(policy,"analog_curve");
            declaration["value_type"]=binary?"binary":"analog";declaration["safe_value"]=0;
            if(binary){declaration["min"]=0;declaration["max"]=1;declaration["unit"]="";}
        }
    }
    config["user_components_migration"]=1;return true;
}
bool composeUserComponentsDocument(JsonObjectConst config,JsonDocument &product,std::string &error) {
    for(const char *collection:{"user_sensors","user_actuators"}) {
        const bool sensor=!strcmp(collection,"user_sensors");JsonVariantConst raw=config[collection];
        if(!raw.isUnbound()&&!raw.is<JsonObjectConst>()){error=std::string(collection)+" must be an object";return false;}
        unsigned limit=product["user_component_capabilities"][sensor?"max_sensors":"max_actuators"]|0U;
        if(raw.size()>limit || limit>8){error="User component capacity exceeded";return false;}
        for(JsonPairConst pair:raw.as<JsonObjectConst>()) {
            const char *id=pair.key().c_str();JsonObjectConst d=pair.value();const char *capId=d["capability_id"]|"";
            if(pair.key().size()!=strlen(id)||!identifier(id)||!identifier(capId)||d["capability_id"].as<JsonString>().size()!=strlen(capId)||hasId(product["resources"],id)||hasId(product["components"],id)||hasId(product["capabilities"],capId)||!config["user_resources"][id].isUnbound()){error=std::string("Conflicting component identifier: ")+id;return false;}
            if(d.isNull()||!d["name"].is<const char *>()||!strlen(d["name"].as<const char *>())||(d["name"].as<JsonString>().size()>80||d["name"].as<JsonString>().size()!=strlen(d["name"].as<const char *>()))||!d["unit"].is<const char *>()||(d["unit"].as<JsonString>().size()>24||d["unit"].as<JsonString>().size()!=strlen(d["unit"].as<const char *>()))||!finite(d["min"])||!finite(d["max"])||d["min"].as<double>()>=d["max"].as<double>()){error=std::string("Invalid component declaration: ")+id;return false;}
            for(JsonPairConst field:d){const char *k=field.key().c_str();if(strcmp(k,"capability_id")&&strcmp(k,"name")&&strcmp(k,"unit")&&strcmp(k,"min")&&strcmp(k,"max")&&strcmp(k,"hardware")&&(sensor||(strcmp(k,"value_type")&&strcmp(k,"safe_value")&&strcmp(k,"procedure_id")))){error="Unknown component setting";return false;}}
            const char *type=sensor?"analog":d["value_type"]|"";
            if(!sensor && ((fabs(d["min"].as<double>())>1e9 || fabs(d["max"].as<double>())>1e9) || (strcmp(type,"analog")&&strcmp(type,"binary")&&strcmp(type,"trigger"))||!finite(d["safe_value"])||d["safe_value"].as<double>()<d["min"].as<double>()||d["safe_value"].as<double>()>d["max"].as<double>()||(!strcmp(type,"binary")&&(d["min"]!=0||d["max"]!=1||(d["safe_value"]!=0&&d["safe_value"]!=1))))){error="Invalid actuator range or safe value";return false;}
            const bool trigger=!sensor&&!strcmp(type,"trigger");
            if(trigger&&(d["min"]!=0||d["max"]!=1||d["safe_value"]!=0||std::string(d["unit"]|"")!="")){error="Trigger actuators use the 0/1 event domain with safe value 0 and no unit";return false;}
            if(trigger&&(!d["procedure_id"].is<const char*>()||(!config["procedures"][d["procedure_id"].as<const char*>()].is<JsonObjectConst>()&&!product["procedures"][d["procedure_id"].as<const char*>()].is<JsonObjectConst>()))){error="Trigger actuator requires an existing procedure";return false;}
            JsonObject c=product["components"].as<JsonArray>().add<JsonObject>();c["id"]=id;c["driver"]=sensor?"ResourceSensorDriver":trigger?"ProcedureActuatorDriver":"RemoteHttpActuatorDriver";c["component_type"]=sensor?"sensor":trigger?"actuator":"remote_actuator";if(trigger){c["procedure_id"].set(d["procedure_id"]);}c["user_defined"]=true;c["unit"].set(d["unit"]);if(!sensor&&!trigger)c["resource_binding"]="out";else if(sensor)c["source_editable"]=true;
            if(!d["hardware"].isUnbound()&&!composeHardwareComponent(d,product,c,sensor,type,error))return false;
            if(!sensor){c["min"].set(d["min"]);c["max"].set(d["max"]);c["value_type"]=type;c["safe_value"].set(d["safe_value"]);}
            JsonObject capability=product["capabilities"].as<JsonArray>().add<JsonObject>();capability["id"]=capId;capability["name"].set(d["name"]);capability["kind"]=sensor?"sensor":"actuator";capability["user_defined"]=true;
            JsonObject channel=capability["channels"].to<JsonArray>().add<JsonObject>();channel["id"]=sensor?"value":"output";channel["label"].set(d["name"]);channel["unit"].set(d["unit"]);channel["valueType"]=type;channel["min"].set(d["min"]);channel["max"].set(d["max"]);
            channel["binding"]["component_id"]=id;
            if(!sensor)channel["command"]=trigger?"trigger":"state";
            JsonArray policies=channel["supportedPolicies"].to<JsonArray>();if(trigger){policies.add("trigger");policies.add("event_control");}else if(!sensor){policies.add(!strcmp(type,"binary")?"binary_curve":"analog_curve");policies.add("manual_binary");policies.add("event_control");policies.add("threshold_rules");policies.add("resource_value");}
        }
    }
    // Count distinct PWM resources, so aliases do not consume extra hardware channels.
    unsigned pwmCount=0;
    for(JsonObjectConst resource:product["resources"].as<JsonArrayConst>()) {
        bool pwm=false;
        for(JsonObjectConst component:product["components"].as<JsonArrayConst>())
            if(component["driver"]=="PwmActuatorDriver" && component["resources"]["output"]==resource["id"])pwm=true;
        if(pwm)++pwmCount;
    }
    if(!product["hardware_capabilities"]["max_pwm_outputs"].isUnbound() && pwmCount>product["hardware_capabilities"]["max_pwm_outputs"].as<unsigned>()) {error="PWM output limit exceeded";return false;}
    // Referential integrity uses the complete proposed declarations, never the live registry.
    auto componentKind=[&](const char *id,const char *kind)->bool {
        for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(!strcmp(c["id"]|"",id)) {
            const char *type=c["component_type"]|"";
            return !strcmp(kind,"sensor")?!strcmp(type,"sensor"):strstr(type,"actuator")!=nullptr;
        }
        return false;
    };
    for(JsonPairConst binding:config["sensor_sources"].as<JsonObjectConst>()) {
        if(!componentKind(binding.key().c_str(),"sensor")){error="Source belongs to a removed sensor";return false;}
        const char *id=binding.value()["resource_id"]|"",*field=binding.value()["return_field"]|"";
        if(!*id&&!*field)continue;
        for(JsonObjectConst component:product["components"].as<JsonArrayConst>())
            if(component["id"]==binding.key().c_str() && component["source_editable"]==false &&
               (std::string(id)!=std::string("local:")+binding.key().c_str() || strcmp(field,"value"))) {
                error="Hardware sensor source is fixed to its local resource";return false;
            }

        const char *type="";
        if(!strncmp(id,"function:",9))type=config["functions"][id+9]["returns"][field]|"";
        else if(!strncmp(id,"local:",6)) {for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(!strcmp(c["id"]|"",id+6)&&!strcmp(c["component_type"]|"","sensor")&&strcmp(c["driver"]|"","ResourceSensorDriver")&&!strcmp(field,"value"))type="float";}
        else if(config["user_resources"][id]["returns"].size()>0)type=config["user_resources"][id]["returns"][field]|"";
        if(strcmp(type,"float")&&strcmp(type,"int")&&strcmp(type,"bool")){error="Sensor uses a removed or incompatible source";return false;}
    }
    for(JsonPairConst binding:config["remote_actuators"].as<JsonObjectConst>()) {
        const char *id=binding.value()["resource_id"]|"";
        if(!componentKind(binding.key().c_str(),"actuator")||strcmp(config["user_resources"][id]["direction"]|"","out")){error="Actuator uses a removed OUT endpoint";return false;}
    }
    for(JsonPairConst function:config["functions"].as<JsonObjectConst>())for(const char *kind:{"sensor_dependencies","actuator_dependencies","resource_dependencies","dependencies"}) {
        JsonVariantConst deps=function.value()[kind];
        if(!deps.isUnbound()&&!deps.is<JsonArrayConst>()){error="Function dependencies must be arrays";return false;}
        for(JsonVariantConst dep:deps.as<JsonArrayConst>()) {
            if(!dep.is<const char *>()){error="Dependency IDs must be strings";return false;}
            const char *id=dep.as<const char *>();bool found=false;
            if(!strcmp(kind,"sensor_dependencies"))found=componentKind(id,"sensor");
            else if(!strcmp(kind,"actuator_dependencies"))found=componentKind(id,"actuator");
            else if(!strcmp(kind,"resource_dependencies"))found=config["user_resources"][id].is<JsonObjectConst>();
            else found=config["functions"][id].is<JsonObjectConst>();
            if(!found){error=std::string("Function ")+function.key().c_str()+" uses removed dependency: "+id;return false;}
        }
    }
    for(JsonPairConst endpoint:config["user_resources"].as<JsonObjectConst>())if(!endpoint.value()["response_function"].isUnbound()){
        const char *id=endpoint.value()["response_function"]|"";
        JsonObjectConst function=config["functions"][id];
        if(function.isNull()||!function["returns"]["accepted"].isUnbound()||!function["returns"]["sample_sequence"].isUnbound()){error="IN response requires an existing function without reserved acknowledgement fields";return false;}
        for(JsonPairConst field:function["returns"].as<JsonObjectConst>())if(!endpoint.value()["response"][field.key()].isUnbound()){error="IN response function conflicts with a static response field";return false;}
    }
    for(JsonPairConst resource:config["user_resources"].as<JsonObjectConst>())for(JsonObjectConst mapping:resource.value()["request"]["sensor_mappings"].as<JsonArrayConst>())if(!componentKind(mapping["component_id"]|"","sensor")){error="Endpoint request uses a removed sensor";return false;}
    for(JsonPairConst control:config["app_configuration"]["controls"].as<JsonObjectConst>()) {
        const char *capId=control.key().c_str();
        for(JsonPairConst policy:control.value()["channelPolicies"].as<JsonObjectConst>()) {
            const char *type=policy.value()|"";if(!*type)continue;
            bool channelFound=false,policySupported=false;
            for(JsonObjectConst capability:product["capabilities"].as<JsonArrayConst>())if(!strcmp(capability["id"]|"",capId)&&!strcmp(capability["kind"]|"","actuator"))for(JsonObjectConst channel:capability["channels"].as<JsonArrayConst>())if(!strcmp(channel["id"]|"",policy.key().c_str())) {
                channelFound=true;for(JsonVariantConst supported:channel["supportedPolicies"].as<JsonArrayConst>())if(!strcmp(supported|"",type))policySupported=true;
            }
            if(!channelFound){error=std::string("Policy uses removed actuator: ")+capId;return false;}
            if(!policySupported){error="Policy is unsupported by the proposed actuator type";return false;}
            if(!strcmp(type,"threshold_rules") && control.value()["inlineConfigurations"][policy.key().c_str()]["resource_id"].isUnbound()) {
                std::string sensor=control.value()["inlineConfigurations"][policy.key().c_str()]["sensorId"]|"";
                bool found=false;for(JsonObjectConst capability:product["capabilities"].as<JsonArrayConst>())if(!strcmp(capability["kind"]|"","sensor"))for(JsonObjectConst channel:capability["channels"].as<JsonArrayConst>())if(sensor==std::string(capability["id"]|"")+"."+(channel["id"]|""))found=true;
                if(!found){error="Threshold policy uses a removed sensor";return false;}
            }
        }
    }
    if(product["components"].size()>32||product.overflowed()){error="Component projection capacity exceeded";return false;}
    return true;
}
#if !defined(PRAKIVA_HOST_TEST)
bool prepareUserComponentSpecification(JsonObjectConst configuration,JsonDocument &product,String &error) {
    if(deserializeJson(product,PRAKIVA_PRODUCT_SPEC)){error="Cannot read product specification";return false;}
    std::string message;bool ok=composeUserComponentsDocument(configuration,product,message);error=message.c_str();return ok;
}
bool migrateUserComponents(JsonObject configuration,String &error) {
    JsonDocument product{psramJsonAllocator()};if(deserializeJson(product,PRAKIVA_PRODUCT_SPEC)){error="Cannot read migration metadata";return false;}
    std::string message;bool ok=migrateUserComponentsDocument(configuration,product.as<JsonObjectConst>(),message);error=message.c_str();return ok&&!product.overflowed();
}
#endif
}
