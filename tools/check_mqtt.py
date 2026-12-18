"""Production MQTT schema and shared incoming-cache lifecycle; no hardware operations."""
from pathlib import Path
import subprocess
from host_tools import host_compiler
from host_transports import prepare_transports
ROOT=Path(__file__).resolve().parent.parent

def main():
 build=ROOT/'.pio/host-mqtt';build.mkdir(parents=True,exist_ok=True)
 generated,contracts=prepare_transports(build,mqtt=True)
 test=(ROOT/'tools/tests/endpoint_runtime_test.cpp').read_text()
 test='#include "core/prakiva_json.h"\n'+test
 provider_source=(ROOT/'src/transports/mqtt/prakiva_mqtt_provider.cpp').read_text()
 assert 'parseConfigurationJson(parsed,saved)' in provider_source
 # Keep the existing endpoint/runtime regressions in this linked transport ceiling.
 provider='namespace prakiva { extern const EndpointTransportProvider mqttEndpointTransportProvider={"mqtt",nullptr,nullptr,nullptr,nullptr,nullptr}; }\n'
 test=test.replace('int main(){',provider+'int main(){',1)
 addition=r'''    JsonDocument nested;
    auto node=nested.to<JsonObject>();
    for(unsigned depth=0;depth<15;++depth)node=node["profile"].to<JsonObject>();
    node["value"]=1;String savedNested;serializeJson(nested,savedNested);
    JsonDocument loaded;assert(deserializeJson(loaded,savedNested)==DeserializationError::TooDeep);
    assert(!parseConfigurationJson(loaded,savedNested));
    JsonDocument mqttConfig;std::string mqttError;
    assert(!deserializeJson(mqttConfig,R"({"mqtt_connections":{"local":{"name":"Lab","host":"192.0.2.1","port":1883,"tls":false}},"user_resources":{"reading":{"contract_version":2,"direction":"in","protocol":"mqtt-json","mqtt":{"connection_id":"local","topic":"lab/reading"},"returns":{"value":"float","ready":"bool"}}}})"));
    auto declaration=mqttConfig["user_resources"]["reading"].as<JsonObject>();
    assert(validateEndpointDeclaration(declaration,mqttError));assert(validateEndpointTransportConfiguration(mqttConfig.as<JsonObjectConst>(),mqttError));
    declaration["mqtt"]["topic"]="lab/#";assert(!validateEndpointDeclaration(declaration,mqttError));declaration["mqtt"]["topic"]="lab/reading";
    declaration["path"]="/unwanted";assert(!validateEndpointDeclaration(declaration,mqttError));declaration.remove("path");
    mqttConfig["mqtt_connections"]["local"]["tls"]=true;assert(!validateEndpointTransportConfiguration(mqttConfig.as<JsonObjectConst>(),mqttError));mqttConfig["mqtt_connections"]["local"]["tls"]=false;
    mqttConfig["mqtt_connections"]["local"]["port"]=0;assert(!validateEndpointTransportConfiguration(mqttConfig.as<JsonObjectConst>(),mqttError));mqttConfig["mqtt_connections"]["local"]["port"]=1883;
    declaration["direction"]="out";assert(!validateEndpointDeclaration(declaration,mqttError));declaration.remove("returns");assert(validateEndpointDeclaration(declaration,mqttError));declaration["direction"]="in";
    ResourceRegistry mqttRegistry;assert(!deserializeJson(mqttRegistry.data,R"([{"id":"mqtt_in","direction":"in","protocol":"mqtt-json","mqtt":{"connection_id":"local","topic":"lab/reading"},"returns":{"value":"float","ready":"bool"},"stale_after_seconds":5}])"));
    ResourceManager mqtt;assert(mqtt.begin(mqttRegistry));tick=200000;
    assert(mqtt.receiveTransport("mqtt_in","mqtt-json",R"({"value":0,"ready":false})",response,retry)==200);
    assert(mqtt.readNumeric("mqtt_in","value",number,timestamp)&&number==0);
    assert(mqtt.receiveTransport("mqtt_in","http-post","{}",response,retry)==400);
    tick+=1000;assert(mqtt.pauseForDebug());assert(mqtt.receiveTransport("mqtt_in","mqtt-json",R"({"value":10,"ready":true})",response,retry)==423);assert(mqtt.readNumeric("mqtt_in","value",number,timestamp)&&number==0);mqtt.resumeAfterDebug();
    ota=true;assert(mqtt.receiveTransport("mqtt_in","mqtt-json","{}",response,retry)==503);ota=false;
    assert(mqtt.receiveTransport("mqtt_in","mqtt-json",R"({"value":"bad","ready":true})",response,retry)==400);
    tick+=1000;assert(mqtt.receiveTransport("mqtt_in","mqtt-json",R"({"value":2,"ready":true})",response,retry)==200);
    mqtt.invalidateTransportConnection("mqtt","local");assert(!mqtt.readNumeric("mqtt_in","value",number,timestamp));
    puts("MQTT contract/cache passed: topics, broker references, TLS, publish-only OUT, typed false/zero, debug freeze, OTA gate, disconnect invalidation and existing HTTP/BLE runtime regressions.");
'''
 test=test[:test.rfind('}')]+addition+'}\n'
 harness=build/'mqtt-test.cpp';harness.write_text(test)
 includes=['tools/tests/endpoint-stubs','include','.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src']
 command=[str(host_compiler()),'c++','-O2','-DPRAKIVA_HOST_TEST','-DARDUINOJSON_ENABLE_ARDUINO_STRING=1',*['-I'+str(ROOT/p) for p in includes],'-I'+str(generated)]
 files=['src/product/prakiva_endpoint_contract.cpp','src/product/prakiva_resource_manager.cpp','src/transports/prakiva_endpoint_transport.cpp','src/transports/http/prakiva_http_provider.cpp','src/transports/ble/prakiva_ble_provider.cpp']
 executable=build/'mqtt-test.exe'
 subprocess.run([*command,*[str(ROOT/p) for p in files],*map(str,contracts),str(harness),'-o',str(executable)],check=True)
 subprocess.run([str(executable)],check=True,timeout=30,cwd=ROOT)
if __name__=='__main__':main()
