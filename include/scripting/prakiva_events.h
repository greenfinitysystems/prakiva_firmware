#pragma once
#include <ArduinoJson.h>
#include <cmath>
#include <cstring>
#include <cctype>
#include <string>
#include "core/prakiva_psram_allocator.h"

namespace prakiva {
// Owned by the prepared snapshot runtime. No task, queue or consumable event flags.
class EventRuntime {
    JsonDocument declarations{psramJsonAllocator()}, state{psramJsonAllocator()}, stagedState{psramJsonAllocator()};
    static bool number(JsonVariantConst v) { return !v.is<bool>() && v.is<double>() && std::isfinite(v.as<double>()); }
    static bool identifier(const char *id) {
        if(!id||!*id||strlen(id)>64||!(isalpha(static_cast<unsigned char>(*id))||*id=='_'))return false;
        for(const char *p=id;*p;++p)if(!(isalnum(static_cast<unsigned char>(*p))||*p=='_'))return false;
        return strcmp(id,"__proto__")&&strcmp(id,"prototype")&&strcmp(id,"constructor");
    }
    static bool text(JsonVariantConst value) {return value.is<const char*>()&&value.as<JsonString>().size()==strlen(value.as<const char*>());}
    static bool idValue(JsonVariantConst value) {return text(value)&&identifier(value.as<const char*>());}
public:
    bool retainUnchanged(const EventRuntime &previous,JsonObjectConst lastImage=JsonObjectConst()) {
        for(JsonPairConst event:declarations.as<JsonObjectConst>()) {
            if(event.value()==previous.declarations[event.key()]&&!previous.state[event.key()].isUnbound())state[event.key()].set(previous.state[event.key()]);
            else if(event.value()["kind"]=="in_received") {
                JsonVariantConst sequence=lastImage["status"]["endpoints"][event.value()["endpoint_id"].as<const char*>()]["sequence"];
                if(sequence.is<uint32_t>())state[event.key()]["sequence"]=sequence;
            }
        }
        return !state.overflowed();
    }
    bool prepare(JsonObjectConst config,JsonObjectConst product,std::string &error) {
        JsonVariantConst raw=config["events"];
        if(!raw.isUnbound()&&(!raw.is<JsonObjectConst>()||raw.size()>24)){error="Events must be an object with at most 24 declarations";return false;}
        for(JsonPairConst pair:raw.as<JsonObjectConst>()) {
            const char *id=pair.key().c_str();JsonObjectConst d=pair.value();const char *kind=d["kind"]|"";
            if(!identifier(id)||pair.key().size()!=strlen(id)||d.isNull()||!text(d["kind"])){error="Invalid event ID or declaration";return false;}
            const bool threshold=!strcmp(kind,"threshold"), incoming=!strcmp(kind,"in_received"), cycle=!strcmp(kind,"cycles"), schedule=!strcmp(kind,"schedule");
            if(!threshold&&!incoming&&!cycle&&!schedule){error="Unknown event kind";return false;}
            for(JsonPairConst field:d) {
                const char *key=field.key().c_str();
                bool allowed=!strcmp(key,"kind")||!strcmp(key,"name")||(threshold&&(!strcmp(key,"source")||!strcmp(key,"condition")||!strcmp(key,"threshold")||!strcmp(key,"rearm")||!strcmp(key,"fire_initial")))||(incoming&&!strcmp(key,"endpoint_id"))||(cycle&&!strcmp(key,"every"))||(schedule&&(!strcmp(key,"minute_of_day")||!strcmp(key,"weekdays")));
                if(!allowed){error="Unknown event setting";return false;}
            }
            if(!d["name"].isUnbound()&&(!d["name"].is<const char*>()||d["name"].as<JsonString>().size()>80)){error="Invalid event name";return false;}
            if(threshold) {
                const bool above=d["condition"]=="above",below=d["condition"]=="below";
                if((!above&&!below)||!number(d["threshold"])||!number(d["rearm"])||(above?d["rearm"].as<double>()>d["threshold"].as<double>():d["rearm"].as<double>()<d["threshold"].as<double>())||(!d["fire_initial"].isUnbound()&&!d["fire_initial"].is<bool>())){error="Invalid threshold/rearm settings";return false;}
                JsonObjectConst source=d["source"];const char *type=source["kind"]|"",*sourceId=source["id"]|"",*field=source["field"]|"";
                if(source.isNull()||!idValue(source["id"])||source.size()!=3||!idValue(source["field"])||!text(source["kind"])){error="Invalid event source";return false;}
                bool exists=false;
                if(!strcmp(type,"sensor")) {for(JsonObjectConst c:product["components"].as<JsonArrayConst>())if(c["id"]==sourceId&&c["component_type"]=="sensor"&& !strcmp(field,"value"))exists=true;}
                else if(!strcmp(type,"function")){JsonVariantConst t=config["functions"][sourceId]["returns"][field];exists=t=="float"||t=="int";}
                else if(!strcmp(type,"endpoint")){JsonVariantConst t=config["user_resources"][sourceId]["returns"][field];exists=t=="float"||t=="int";}
                if(!exists){error=std::string("Missing or nonnumeric event source: ")+id;return false;}
            }
            if(incoming) {
                const char *endpoint=d["endpoint_id"]|"";
                if(!idValue(d["endpoint_id"])||config["user_resources"][endpoint]["direction"]!="in"){error="IN event requires one declared IN endpoint";return false;}
                for(JsonPairConst other:raw.as<JsonObjectConst>())if(strcmp(other.key().c_str(),id)&&other.value()["kind"]=="in_received"&&other.value()["endpoint_id"]==endpoint){error="An IN endpoint can have only one received event";return false;}
            }
            if(cycle&&(!d["every"].is<uint32_t>()||!d["every"].as<uint32_t>())){error="Cycle interval must be a positive integer";return false;}
            if(schedule) {
                if(!d["minute_of_day"].is<unsigned>()||d["minute_of_day"].as<unsigned>()>=1440||!d["weekdays"].is<JsonArrayConst>()||!d["weekdays"].size()||d["weekdays"].size()>7){error="Schedule needs a time and weekdays (Monday=1)";return false;}
                unsigned mask=0;for(JsonVariantConst day:d["weekdays"].as<JsonArrayConst>()){unsigned n=day|0U;if(!day.is<unsigned>()||n<1||n>7||(mask&(1U<<n))){error="Invalid/duplicate schedule weekday";return false;}mask|=1U<<n;}
            }
        }
        for(JsonPairConst control:config["app_configuration"]["controls"].as<JsonObjectConst>())for(JsonPairConst p:control.value()["channelPolicies"].as<JsonObjectConst>())if(p.value()=="event_control") {
            JsonObjectConst settings=control.value()["inlineConfigurations"][p.key()];
            const char *flip=settings["flip_event"]|"",*flop=settings["flop_event"]|"";
            if(!idValue(settings["flip_event"])||raw[flip].isUnbound()||(*flop&&(!idValue(settings["flop_event"])||raw[flop].isUnbound()))||(!settings["flop_event"].isUnbound()&&!text(settings["flop_event"]))){error="Event policy references a missing event";return false;}
            for(const char *key:{"flip_value","flop_value","initial_value"})if(!number(settings[key])||settings[key].as<double>()<0||settings[key].as<double>()>1){error="Event policy values must be finite 0-1";return false;}
            if(*flop&&!strcmp(flip,flop)){error="Flip and flop must be different events";return false;}
        }
        if(!declarations.set(raw.isUnbound()?JsonVariantConst():raw)||declarations.overflowed()){if(!raw.isUnbound()){error="Event allocation failed";return false;}}
        state.clear();return true;
    }
    void evaluate(JsonDocument &document) {
        JsonObject image=document.as<JsonObject>();
        JsonObject output=image["events"].to<JsonObject>();
        stagedState.clear();const bool staged=stagedState.set(state);
        for(JsonPairConst pair:declarations.as<JsonObjectConst>()) {
            const char *id=pair.key().c_str();JsonObjectConst d=pair.value();JsonObject s=stagedState[id].is<JsonObject>()?stagedState[id].as<JsonObject>():stagedState[id].to<JsonObject>();
            JsonObject event=output[id].to<JsonObject>();bool flag=false,valid=true;
            if(d["kind"]=="threshold") {
                JsonObjectConst source=d["source"];const char *collection=source["kind"]=="sensor"?"sensors":source["kind"]=="function"?"functions":"resources";
                JsonVariantConst value=image[collection][source["id"].as<const char*>()][source["field"].as<const char*>()];
                valid=number(value)&&(source["kind"]!="sensor"||image["sensors"][source["id"].as<const char*>()]["valid"]==true);
                if(valid) {
                    const double n=value.as<double>();const bool above=d["condition"]=="above",condition=above?n>d["threshold"].as<double>():n<d["threshold"].as<double>();
                    bool armed=s["armed"]|true;
                    if(s["known"]!=true) {s["known"]=true;if(d["fire_initial"]==false&&condition)armed=false;}
                    if(armed&&condition){flag=true;armed=false;}
                    else if(!armed&&(above?n<=d["rearm"].as<double>():n>=d["rearm"].as<double>()))armed=true;
                    s["armed"]=armed;event["data"]["value"]=n;
                }
            } else if(d["kind"]=="in_received") {
                JsonObjectConst status=image["status"]["endpoints"][d["endpoint_id"].as<const char*>()];valid=status["sequence"].is<uint32_t>();
                if(valid){uint32_t sequence=status["sequence"]|0U;flag=sequence!=(s["sequence"]|0U);s["sequence"]=sequence;if(flag)event["data"].set(image["resources"][d["endpoint_id"].as<const char*>()]);}
            } else if(d["kind"]=="cycles") {uint64_t cycle=(s["cycle"]|uint64_t(0))+1;s["cycle"]=cycle;flag=cycle%d["every"].as<uint32_t>()==0;event["data"]["cycle"]=cycle;}
            else {
                JsonObjectConst clock=image["clock"];valid=clock["valid"]==true;
                if(valid){uint64_t minute=(clock["unix"]|uint64_t(0))/60;unsigned tod=(clock["hour"]|0U)*60+(clock["minute"]|0U);bool day=false;for(JsonVariantConst n:d["weekdays"].as<JsonArrayConst>())if(n==clock["weekday"])day=true;
                    // No catch-up or replay after a backwards clock adjustment.
                    flag=s["known"]==true&&minute>(s["minute"]|uint64_t(0))&&minute-(s["minute"]|uint64_t(0))<=1&&day&&tod==d["minute_of_day"].as<unsigned>();
                    s["known"]=true;if(minute>(s["minute"]|uint64_t(0)))s["minute"]=minute;event["data"]["unix"]=clock["unix"];
                } else s["known"]=false;
            }
            event["flag"]=flag;event["valid"]=valid;
        }
        if(!staged||stagedState.overflowed()||document.overflowed()) {
            for(JsonPair p:output){p.value()["flag"]=false;p.value()["valid"]=false;}
        } else {using std::swap;swap(state,stagedState);}
    }
};
}
