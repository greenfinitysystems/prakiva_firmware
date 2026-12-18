// Executes the published examples through the actual production Lua sandbox.
// Synthetic host callbacks only: no GPIO, networking, controller or app changes.
#include "scripting/prakiva_lua_engine.h"
#include <ArduinoJson.h>
#include <chrono>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cmath>
using namespace prakiva;
struct Host {
    JsonDocument image;
    std::vector<std::string> paths{ "" };
    std::vector<double> commands;
    unsigned actions=0;
};
uint64_t nowUs(){return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
void *resizeMemory(void *p,size_t n){if(!n){free(p);return nullptr;}return realloc(p,n);}
bool readImage(void *context,unsigned handle,const char *key,ScriptValue &v){
    auto &h=*static_cast<Host *>(context);if(handle>=h.paths.size())return false;
    std::string path=h.paths[handle];JsonVariantConst node=h.image.as<JsonVariantConst>();
    std::stringstream parts(path);std::string part;
    while(std::getline(parts,part,'.'))if(!part.empty())node=node[part];
    if(!strcmp(key,"value")&&node["valid"].is<bool>()&&!node["valid"].as<bool>())return false;
    node=node[key];if(node.isUnbound()||node.isNull())return false;
    if(node.is<JsonObjectConst>()) {v.type=ScriptType::Object;h.paths.push_back(path.empty()?key:path+"."+key);v.object=unsigned(h.paths.size()-1);}
    else if(node.is<bool>()){v.type=ScriptType::Bool;v.boolean=node.as<bool>();}
    else if(node.is<const char *>()){v.type=ScriptType::String;strncpy(v.text,node.as<const char *>(),128);}
    else {v.type=ScriptType::Float;v.number=node.as<double>();}
    return true;
}
bool command(void *context,const char *cap,const char *channel,double value){
    auto &h=*static_cast<Host *>(context);
    if(strcmp(cap,"heater")||strcmp(channel,"output"))return false;
    h.commands.push_back(value);return true;
}
const char *action(void *context,const char *endpoint,const char *args){
    if(strcmp(endpoint,"notify"))return "Unexpected endpoint";
    JsonDocument d;if(deserializeJson(d,args)||d["value"]!=true)return "Invalid argument";
    ++static_cast<Host *>(context)->actions;return nullptr;
}
std::string load(const char *name){std::ifstream f(std::string("docs/developer-handbook/examples/")+name);if(!f.good())throw std::runtime_error("Missing example");std::stringstream s;s<<f.rdbuf();return s.str();}
void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
ScriptHost callbacks(Host &h){return {&h,readImage,nowUs,resizeMemory,nullptr,command,action};}
void reset(Host &h){
    h.image.clear();h.paths={""};h.commands.clear();h.actions=0;
    h.image["clock"]["valid"]=true;h.image["clock"]["unix"]=1797321600;
    h.image["clock"]["hour"]=23;h.image["clock"]["minute"]=0;
    for(const char *id:{"water_distance_sensor_driver","ambient_temperature_sensor_driver","water_temperature_sensor_driver"}){h.image["sensors"][id]["value"]=25.0;h.image["sensors"][id]["valid"]=true;}
    for(const char *id:{"led_input","enable_input"})h.image["status"]["endpoints"][id]["valid"]=true;
    h.image["resources"]["led_input"]["value"]=1.7;
    h.image["resources"]["enable_input"]["value"]=true;
}
int main(){try{
    unsigned cases=0;
    struct Definition {const char *file;std::vector<const char *> fields;bool boolean;};
    const Definition defs[]={
        {"constant.lua",{"value"},false},{"remote_environment.lua",{"temperature","humidity"},false},
        {"water_volume.lua",{"height","litres"},false},{"endpoint_command.lua",{"command"},false},
        {"boolean_command.lua",{"command"},false},{"working_window.lua",{"active"},true},
        {"combine_sensors.lua",{"mean","spread"},false}};
    for(const auto &d:defs){
        Host host;reset(host);LuaFunctionEngine engine(callbacks(host));char error[129]{};auto source=load(d.file);
        require(engine.compile(0,source.c_str(),error,sizeof(error)),error);ScriptField fields[16];
        for(size_t i=0;i<d.fields.size();++i){strcpy(fields[i].name,d.fields[i]);fields[i].type=d.boolean?ScriptType::Bool:ScriptType::Float;}
        engine.beginImage();ScriptResult result;require(engine.evaluate(0,fields,d.fields.size(),result),result.error);++cases;
        if(!strcmp(d.file,"constant.lua"))require(result.values[0].number==25,"Constant result");
        if(!strcmp(d.file,"remote_environment.lua")){require(result.values[0].number>=20&&result.values[0].number<=35,"Temperature range");require(result.values[1].number>=35&&result.values[1].number<=75,"Humidity range");}
        if(!strcmp(d.file,"water_volume.lua")){require(fabs(result.values[0].number-57.36)<1e-8,"Height units");require(fabs(result.values[1].number-172.72*45.72*57.36/1000)<1e-8,"Volume units");host.image["sensors"]["water_distance_sensor_driver"]["valid"]=false;engine.beginImage();require(!engine.evaluate(0,fields,d.fields.size(),result),"Invalid sensor must fail");++cases;}
        if(!strcmp(d.file,"combine_sensors.lua")){require(result.values[0].number==25&&result.values[1].number==0,"Statistics");}
        if(!strcmp(d.file,"working_window.lua")){require(result.values[0].boolean,"Midnight window");host.image["clock"]["valid"]=false;engine.beginImage();require(engine.evaluate(0,fields,1,result)&&!result.values[0].boolean,"Invalid clock fallback");++cases;}
        if(strstr(d.file,"command")){require(result.values[0].number==1,"Normalized command");for(const char *id:{"led_input","enable_input"}){host.image["status"]["endpoints"][id]["valid"]=false;host.image["resources"].remove(id);}engine.beginImage();require(engine.evaluate(0,fields,1,result)&&result.values[0].number==0,"Unreceived endpoint safe fallback");++cases;}
    }
    for(const char *file:{"blink.lua","wait_for_request.lua","notify.lua"}){
        Host host;reset(host);host.image["status"]["endpoints"]["led_input"]["valid"]=false;
        LuaFunctionEngine engine(callbacks(host));char error[129]{};auto source=load(file);require(engine.compile(0,source.c_str(),error,sizeof(error)),error);require(engine.startProcedure(0,error,sizeof(error)),error);
        int result=1;unsigned resumes=0;uint32_t wait=0;
        while(result==1&&resumes<10){result=engine.resumeProcedure(wait,error,sizeof(error));++resumes;if(resumes==1)host.image["status"]["endpoints"]["led_input"]["valid"]=true;}
        require(result==0,error);
        if(!strcmp(file,"blink.lua"))require(host.commands==std::vector<double>({1,0,1,0}),"Blink sequence");
        if(!strcmp(file,"wait_for_request.lua"))require(resumes==3&&host.commands==std::vector<double>({1,0}),"Yield and re-read");
        if(!strcmp(file,"notify.lua"))require(host.actions==1,"Action invocation");
        ++cases;
    }
    printf("%u example cases passed through production Lua sandbox; hardware/transport callbacks synthetic.\n",cases);return 0;
}catch(const std::exception &e){fprintf(stderr,"Example validation failed: %s\n",e.what());return 1;}}
