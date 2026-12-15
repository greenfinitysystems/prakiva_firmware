#include "product/prakiva_endpoint_contract.h"
#include "scheduler/prakiva_policy_failure.h"
#include <cstring>
#include <cstdio>
#include <algorithm>
#if !defined(PRAKIVA_HOST_TEST)
#include "core/prakiva_cycle_settings.h"
#endif
namespace prakiva {
#if !defined(PRAKIVA_HOST_TEST)
bool migrateEndpoints(JsonObject configuration,String &error) {
    std::string message;
    bool ok=migrateEndpointConfiguration(configuration,message,remoteSensorIntervalSeconds());
    error=message.c_str();return ok;
}
#endif
namespace {
std::string incomingId(const std::string &identity) {
    uint32_t hash=2166136261U;for(unsigned char c:identity)hash=(hash^c)*16777619U;
    char name[32];snprintf(name,sizeof(name),"incoming_%08lx",static_cast<unsigned long>(hash));return name;
}
bool identifier(const char *text) {
    if (!text || !*text || strlen(text) > 64) return false;
    for (size_t i=0;text[i];++i) if (!(text[i]=='_' || (text[i]>='a'&&text[i]<='z') || (text[i]>='A'&&text[i]<='Z') || (i&&text[i]>='0'&&text[i]<='9'))) return false;
    return true;
}
bool typeMatches(const char *type, JsonVariantConst value) {
    if (!strcmp(type,"float")) return !value.is<bool>() && value.is<double>() && std::isfinite(value.as<double>());
    if (!strcmp(type,"int")) return !value.is<bool>() && value.is<int64_t>();
    if (!strcmp(type,"bool")) return value.is<bool>();
    if (!strcmp(type,"string")) return value.is<const char *>() && strlen(value.as<const char *>())<=128;
    return false;
}
bool fieldsValid(JsonVariantConst fields) {
    if (fields.isUnbound()) return true;
    if (!fields.is<JsonObjectConst>() || fields.size()>16) return false;
    for (JsonPairConst pair:fields.as<JsonObjectConst>()) {
        const std::string type=pair.value()|"";
        if (!identifier(pair.key().c_str()) || (type!="float"&&type!="int"&&type!="bool"&&type!="string")) return false;
    }
    return true;
}
bool staticObject(JsonVariantConst object) {
    if (object.isUnbound()) return true;
    if (!object.is<JsonObjectConst>() || measureJson(object)>2048) return false;
    for (JsonPairConst pair:object.as<JsonObjectConst>()) if (pair.value().isNull() || pair.value().is<JsonObjectConst>() || pair.value().is<JsonArrayConst>() || (pair.value().is<double>()&&!std::isfinite(pair.value().as<double>()))) return false;
    return true;
}
}
bool migrateEndpointConfiguration(JsonObject configuration, std::string &error, unsigned legacyPollSeconds) {
    JsonVariant resources=configuration["user_resources"];
    if (!resources.isUnbound() && !resources.is<JsonObject>()) {error="user_resources must be an object";return false;}
    for (JsonPair pair:resources.as<JsonObject>()) {
        JsonObject resource=pair.value().as<JsonObject>();
        if (resource.isNull()) {error="Endpoint must be an object";return false;}
        if (resource["contract_version"].isUnbound()) {
            const std::string oldDirection=resource["direction"]|"";
            if(oldDirection!="in"&&oldDirection!="out") {error="Invalid legacy endpoint direction";return false;}
            resource["direction"]="out";
            resource["contract_version"]=ENDPOINT_CONTRACT_VERSION;
            resource["poll_interval_seconds"]=oldDirection=="in"?legacyPollSeconds:0;
            const char *command=resource["command_field"]|"";
            if(*command) resource["arguments"][command]="float";
            JsonObject request=resource["request"].as<JsonObject>(),extra=request["additional_json"].as<JsonObject>();
            const std::string operation=extra["operation"]|"",uri=resource["endpoint_uri"]|"";
            const std::string capability=extra["capability_id"]|"",channel=extra["channel_id"]|"",secret=extra["secret_key"]|"";
            if(operation=="set_slave_actuator"&&uri.size()>7&&uri.compare(uri.size()-7,7,"/api/v1")==0&&!capability.empty()&&!channel.empty()&&!secret.empty()&&secret.size()<=128&&(!strcmp(command,"value")||(!*command&&extra["value"].is<double>()))) {
                resource["endpoint_uri"]=uri.substr(0,uri.size()-7)+"/"+incomingId(capability+"."+channel);
                request["headers"]["X-Endpoint-Key"]=secret;request["include_controller_time"]=false;
                JsonDocument value;value["value"].set(extra["value"]);
                extra.clear();if(!*command)extra["value"].set(value["value"]);
                JsonArray maps=request["sensor_mappings"].as<JsonArray>();
                for(size_t i=maps.size();i>0;--i)if(std::string(maps[i-1]["field"]|"")!="value")maps.remove(i-1);
            }
        } else if (resource["contract_version"]!=ENDPOINT_CONTRACT_VERSION) {error="Unsupported endpoint contract version";return false;}
    }
    // Old external actuator credentials become endpoint credentials. The policy
    // follows the cache on a controller cycle; HTTP never dispatches a driver.
    JsonObject controls=configuration["app_configuration"]["controls"].as<JsonObject>();
    for(JsonPair control:controls) {
      JsonObject policies=control.value()["channelPolicies"].as<JsonObject>();
      for(JsonPair policy:policies) {
        if (std::string(policy.value()|"")!="slave") continue;
        JsonObject settings=control.value()["inlineConfigurations"][policy.key()].as<JsonObject>();
        if(settings["secretKey"].isUnbound()) continue;
        const std::string secret=settings["secretKey"]|"";
        if(secret.empty()||secret.size()>128) {error="Legacy slave key is invalid; configure its incoming endpoint explicitly";return false;}
        const std::string identity=std::string(control.key().c_str())+"."+policy.key().c_str();
        const std::string name=incomingId(identity);
        if(!configuration["user_resources"][name].isUnbound()) {error="Migrated incoming endpoint ID conflicts with an existing endpoint";return false;}
        JsonObject endpoint=configuration["user_resources"][name].to<JsonObject>();
        endpoint["contract_version"]=ENDPOINT_CONTRACT_VERSION;endpoint["direction"]="in";endpoint["protocol"]="http-post";
        endpoint["path"]=std::string("/")+name;endpoint["secret_key"]=secret;endpoint["returns"]["value"]="float";
        settings.remove("secretKey");settings["resource_id"]=name;settings["return_field"]="value";
        settings["safe_value"]=0;
      }
    }
    return true;
}
bool validateEndpointDeclaration(JsonObjectConst r,std::string &error) {
    const auto fail=[&](const char *reason){error=reason;return false;};
    if(r["contract_version"]!=ENDPOINT_CONTRACT_VERSION)return fail("contract_version must be 2");
    const std::string direction=r["direction"]|"",protocol=r["protocol"]|"";
    if(direction!="in"&&direction!="out")return fail("direction must be in or out");
    if(protocol!="http-get"&&protocol!="http-post"&&protocol!="ble-json")return fail("unsupported protocol");
    for(JsonPairConst field:r) {
        const std::string key=field.key().c_str();
        if(key!="contract_version"&&key!="direction"&&key!="protocol"&&key!="endpoint_uri"&&key!="path"&&key!="secret_key"&&key!="request"&&key!="returns"&&key!="arguments"&&key!="command_field"&&key!="poll_interval_seconds"&&key!="flood_control_seconds"&&key!="stale_after_seconds"&&key!="response"&&key!="ble"&&key!="response_function") return fail("unknown declaration field");
    }
    if(!r["response_function"].isUnbound()&&(direction!="in"||!r["response_function"].is<const char*>()||!identifier(r["response_function"]|"")))return fail("Response function applies only to an IN endpoint and must be a function ID");
    if(!fieldsValid(r["returns"])||!fieldsValid(r["arguments"]))return fail("invalid business field or argument declarations");
    for(const char *key:{"poll_interval_seconds","flood_control_seconds","stale_after_seconds"})if(!r[key].isUnbound()&&(!r[key].is<uint32_t>()||r[key].as<uint32_t>()>86400U||(std::string(key)!="stale_after_seconds"&&r[key].as<uint32_t>()>3600U)))return fail("invalid endpoint timing");
    if(protocol=="ble-json"&&direction=="out") {
        JsonObjectConst ble=r["ble"].as<JsonObjectConst>();
        const std::string path=ble["path"]|"",key=ble["secret_key"]|"";
        if(ble.isNull()||ble.size()!=3||!identifier(ble["connection_id"]|"")||path.size()<2||path.size()>65||path[0]!='/'||!identifier(path.c_str()+1)||key.empty()||key.size()>128)return fail("Invalid BLE connection, remote path or endpoint key");
        if(!r["endpoint_uri"].isUnbound()||r["request"]["headers"].size())return fail("BLE does not use HTTP URLs or headers");
    } else if(!r["ble"].isUnbound())return fail("BLE connection settings apply only to BLE OUT endpoints");
    if(protocol=="ble-json"&&direction=="in"&&measureJson(r["response"])>320)return fail("BLE response exceeds 320 bytes");
    if(direction=="out") {
        JsonVariantConst headers=r["request"]["headers"];
        if(!headers.isUnbound()&&(!headers.is<JsonObjectConst>()||headers.size()>8||measureJson(headers)>1024))return fail("invalid HTTP headers");
        for(JsonPairConst header:headers.as<JsonObjectConst>()) {
            std::string name=header.key().c_str(),lower=name;
            for(char &c:lower)if(c>='A'&&c<='Z')c+=32;
            if(name.empty()||name.size()>64||lower=="host"||lower=="connection"||lower=="content-length"||lower=="content-type"||lower=="transfer-encoding"||!header.value().is<const char *>()||strlen(header.value().as<const char *>())>256)return fail("reserved or invalid HTTP header");
            for(unsigned char c:name)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return fail("invalid HTTP header name");
            for(const char *c=header.value().as<const char *>();*c;++c)if(static_cast<unsigned char>(*c)<32||*c==127)return fail("invalid HTTP header value");
            for(JsonPairConst other:headers.as<JsonObjectConst>()) {
                std::string candidate=other.key().c_str();if(candidate==name)continue;
                for(char &c:candidate)if(c>='A'&&c<='Z')c+=32;
                if(candidate==lower)return fail("duplicate HTTP header");
            }
        }
        const std::string uri=r["endpoint_uri"]|"";
        if(protocol!="ble-json"&&(uri.size()<=7||uri.size()>256||uri.rfind("http://",0)!=0))return fail("invalid HTTP endpoint URI");
        for(unsigned char c:uri)if(c<=32)return fail("invalid URI whitespace");
        if(!r["path"].isUnbound()||!r["secret_key"].isUnbound()||!r["response"].isUnbound())return fail("OUT cannot declare incoming route credentials or response");
        const char *command=r["command_field"]|"";
        if(!r["command_field"].isUnbound()&&(!identifier(command)||!strcmp(command,"controller_time")||!r["arguments"][command].is<const char *>()||!strcmp(r["arguments"][command]|"","string")))return fail("command field must name a numeric/bool argument");
        if(r["poll_interval_seconds"].as<unsigned>()) {
            if(!r["returns"].size())return fail("Automatic acquisition requires business fields");
            JsonDocument merged;std::string message;
            if(!endpointArguments(r,JsonObjectConst(),merged,message))return fail("Automatic polling cannot supply every required argument");
        }
    } else {
        const std::string path=r["path"]|"",secret=r["secret_key"]|"";
        if(path.size()<2||path.size()>65||path[0]!='/'||!identifier(path.c_str()+1)||path=="/health"||path=="/api")return fail("invalid or reserved incoming path");
        if(secret.empty()||secret.size()>128)return fail("incoming endpoint requires a secret key (1-128 bytes)");
        if(!r["endpoint_uri"].isUnbound()||!r["command_field"].isUnbound()||!r["request"].isUnbound()||r["arguments"].size()||r["poll_interval_seconds"].as<unsigned>())return fail("IN accepts cached business fields; outgoing request settings do not apply");
        if(!staticObject(r["response"]))return fail("response must be a flat JSON object, at most 2048 bytes");
        if(!r["response"]["accepted"].isUnbound()||!r["response"]["sample_sequence"].isUnbound())return fail("response contains reserved acknowledgement fields");
    }
    return true;
}
bool endpointValues(JsonObjectConst fields,JsonObjectConst input,JsonDocument &output,bool exact) {
    output.clear();
    if(input.isNull() || (exact&&input.size()!=fields.size()))return false;
    JsonObject next=output.to<JsonObject>();
    for(JsonPairConst field:fields)if(!typeMatches(field.value()|"",input[field.key()])||!next[field.key()].set(input[field.key()]))return false;
    return !output.overflowed();
}
bool endpointArguments(JsonObjectConst declaration,JsonObjectConst supplied,JsonDocument &output,std::string &error) {
    if(!supplied.isNull())for(JsonPairConst field:supplied)if(declaration["arguments"][field.key()].isUnbound()){error="Unknown invocation argument";return false;}
    output.clear();JsonObject merged=output.to<JsonObject>();
    JsonObjectConst request=declaration["request"].as<JsonObjectConst>();
    for(JsonPairConst field:supplied) {
        bool configured=!request["additional_json"][field.key()].isUnbound()||(std::string(field.key().c_str())=="controller_time"&&(request["include_controller_time"]|false));
        for(JsonVariantConst mapping:request["sensor_mappings"].as<JsonArrayConst>())if((mapping["include"]|true)&&std::string(mapping["field"]|"")==field.key().c_str())configured=true;
        if(configured){error="Invocation cannot override a configured argument";return false;}
    }
    for(JsonPairConst field:request["additional_json"].as<JsonObjectConst>())merged[field.key()].set(field.value());
    for(JsonPairConst field:supplied)merged[field.key()].set(field.value());
    for(JsonPairConst field:declaration["arguments"].as<JsonObjectConst>()) {
        if(merged[field.key()].isUnbound()) {
            bool mapped=false;
            for(JsonVariantConst mapping:request["sensor_mappings"].as<JsonArrayConst>())if((mapping["include"]|true)&&std::string(mapping["field"]|"")==field.key().c_str())mapped=true;
            if(std::string(field.key().c_str())=="controller_time"&&(request["include_controller_time"]|false))mapped=true;
            if(mapped)continue;
        } else if(typeMatches(field.value()|"",merged[field.key()]))continue;
        error="Missing or invalid required argument: "+std::string(field.key().c_str());return false;
    }
    return !output.overflowed();
}
bool endpointCanBindActuator(JsonObjectConst declaration) {
    const char *command=declaration["command_field"]|"";
    if(std::string(declaration["direction"]|"")!="out"||!*command)return false;
    JsonDocument supplied,merged;const std::string type=declaration["arguments"][command]|"";
    if(type=="bool")supplied[command]=false;else if(type=="int")supplied[command]=0;else if(type=="float")supplied[command]=0.0;else return false;
    std::string error;return endpointArguments(declaration,supplied.as<JsonObjectConst>(),merged,error);
}
bool endpointSecretMatches(const char *expected,const char *supplied) {
    const size_t a=expected?strlen(expected):0,b=supplied?strlen(supplied):0;
    unsigned difference=unsigned(a^b);if(!a||a>128||b>128)return false;
    for(size_t i=0;i<128;++i)difference|=unsigned(i<a?expected[i]:0)^unsigned(i<b?supplied[i]:0);
    return difference==0;
}
bool validateEndpointPolicies(JsonObjectConst configuration,JsonArrayConst capabilities,std::string &error) {
    for(JsonPairConst control:configuration["app_configuration"]["controls"].as<JsonObjectConst>())for(JsonPairConst policy:control.value()["channelPolicies"].as<JsonObjectConst>()) {
        const std::string name=policy.value()|"";
        JsonObjectConst settings=control.value()["inlineConfigurations"][policy.key()];
        if(name=="threshold_rules"&&!validInputFailurePolicy(settings)){error="Invalid threshold input-failure policy";return false;}
        if(name=="slave"){error="Slave policy is retired";return false;}
        if(name!="resource_value"&&name!="threshold_rules")continue;
        if(name=="threshold_rules") {
            const double low=settings["lowThreshold"]|NAN,high=settings["highThreshold"]|NAN;
            const std::string lo=settings["lowAction"]|"",hi=settings["highAction"]|"";
            if(!std::isfinite(low)||!std::isfinite(high)||low>=high||(lo!="on"&&lo!="off")||(hi!="on"&&hi!="off")){error="Invalid threshold policy";return false;}
        }
        JsonObjectConst selectedChannel;
        for(JsonObjectConst cap:capabilities)if(std::string(cap["id"]|"")==control.key().c_str()&&std::string(cap["kind"]|"actuator")=="actuator")for(JsonObjectConst channel:cap["channels"].as<JsonArrayConst>())if(std::string(channel["id"]|"")==policy.key().c_str())selectedChannel=channel;
        bool supported=false;for(JsonVariantConst candidate:selectedChannel["supportedPolicies"].as<JsonArrayConst>())if(std::string(candidate|"")==name)supported=true;
        if(selectedChannel.isNull()||!supported){error="Policy targets a missing or unsupported actuator channel";return false;}
        if(name=="resource_value") {
            JsonObjectConst source=settings["source"];const char *id=source["resource_id"]|"",*field=source["return_field"]|"";
            const std::string type=!strncmp(id,"function:",9)?(configuration["functions"][id+9]["returns"][field]|""):(configuration["user_resources"][id]["returns"][field]|"");
            double safe=settings["safe_value"]|NAN;
            if(source.size()!=2||!*id||!*field||type!="float"||!std::isfinite(safe)||safe<0||safe>1){error="Resource-value policy requires a float source and a safe command from 0 to 1";return false;}
            continue;
        }
        if(settings["resource_id"].isUnbound())continue; // Sensor references are checked by proposed topology validation.
        const char *id=settings["resource_id"]|"",*field=settings["return_field"]|"";
        const std::string type=configuration["user_resources"][id]["returns"][field]|"";
        if(!*id||!*field||(type!="float"&&type!="int"&&type!="bool")){error="Actuator policy requires an existing numeric/bool endpoint field";return false;}
        JsonObjectConst channel;
        for(JsonObjectConst cap:capabilities)if(std::string(cap["id"]|"")==control.key().c_str())for(JsonObjectConst candidate:cap["channels"].as<JsonArrayConst>())if(std::string(candidate["id"]|"")==policy.key().c_str())channel=candidate;
        if(channel.isNull()){error="Endpoint policy targets a missing actuator channel";return false;}
    }
    return true;
}
}
