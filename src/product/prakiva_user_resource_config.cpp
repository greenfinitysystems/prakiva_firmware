#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_user_resource_config.h"
namespace prakiva {
namespace {
bool identifier(const String &s) {
    if (!s.length() || s.length() > 64) return false;
    for (size_t i=0; i<s.length(); ++i) {
        char c=s[i];
        if (!(c=='_' || (c>='a' && c<='z') || (c>='A' && c<='Z') || (i && c>='0' && c<='9'))) return false;
    }
    return true;
}
bool protocolSupported(const String &p) { return p=="http-get" || p=="http-post"; }
bool fail(String &error, const String &id, const char *reason) { error=String("User resource '")+id+"': "+reason; return false; }
}
bool validateUserResourceCapabilities(JsonVariantConst c, size_t productCount) {
    if (c.isUnbound()) return true;
    if (!c.is<JsonObjectConst>() || !c["max_instances"].is<unsigned int>() || !c["supported_protocols"].is<JsonArrayConst>()) return false;
    if (productCount > MAX_RESOURCE_INSTANCES || c["max_instances"].as<unsigned int>() > MAX_RESOURCE_INSTANCES-productCount) return false;
    JsonArrayConst protocols=c["supported_protocols"].as<JsonArrayConst>();
    if (protocols.size()==0 || protocols.size()>2) return false;
    bool get=false, post=false;
    for (JsonVariantConst p: protocols) {
        if (!p.is<const char *>()) return false;
        String name=p.as<String>();
        if (!protocolSupported(name)) return false;
        if (name=="http-get") { if(get) return false; get=true; }
        else { if(post) return false; post=true; }
    }
    return true;
}
bool validateUserResourceConfiguration(JsonObjectConst config, JsonVariantConst caps,
    const ResourceRegistry &resources, const ComponentRegistry &components, String &error, JsonArrayConst proposedComponents) {
    auto declared=[&](const char *id,bool sensor)->bool {
        if(!proposedComponents.isNull()) {for(JsonObjectConst c:proposedComponents)if(String(c["id"]|"")==id && (!sensor||String(c["component_type"]|"")=="sensor"))return true;return false;}
        auto *c=components.find(id);return c&&(!sensor||c->asSensorDriver());
    };
    JsonVariantConst value=config["user_resources"];
    if (value.isUnbound()) return true;
    if (!value.is<JsonObjectConst>()) { error="user_resources must be an object."; return false; }
    JsonObjectConst entries=value.as<JsonObjectConst>();
    if (!validateUserResourceCapabilities(caps,resources.productCount()) || entries.size() > (caps["max_instances"] | 0U)) { error="User resource capacity exceeded or unsupported."; return false; }
    for (JsonPairConst pair: entries) {
        String id=pair.key().c_str();
        if (!identifier(id) || resources.isProductResource(id.c_str()) || declared(id.c_str(),false)) return fail(error,id,"invalid or conflicting identifier");
        JsonObjectConst r=pair.value().as<JsonObjectConst>();
        if (r.isNull()) return fail(error,id,"expected object");
        for (JsonPairConst field:r) {
            String k=field.key().c_str();
            if(k!="direction" && k!="protocol" && k!="endpoint_uri" && k!="request" && k!="returns" && k!="command_field") return fail(error,id,"unknown declaration field");
        }
        String direction=r["direction"] | "", protocol=r["protocol"] | "", uri=r["endpoint_uri"] | "";
        if(direction!="in" && direction!="out") return fail(error,id,"direction must be in or out");
        bool supported=false;
        for(JsonVariantConst p:caps["supported_protocols"].as<JsonArrayConst>()) if(protocol==p.as<String>()) supported=true;
        if(!supported) return fail(error,id,"unsupported protocol");
        if(!uri.startsWith("http://") || uri.length()<=7 || uri.length()>256) return fail(error,id,"invalid HTTP endpoint URI");
        for(size_t i=0;i<uri.length();++i) if(static_cast<unsigned char>(uri[i])<=32) return fail(error,id,"invalid URI whitespace");
        JsonVariantConst ret=r["returns"];
        if(direction=="in") {
            JsonObjectConst outputs=ret.as<JsonObjectConst>();
            if(outputs.isNull() || !outputs.size() || outputs.size()>16 || !r["command_field"].isUnbound()) return fail(error,id,"IN requires 1 to 16 named returns and no command field");
            for(JsonPairConst output:outputs) {
                String t=output.value() | "";
                if(!identifier(output.key().c_str()) || (t!="float" && t!="int" && t!="bool" && t!="string")) return fail(error,id,"invalid return name or type");
            }
        } else if(!ret.isUnbound()) return fail(error,id,"OUT must not declare returns");
        String command;
        if(!r["command_field"].isUnbound()) {
            command=r["command_field"] | "";
            if(direction!="out" || !identifier(command) || command=="controller_time") return fail(error,id,"invalid command field");
        }
        if(r["request"].isUnbound()) continue;
        JsonObjectConst req=r["request"].as<JsonObjectConst>();
        if(req.isNull() || measureJson(req)>2048) return fail(error,id,"invalid request or exceeds 2048 bytes");
        for(JsonPairConst f:req) { String k=f.key().c_str(); if(k!="include_controller_time" && k!="additional_json" && k!="sensor_mappings") return fail(error,id,"unknown request field"); }
        if(!req["include_controller_time"].isUnbound() && !req["include_controller_time"].is<bool>()) return fail(error,id,"invalid controller time flag");
        JsonVariantConst extra=req["additional_json"];
        if(!extra.isUnbound() && !extra.is<JsonObjectConst>()) return fail(error,id,"additional_json must be an object");
        for(JsonPairConst f:extra.as<JsonObjectConst>()) {
            String k=f.key().c_str();
            if(!k.length() || k=="controller_time" || k==command || f.value().isNull() || f.value().is<JsonObjectConst>() || f.value().is<JsonArrayConst>()) return fail(error,id,"invalid static argument");
        }
        JsonVariantConst maps=req["sensor_mappings"];
        if(!maps.isUnbound() && !maps.is<JsonArrayConst>()) return fail(error,id,"sensor_mappings must be an array");
        JsonArrayConst arr=maps.as<JsonArrayConst>();
        if(arr.size()>12) return fail(error,id,"too many sensor mappings");
        JsonDocument used{prakiva::psramJsonAllocator()};
        JsonObject fields=used.to<JsonObject>();
        for(JsonVariantConst m:arr) {
            if(!m.is<JsonObjectConst>() || !m["component_id"].is<const char *>() || !m["field"].is<const char *>() || (!m["include"].isUnbound() && !m["include"].is<bool>())) return fail(error,id,"invalid sensor mapping");
            String sensor=m["component_id"].as<String>(), field=m["field"].as<String>();
            if(!declared(sensor.c_str(),true) || field.length()>80) return fail(error,id,"unknown sensor or invalid field");
            if(!(m["include"] | true)) continue;
            if(!field.length() || field=="controller_time" || field==command || !extra[field.c_str()].isUnbound() || !fields[field.c_str()].isUnbound()) return fail(error,id,"duplicate or reserved argument field");
            fields[field.c_str()]=true;
            if(used.overflowed()) return fail(error,id,"argument validation allocation failed");
        }
    }
    return true;
}
}
