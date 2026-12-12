#ifdef NDEBUG
#undef NDEBUG
#endif
#include "product/prakiva_endpoint_contract.h"
#include "product/prakiva_ble_contract.h"
#include <fstream>
#include <cassert>
#include <cstdio>
#include <sstream>
using namespace prakiva;
bool equivalent(JsonVariantConst a,JsonVariantConst b) {
    if(a.is<JsonObjectConst>()&&b.is<JsonObjectConst>()) {
        if(a.size()!=b.size())return false;
        for(JsonPairConst field:a.as<JsonObjectConst>())if(!equivalent(field.value(),b[field.key()]))return false;
        return true;
    }
    if(a.is<JsonArrayConst>()&&b.is<JsonArrayConst>()) {
        if(a.size()!=b.size())return false;
        for(size_t i=0;i<a.size();++i)if(!equivalent(a[i],b[i]))return false;
        return true;
    }
    return a==b;
}
int main(){
    std::ifstream file("tools/tests/endpoint-contract-cases.json");std::stringstream text;text<<file.rdbuf();assert(file.good());
    JsonDocument cases;assert(!deserializeJson(cases,text.str()));
    std::string error;
    for(JsonObjectConst test:cases["migrations"].as<JsonArrayConst>()) {
        JsonDocument config;config.set(test["input"]);
        assert(migrateEndpointConfiguration(config.as<JsonObject>(),error));
        if(!equivalent(config.as<JsonVariantConst>(),test["expected"])) {printf("Migration mismatch: %s\n",test["name"]|"");return 1;}
        std::string first;serializeJson(config,first);assert(migrateEndpointConfiguration(config.as<JsonObject>(),error));std::string second;serializeJson(config,second);assert(first==second);
    }
    for(JsonObjectConst test:cases["declarations"].as<JsonArrayConst>())if(validateEndpointDeclaration(test["value"],error)!=test["valid"].as<bool>()) {printf("Declaration mismatch: %s | %s\n",test["name"]|"",error.c_str());return 1;}
    JsonDocument endpoint,supplied,result;
    deserializeJson(endpoint,R"({"direction":"out","arguments":{"speed":"int","mode":"string"},"command_field":"speed","request":{"additional_json":{"mode":"auto"}}})");
    supplied["speed"]=0;assert(endpointArguments(endpoint.as<JsonObjectConst>(),supplied.as<JsonObjectConst>(),result,error));assert(result["mode"]=="auto"&&result["speed"]==0);
    supplied["mode"]="manual";assert(!endpointArguments(endpoint.as<JsonObjectConst>(),supplied.as<JsonObjectConst>(),result,error));supplied.remove("mode");
    assert(endpointCanBindActuator(endpoint.as<JsonObjectConst>()));
    supplied["speed"]="0";assert(!endpointArguments(endpoint.as<JsonObjectConst>(),supplied.as<JsonObjectConst>(),result,error));
    supplied["speed"]=0;supplied["unexpected"]=true;assert(!endpointArguments(endpoint.as<JsonObjectConst>(),supplied.as<JsonObjectConst>(),result,error));
    endpoint["arguments"]["missing"]="bool";assert(!endpointCanBindActuator(endpoint.as<JsonObjectConst>()));
    JsonDocument fields,input;deserializeJson(fields,R"({"zero":"int","flag":"bool","name":"string"})");deserializeJson(input,R"({"zero":0,"flag":false,"name":"test"})");
    assert(endpointValues(fields.as<JsonObjectConst>(),input.as<JsonObjectConst>(),result,true));
    input["extra"]=1;assert(!endpointValues(fields.as<JsonObjectConst>(),input.as<JsonObjectConst>(),result,true));assert(endpointValues(fields.as<JsonObjectConst>(),input.as<JsonObjectConst>(),result));
    input["flag"]=0;assert(!endpointValues(fields.as<JsonObjectConst>(),input.as<JsonObjectConst>(),result));
    assert(endpointFresh(true,1000,0,2)&&!endpointFresh(true,2000,0,2)&&!endpointFresh(false,1000,0,0));
    assert(!endpointFresh(true,(uint64_t(1)<<32)+1000,0,2)); // No stale resurrection at millis rollover.
    JsonDocument policies,caps;deserializeJson(caps,R"([{"id":"fan","channels":[{"id":"output","valueType":"binary","min":0,"max":1,"supportedPolicies":["resource_value","threshold_rules"]}]}])");
    deserializeJson(policies,R"({"user_resources":{"incoming":{"returns":{"value":"float"}}},"app_configuration":{"controls":{"fan":{"channelPolicies":{"output":"resource_value"},"inlineConfigurations":{"output":{"source":{"resource_id":"incoming","return_field":"value"},"safe_value":0}}}}}})");
    assert(validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    policies["app_configuration"]["controls"]["fan"]["inlineConfigurations"]["output"]["safe_value"]=1.5;assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    policies["app_configuration"]["controls"]["fan"]["inlineConfigurations"]["output"]["safe_value"]=.5;assert(validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    policies["user_resources"]["incoming"]["returns"]["value"]="bool";assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    policies["user_resources"]["incoming"]["returns"]["value"]="int";assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    policies["user_resources"]["incoming"]["returns"]["value"]="float";
    policies["functions"]["decision"]["returns"]["command"]="float";
    auto source=policies["app_configuration"]["controls"]["fan"]["inlineConfigurations"]["output"]["source"];
    source["resource_id"]="function:decision";source["return_field"]="command";assert(validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    caps[0]["channels"][0]["id"]="other";assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));caps[0]["channels"][0]["id"]="output";
    policies["functions"].remove("decision");assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    source["resource_id"]="incoming";source["return_field"]="value";
    policies["user_resources"].remove("incoming");assert(!validateEndpointPolicies(policies.as<JsonObjectConst>(),caps.as<JsonArrayConst>(),error));
    std::ifstream bleFile("tools/tests/ble-contract-cases.json");std::stringstream bleText;bleText<<bleFile.rdbuf();JsonDocument bleCases;assert(!deserializeJson(bleCases,bleText.str()));
    for(JsonObjectConst fixture:bleCases.as<JsonArrayConst>()){bool actual=validateBleConfiguration(fixture["configuration"],error);if(actual!=fixture["valid"].as<bool>()){fprintf(stderr,"BLE fixture failed: %s / %s\n",fixture["name"]|"",error.c_str());return 1;}}
    puts("BLE declared connections passed: replacement, capacity, duplicate/address validation and endpoint reference integrity.");
    puts("Endpoint shared contracts passed: migration parity/idempotence, direction/data independence, incoming route security, scalar schemas, required/mapped arguments, source eligibility and safe policy references.");
}
