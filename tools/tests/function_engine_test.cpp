#ifdef NDEBUG
#undef NDEBUG
#endif
#include "scripting/prakiva_lua_engine.h"
#include "scripting/prakiva_process_image.h"
#include "scripting/prakiva_sensor_source_migration.h"
#include "product/prakiva_user_components.h"
#include "product/prakiva_channel_contract.h"
#include "core/prakiva_history_columns.h"
#include "core/prakiva_json.h"
#include "scheduler/prakiva_actuator_target.h"
#include <fstream>
#include <sstream>
#include <chrono>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
using namespace prakiva;
uint64_t now() {return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
void *resize(void *ptr,size_t n) {if(!n){free(ptr);return nullptr;}return realloc(ptr,n);}
bool read(void *,unsigned object,const char *key,ScriptValue &v) {
    if(object==0 && !strcmp(key,"status")){v.type=ScriptType::Object;v.object=5;return true;}
    if(object==5 && !strcmp(key,"endpoints")){v.type=ScriptType::Object;v.object=6;return true;}
    if(object==6 && !strcmp(key,"incoming")){v.type=ScriptType::Object;v.object=7;return true;}
    if(object==7 && (!strcmp(key,"valid")||!strcmp(key,"received")||!strcmp(key,"busy"))){v.type=ScriptType::Bool;v.boolean=false;return true;}
    if(object==7 && !strcmp(key,"state")){v.type=ScriptType::String;strcpy(v.text,"IDLE");return true;}
    if(object==0 && !strcmp(key,"resources")){v.type=ScriptType::Object;v.object=3;return true;}
    if(object==3 && !strcmp(key,"local:ph_sensor_driver")){v.type=ScriptType::Object;v.object=4;return true;}
    if(object==4 && !strcmp(key,"value")){v.type=ScriptType::Float;v.number=7.25;return true;}
    if(object==0 && !strcmp(key,"sensors")){v.type=ScriptType::Object;v.object=1;return true;}
    if(object==1 && !strcmp(key,"water")){v.type=ScriptType::Object;v.object=2;return true;}
    if(object==2 && !strcmp(key,"value")){v.type=ScriptType::Float;v.number=26.5;return true;}
    if(object==2 && !strcmp(key,"valid")){v.type=ScriptType::Bool;v.boolean=true;return true;}
    return false;
}
class CountingAllocator:public ArduinoJson::Allocator {
public:
    size_t calls=0;
    void *allocate(size_t size)override{++calls;return malloc(size);}
    void deallocate(void *ptr)override{free(ptr);}
    void *reallocate(void *ptr,size_t size)override{++calls;return realloc(ptr,size);}
};
bool commandRead(void *context,unsigned object,const char *key,ScriptValue &value) {
    if(object==0&&!strcmp(key,"resources")){value.type=ScriptType::Object;value.object=1;return true;}
    if(object==1&&!strcmp(key,"feed")){value.type=ScriptType::Object;value.object=2;return true;}
    if(object==2&&!strcmp(key,"value")){auto input=static_cast<JsonDocument *>(context)->as<JsonVariantConst>();value.type=input.is<bool>()?ScriptType::Bool:ScriptType::Float;value.boolean=input.as<bool>();value.number=input.as<double>();return true;}
    return false;
}
int main() {
    {
        JsonDocument board, config, composed;
        std::ifstream file("products/bare/product.json");assert(file.good());assert(!deserializeJson(board,file));
        auto actuator=config["user_actuators"]["led"].to<JsonObject>();
        actuator["capability_id"]="led";actuator["name"]="LED";actuator["unit"]="";actuator["min"]=0;actuator["max"]=1;actuator["safe_value"]=0;actuator["value_type"]="binary";
        actuator["hardware"]["driver"]="BinaryActuatorDriver";actuator["hardware"]["resources"]["output"]="gpio_16";
        std::string error;
        const auto accepts=[&](){composed.set(board);return composeUserComponentsDocument(config.as<JsonObjectConst>(),composed,error);};
        assert(accepts());assert(composed["components"][0]["driver"]=="BinaryActuatorDriver");
        actuator["hardware"]["resources"]["output"]="gpio_48";assert(!accepts());
        actuator["hardware"]["resources"]["output"]="gpio_16";
        actuator["hardware"]["settings"]["active_low"]="yes";assert(!accepts());actuator["hardware"].remove("settings");
        config["user_actuators"]["alias"].set(actuator);config["user_actuators"]["alias"]["capability_id"]="alias";assert(accepts());
        config["user_actuators"]["alias"]["hardware"]["settings"]["active_low"]=true;assert(!accepts());config["user_actuators"].remove("alias");
        auto sensor=config["user_sensors"]["button"].to<JsonObject>();sensor["capability_id"]="button";sensor["name"]="Button";sensor["unit"]="";sensor["min"]=0;sensor["max"]=1;
        sensor["hardware"]["driver"]="DigitalInputDriver";sensor["hardware"]["resources"]["data"]="gpio_16";assert(!accepts());
        sensor["hardware"]["resources"]["data"]="gpio_17";assert(accepts());assert(composed["components"][0]["source_editable"]==false);
        config["sensor_sources"]["button"]["resource_id"]="local:button";config["sensor_sources"]["button"]["return_field"]="value";assert(accepts());
        config["sensor_sources"]["button"]["resource_id"]="local:missing";assert(!accepts());config.remove("sensor_sources");
        sensor["hardware"]["driver"]="AdcInputDriver";sensor["hardware"]["resources"]["data"]="gpio_47";assert(!accepts());sensor["hardware"]["resources"]["data"]="gpio_17";assert(accepts());
        actuator["value_type"]="analog";actuator["hardware"]["driver"]="PwmActuatorDriver";board["hardware_capabilities"]["max_pwm_outputs"]=0;assert(!accepts());board["hardware_capabilities"]["max_pwm_outputs"]=1;assert(accepts());
        config["user_resources"]["feed"]["response_function"]="environment";assert(!accepts());
        config["functions"]["environment"]["returns"]["temperature"]="float";assert(accepts());
        config["functions"]["environment"]["returns"]["accepted"]="bool";assert(!accepts());
        puts("Hardware catalogue: declared pins/roles, typed settings, fixed sensor source, shared output compatibility, PWM limit and snapshot reply references passed.");
    }

    assert(sampleUsable(true,true,100,100,15));assert(!sampleUsable(true,true,115,100,15));
    assert(sampleUsable(true,true,uint64_t(1)<<40,0,0));assert(sampleUsable(true,false,uint64_t(1)<<40,0,15));
    assert(!sampleUsable(false,false,100,0,0));assert(!sampleUsable(true,true,(uint64_t(1)<<32)+100,0,15));
    assert(snapshotChildScope(0,0,"status")==5);
    assert(snapshotChildScope(5,5,"endpoints")==6);
    assert(snapshotChildScope(6,6,"incoming")==0);
    assert(!snapshotEndpointAccess(6,"incoming",false));assert(snapshotEndpointAccess(6,"incoming",true));
    assert(!snapshotEndpointAccess(6,"local:incoming",false));assert(snapshotEndpointAccess(3,"local:incoming",false));
    {
        std::ifstream file("tools/tests/channel-contract-cases.json");std::stringstream bytes;bytes<<file.rdbuf();JsonDocument cases;assert(!deserializeJson(cases,bytes.str()));
        for(JsonObjectConst test:cases.as<JsonArrayConst>()) {
            JsonDocument config;config.set(test["input"]);std::string error;
            if(test["valid"]==false){assert(!migrateChannelCommands(config.as<JsonObject>(),test["product"],error));assert(error.find("range is too small")!=std::string::npos);continue;}
            assert(migrateChannelCommands(config.as<JsonObject>(),test["product"],error));
            if(config.as<JsonVariantConst>()!=test["expected"]){std::string actual;serializeJson(config,actual);fprintf(stderr,"Channel migration mismatch in %s: %s\n",test["name"]|"",actual.c_str());return 1;}
            std::string first;serializeJson(config,first);assert(migrateChannelCommands(config.as<JsonObject>(),test["product"],error));std::string second;serializeJson(config,second);assert(first==second);
            JsonDocument input;LuaFunctionEngine engine({&input,commandRead,now,resize});char message[129]{};
            JsonObjectConst definition=config["functions"].as<JsonObjectConst>().begin()->value();
            assert(engine.compile(0,definition["source"],message,sizeof(message)));
            ScriptField field;strcpy(field.name,"command");
            for(JsonObjectConst sample:test["samples"].as<JsonArrayConst>()){input.set(sample["value"]);engine.beginImage();ScriptResult result;assert(engine.evaluate(0,&field,1,result));assert(fabs(result.values[0].number-sample["command"].as<double>())<1e-9);}
            // A full library fails explicitly instead of silently replacing user functions.
            config.set(test["input"]);for(unsigned i=0;i<16;++i)config["functions"][std::string("existing_")+std::to_string(i)]["source"]="return {value=1}";
            assert(!migrateChannelCommands(config.as<JsonObject>(),test["product"],error));
        }
        puts("Channel migration: shared wire fixtures, idempotence, preserved physical behavior through real Lua adapters, and capacity rejection passed.");
    }

    {
        JsonDocument config;
        {std::string id="native_sensor_with_a_long_identifier",unit="degrees";cacheSensorMetadata(config,id,unit);cacheActuatorMetadata(config,id);id[0]='X';unit[0]='Y';assert(config["sensor_units"]["native_sensor_with_a_long_identifier"]=="degrees");id.assign(200,'x');unit.assign(200,'y');}
        assert(config["sensor_units"]["native_sensor_with_a_long_identifier"]=="degrees");
        assert(config["actuator_ids"]["native_sensor_with_a_long_identifier"]==true);
        assert(config["local_resource_ids"]["native_sensor_with_a_long_identifier"]=="local:native_sensor_with_a_long_identifier");
        CountingAllocator cachedAllocator,previousAllocator;
        JsonDocument cached(&cachedAllocator),previous(&previousAllocator);
        updateLocalResourceSample(cached,"local:sensor",true,1,0);const size_t warmup=cachedAllocator.calls;
        for(unsigned i=0;i<1000;++i){updateLocalResourceSample(cached,"local:sensor",true,i,i/10.0);previous.clear();auto local=previous["local:sensor"].to<JsonObject>();local["valid"]=true;local["timestamp"]=i;local["value"]=i/10.0;}
        assert(cachedAllocator.calls==warmup);assert(previousAllocator.calls>cachedAllocator.calls);
        assert(cached["local:sensor"]["value"]==99.9);
        JsonDocument frozen;frozen.set(cached);
        updateLocalResourceSample(cached,"local:sensor",false,1001,999);assert(cached["local:sensor"]["value"].isUnbound());assert(cached["local:sensor"]["valid"]==false);
        assert(frozen["local:sensor"]["value"]==99.9);
        updateLocalResourceSample(cached,"local:sensor",true,1002,0);assert(cached["local:sensor"]["value"]==0);
        printf("Local image cache: owned metadata, frozen image and invalid/zero transitions passed; allocations across 1000 samples: %u rebuilt, %u reused.\n",unsigned(previousAllocator.calls),unsigned(warmup));
    }

    {
        // A valid deeply nested editor profile must survive a power-on read of
        // the complete document, not just a request/storage read during Apply.
        JsonDocument configuration,defaults,boot,product;
        configuration["functions"]["sample"]["source"]="return {value=42}";
        configuration["functions"]["sample"]["returns"]["value"]="float";
        JsonObject nested=configuration["app_configuration"]["controls"]["lighting"]["workspace"].to<JsonObject>();
        for(int i=0;i<14;++i)nested=nested["profile"].to<JsonObject>();
        nested["value"]=42;
        std::string bytes;serializeJson(configuration,bytes);
        assert(deserializeJson(defaults,bytes)==DeserializationError::TooDeep);
        assert(!parseConfigurationJson(boot,bytes));
        assert(boot["functions"]["sample"]["returns"]["value"]=="float");
        std::ifstream input(".pio/test-product-spec.expanded.json");std::stringstream source;source<<input.rdbuf();assert(!deserializeJson(product,source.str()));
        std::string error;assert(migrateUserComponentsDocument(boot.as<JsonObject>(),product.as<JsonObjectConst>(),error));
        assert(composeUserComponentsDocument(boot.as<JsonObjectConst>(),product,error));
        for(int i=0;i<20;++i)nested=nested["profile"].to<JsonObject>();
        bytes.clear();serializeJson(configuration,bytes);
        assert(parseConfigurationJson(boot,bytes)==DeserializationError::TooDeep);
        puts("Boot configuration regression: nested editor profiles rejected by default depth parse/compose with the production limit; excessive depth still rejected.");
    }

    {JsonDocument active,proposed;active["user_actuators"]["pump"]["name"]="Pump";active["remote_actuators"]["pump"]["resource_id"]="out";active["user_resources"]["out"]["endpoint_uri"]="http://old";proposed.set(active);proposed["user_actuators"]["pump"]["name"]="Renamed";assert(!userActuatorRetiring("pump",proposed.as<JsonObjectConst>(),active.as<JsonObjectConst>()));proposed["user_resources"]["out"]["endpoint_uri"]="http://new";assert(userActuatorRetiring("pump",proposed.as<JsonObjectConst>(),active.as<JsonObjectConst>()));proposed.set(active);proposed["user_actuators"].remove("pump");assert(userActuatorRetiring("pump",proposed.as<JsonObjectConst>(),active.as<JsonObjectConst>()));}

    {
        JsonDocument config,declarations;deserializeJson(declarations,R"([{"id":"native","source_editable":false,"default_source":{"resource_id":"local:native","return_field":"value"},"fixed_source":{"resource_id":"legacy","return_field":"value"}},{"id":"user","source_editable":true}])");std::string error;
        assert(validateFixedSensorSources(config.as<JsonObjectConst>(),declarations.as<JsonArrayConst>(),error));

        config["sensor_sources"]["native"]["resource_id"]="other";assert(!validateFixedSensorSources(config.as<JsonObjectConst>(),declarations.as<JsonArrayConst>(),error));
        config["sensor_sources"]["native"].set(declarations[0]["default_source"]);config["sensor_sources"]["user"]["resource_id"]="other";assert(validateFixedSensorSources(config.as<JsonObjectConst>(),declarations.as<JsonArrayConst>(),error));
    }
    {double target=0;assert(actuatorTarget(.25,-20,20,false,target)&&target==-10);assert(actuatorTarget(1,10,20,false,target)&&target==20);assert(actuatorTarget(0,10,20,false,target)&&target==10);assert(actuatorTarget(.5,0,1,true,target)&&target==1);
    assert(actuatorTarget(.000001,0,1,true,target)&&target==1);
    assert(actuatorTarget(-10,0,100,false,target)&&target==0);
    assert(actuatorTarget(20,-20,20,false,target)&&target==20);
    assert(actuatorTarget(-.1,0,1,true,target)&&target==0);
    assert(!actuatorTarget(NAN,0,1,false,target));assert(!actuatorTarget(INFINITY,0,1,false,target));
    assert(!actuatorTarget(.5,1,1,false,target));}
    {JsonDocument active,proposed;active["user_resources"]["feed"]["endpoint_uri"]="http://a";proposed.set(active);proposed["functions"]["new"]["source"]="return {value=1}";assert(!userTopologyChanged(proposed.as<JsonObjectConst>(),active.as<JsonObjectConst>()));proposed["user_resources"].remove("feed");assert(userTopologyChanged(proposed.as<JsonObjectConst>(),active.as<JsonObjectConst>()));}

    {std::string row;assert(remapHistoryRow("timestamp,a,b","timestamp,b,c,a","100,1,2",row));assert(row=="100,2,,1");assert(!remapHistoryRow("timestamp,a,b","timestamp,a","100,1",row));assert(remapHistoryRow("timestamp,a,b","timestamp,b","100,,2",row));assert(row=="100,2");}

    {
        std::ifstream input(".pio/test-product-spec.expanded.json");std::stringstream bytes;bytes<<input.rdbuf();
        JsonDocument product;assert(!deserializeJson(product,bytes.str()));
        for(bool random:{false,true}) {
            JsonDocument config;config["unrelated"]=42;
            auto parameters=config["virtual_sensors"]["ph_sensor_driver"]["parameters"];
            parameters["random"]=random?1:0;parameters["value"]=7.25;parameters["min"]=10;parameters["max"]=20;
            config["virtual_sensors"]["custom_remote_sensor_1_driver"]["function_id"]="existing";
            config["virtual_sensors"]["custom_remote_sensor_1_driver"]["return_field"]="value";
            config["functions"]["existing"]["source"]="return {value=1}";
            config["functions"]["existing"]["returns"]["value"]="float";
            std::string error;
            assert(migrateSensorSourcesDocument(config.as<JsonObject>(),product["components"],error));
            assert(config["virtual_sensors"].isUnbound());assert(config["unrelated"]==42);
            assert(config["sensor_sources"]["custom_remote_sensor_1_driver"]["resource_id"]=="function:existing");
            LuaFunctionEngine migrated({nullptr,read,now,resize});char message[129]{};
            assert(migrated.compile(0,config["functions"]["migrated_ph_sensor_driver"]["source"],message,sizeof(message)));
            ScriptField field;strcpy(field.name,"value");ScriptResult result;migrated.beginImage();
            assert(migrated.evaluate(0,&field,1,result));assert(result.values[0].number==(random?15:7.25));
            std::string before;serializeJson(config,before);
            assert(migrateSensorSourcesDocument(config.as<JsonObject>(),product["components"],error));
            std::string after;serializeJson(config,after);assert(before==after);
        }
        // Apply borrows the request subtree rather than recursively copying the
        // complete app document on the small HTTP task stack.
        JsonDocument request;
        request["request_id"]="apply-1";
        request["configuration"]["virtual_sensors"]["ph_sensor_driver"]["parameters"]["value"]=7.25;
        request["configuration"]["virtual_sensors"]["ph_sensor_driver"]["parameters"]["random"]=0;
        request["configuration"]["app_configuration"]["controls"]["light"]["curve"]["points"][0]["value"]=42;
        JsonVariantConst borrowed=request["configuration"];
        std::string migrationError;
        assert(migrateSensorSourcesDocument(request["configuration"].as<JsonObject>(),product["components"],migrationError));
        assert(borrowed["sensor_sources"]["ph_sensor_driver"]["resource_id"]=="function:migrated_ph_sensor_driver");
        assert(borrowed["virtual_sensors"].isUnbound());
        assert(borrowed["app_configuration"]["controls"]["light"]["curve"]["points"][0]["value"]==42);
        assert(request["request_id"]=="apply-1");
        JsonDocument invalid;invalid["virtual_sensors"]["unknown"]["parameters"]["value"]=1;std::string error;
        assert(!migrateSensorSourcesDocument(invalid.as<JsonObject>(),product["components"],error));
        JsonDocument userConfig;
        auto sensor=userConfig["user_sensors"]["tank_level"].to<JsonObject>();sensor["capability_id"]="tank_level";sensor["name"]="Tank Level";sensor["unit"]="%";sensor["min"]=0;sensor["max"]=100;
        JsonDocument composed;composed.set(product);
        assert(composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));assert(composed["components"].size()==product["components"].size()+1);
        assert(composed["capabilities"][product["capabilities"].size()]["user_defined"]==true);
        sensor["capability_id"]="lighting";composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        sensor["capability_id"]="tank_level";sensor["min"]=100;composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        sensor["min"]=0;
        userConfig["user_resources"]["feed"]["direction"]="in";userConfig["user_resources"]["feed"]["returns"]["value"]="float";
        userConfig["sensor_sources"]["tank_level"]["resource_id"]="feed";userConfig["sensor_sources"]["tank_level"]["return_field"]="value";
        composed.set(product);assert(composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["user_resources"].remove("feed");composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["sensor_sources"].remove("tank_level");
        userConfig["user_resources"]["action"]["direction"]="out";
        userConfig["functions"]["watch"]["resource_dependencies"].to<JsonArray>().add("action");
        composed.set(product);assert(composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["user_resources"].remove("action");composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["functions"].remove("watch");
        userConfig["functions"]["dependent"]["sensor_dependencies"].to<JsonArray>().add("tank_level");
        composed.set(product);assert(composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["user_sensors"].remove("tank_level");composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["functions"]["dependent"]["sensor_dependencies"].to<JsonArray>();
        composed.set(product);assert(composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["functions"]["dependent"]["resource_dependencies"].to<JsonArray>().add("deleted_but_still_running");
        composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        userConfig["functions"].clear();
        userConfig["app_configuration"]["controls"]["deleted_actuator"]["channelPolicies"]["output"]="manual_binary";
        composed.set(product);assert(!composeUserComponentsDocument(userConfig.as<JsonObjectConst>(),composed,error));
        printf("Proposed declaration references: removed sensor/endpoint/function users and actuator policies rejected; atomic unlink+delete accepted.\n");
        JsonDocument maximum;
        for(int i=0;i<8;++i)for(const char *kind:{"user_sensors","user_actuators"}) {
            std::string id=std::string(kind)+std::to_string(i);auto entry=maximum[kind][id].to<JsonObject>();entry["capability_id"]=id;entry["name"]=id;entry["unit"]="";entry["min"]=0;entry["max"]=1;if(!strcmp(kind,"user_actuators")){entry["value_type"]="binary";entry["safe_value"]=0;}
        }
        composed.set(product);assert(composeUserComponentsDocument(maximum.as<JsonObjectConst>(),composed,error));assert(composed["components"].size()==32);
        maximum["user_sensors"]["ninth"].set(maximum["user_sensors"]["user_sensors0"]);composed.set(product);assert(!composeUserComponentsDocument(maximum.as<JsonObjectConst>(),composed,error));
        JsonDocument emptyLegacy;emptyLegacy["app_configuration"]["controls"]["custom_remote_sensor_1"]["sensorWidgets"].to<JsonObject>();emptyLegacy["sensor_sources"]["custom_remote_sensor_1_driver"]["resource_id"]="";
        assert(migrateUserComponentsDocument(emptyLegacy.as<JsonObject>(),product.as<JsonObjectConst>(),error));assert(emptyLegacy["user_sensors"].size()==0);
        printf("User topology: legacy ID preservation, empty-slot retirement, idempotence, composition, collision and range rejection passed.\n");
        printf("Legacy source migration: constants, simulator ranges, bindings, idempotence and rejection passed.\n");
    }
    struct Test {const char *source;bool ok;double expected;};
    Test tests[]={
        {"return {value=sensors.water.value+1.5}",true,28},
        {"return {value=0}",true,0},
        {"return {value=math.floor(math.pi)}",true,3},
        {"return {value=math.min(9,4,2,-1)}",true,-1},
        {"return {value=math.round(-1.25,1)}",true,-1.3},
        {"return {value=math.clamp(125,0,100)}",true,100},
        {"return {value=math.lerp(10,20,0.5)}",true,15},
        {"return {value=math.log(math.exp(1))}",true,1},
        {"return {value=stats.mean(2,4,6)}",true,4},
        {"return {value=stats.sum(2,4,6)}",true,12},
        {"return {value=stats.median(7,1,3,5)}",true,4},
        {"return {value=stats.stddev(1,1,3,3)}",true,1},
        {"return {value=stats.stddev(42)}",true,0},
        {"return {value=util.map(20,5,35,100,0)}",true,50},
        {"return {value=platform.map(20,5,35,100,0)}",true,50},
        {"return {value=util.random(7,7,123)}",true,7},
        {"local a=util.random(-100,100,123); return {value=a-util.random(-100,100,123)}",true,0},
        {"return {value=util.inTimeWindow(1,0,22,0,6,0) and 1 or 0}",true,1},
        {"return {value=util.inTimeWindow(6,0,22,0,6,0) and 1 or 0}",true,0},
        {"return {value=util.inTimeWindow(12,0,0,0,0,0) and 1 or 0}",true,0},
        {"return {value=stats.mean()}",false,0},
        {"return {value=stats.sum(1,'2')}",false,0},
        {"return {value=stats.mean(1,false)}",false,0},
        {"return {value=math.sqrt(-1)}",false,0},
        {"return {value=math.log(0)}",false,0},
        {"return {value=math.exp(10000)}",false,0},
        {"return {value=math.round(1,10)}",false,0},
        {"return {value=util.map(1,0,0,1,2)}",false,0},
        {"return {value=util.random(2,1,123)}",false,0},
        {"return {value=util.random(0,1,0.5)}",false,0},
        {"return {value=util.inTimeWindow(24,0,0,0,1,0)}",false,0},
        {"util.random=1 return {value=1}",false,0},
        {"ctrl.wait(1) return {value=1}",false,0},
        {"stats.mean=1 return {value=1}",false,0},

        {"return {value=math.max(math.abs(-3),2)}",true,3},
        {"return {value=math.sqrt(9)+math.floor(1.9)}",true,4},
        {"sensors.water.value=4 return {value=1}",false,0},
        {"sensors=4 return {value=1}",false,0},
        {"math.abs=4 return {value=1}",false,0},
        {"return {value=sensors.missing.value}",false,0},
        {"if not status.endpoints.incoming.valid then return {value=42} end return {value=resources.incoming.value}",true,42},
        {"return {value=status.endpoints.incoming.received and 1 or 0}",true,0},
        {"return {value=status.endpoints.incoming.busy and 1 or 0}",true,0},
        {"return {value=status.endpoints.incoming.state == 'IDLE' and 1 or 0}",true,1},
        {"status.endpoints.incoming.valid=true return {value=1}",false,0},
        {"status.endpoints.incoming={} return {value=1}",false,0},
        {"status.endpoints={} return {value=1}",false,0},
        {"status={} return {value=1}",false,0},
        {"return {value=status.endpoints.undeclared.valid and 1 or 0}",false,0},
        {"return {value=0/0}",false,0},
        {"return {value='1'}",false,0},
        {"return {['value\\0evil']=1}",false,0},
        {"return {value=1,extra=2}",false,0},
        {"return {}",false,0},
        {"return 1",false,0},
        {"return {value=io.open('x')}",false,0},
        {"return {value=load('return 1')()}",false,0},
        {"while true do end",false,0},
        {"local function f() return 1+f() end return {value=f()}",false,0},
        {"local function f() return f() end return {value=f()}",false,0},
        {"local s='0123456789' while true do s=s..s end",false,0},
        {"local a={} a.a=a return {value=1}",true,1},
        {"_ENV={} return {value=1}",true,1},
    };
    unsigned passed=0;
    ScriptField field{};strcpy(field.name,"value");field.type=ScriptType::Float;
    for(const auto &test:tests) {
        LuaFunctionEngine engine({nullptr,read,now,resize});char error[129]{};
        assert(engine.compile(0,test.source,error,sizeof(error)));
        // A separate compiled function must work after every failure in the same VM.
        assert(engine.compile(1,"return {value=sensors.water.value}",error,sizeof(error)));
        engine.beginImage();ScriptResult result;
        bool ok=engine.evaluate(0,&field,1,result);
        if(ok!=test.ok || (ok && result.values[0].number!=test.expected)) {
            fprintf(stderr,"Unexpected result for %s: %s\n",test.source,result.error);return 1;
        }
        engine.beginImage();assert(engine.evaluate(1,&field,1,result));assert(result.values[0].number==26.5);
        assert(engine.peakBytes()<=128*1024);++passed;
    }
    LuaFunctionEngine engine({nullptr,read,now,resize});char error[129]{};
    assert(!engine.compile(0,"return {",error,sizeof(error)));
    assert(engine.compile(0,"return {value=sensors.water.value, enabled=false, label='OK', count=2}",error,sizeof(error)));
    ScriptField fields[4]{};
    const char *names[]={"value","enabled","label","count"};
    ScriptType types[]={ScriptType::Float,ScriptType::Bool,ScriptType::String,ScriptType::Int};
    for(unsigned i=0;i<4;++i){strcpy(fields[i].name,names[i]);fields[i].type=types[i];}
    ScriptResult result;
    for(unsigned i=0;i<1000;++i){engine.beginImage();assert(engine.evaluate(0,fields,4,result));assert(result.valid);assert(!result.values[1].boolean);assert(!strcmp(result.values[2].text,"OK"));assert(result.values[3].number==2);}
    printf("%u production engine cases passed; typed outputs and 1000 persistent-VM evaluations passed.\n",passed);
}
