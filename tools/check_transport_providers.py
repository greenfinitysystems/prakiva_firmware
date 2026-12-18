"""Exercise actual providers and add a synthetic third provider without editing core code."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
from copy import deepcopy
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'scripts'))
from transport_catalog import load_transports,transport_headers

MOCK_CONTRACT=r'''#include "transports/mock.h"
namespace prakiva {
bool validateMockEndpoint(JsonObjectConst value,std::string &error){if(value["mock"]["reject"]==true){error="mock rejected";return false;}return true;}
bool validateMockConfiguration(JsonObjectConst value,std::string &error){if(value["mock_connections"]["reject"]==true){error="mock configuration rejected";return false;}return true;}
}
'''
MOCK_PROVIDER=r'''#include "transports/prakiva_endpoint_transport.h"
#include "transports/mock.h"
namespace fixture {int begins=0,services=0,exchanges=0;}
namespace prakiva {namespace {
bool begin(){++fixture::begins;return true;}void service(){++fixture::services;}
EndpointExchangeResult exchange(const EndpointExchangeRequest &){++fixture::exchanges;EndpointExchangeResult r;r.statusCode=0;r.succeeded=true;r.responseBody="{\"value\":42}";return r;}
const char *operation(const String &,JsonObjectConst,JsonObject response){response["provider"]="mock";return nullptr;}
void capabilities(JsonObject data){data["mock_capabilities"]["enabled"]=true;}
}
#ifdef BROKEN_PROVIDER
extern const EndpointTransportProvider mockEndpointTransportProvider={"wrong_identity",begin,service,exchange,operation,capabilities};
#else
extern const EndpointTransportProvider mockEndpointTransportProvider={"mock",begin,service,exchange,operation,capabilities};
#endif
}
'''
HARNESS=r'''#ifdef NDEBUG
#undef NDEBUG
#endif
#include "transports/prakiva_endpoint_transport.h"
#include "product/prakiva_endpoint_contract.h"
#include "core/prakiva_ble.h"
#include "transports/mock.h"
#include <WiFi.h>
#include <cassert>
#include <cstring>
#include <cstdio>
namespace {int httpCalls=0,bleCalls=0,bleBegins=0,bleServices=0;bool bleBeginOk=true;}
namespace prakiva {
EndpointBackendResult executeRemoteHttpRequest(const String &,const String &,const String &,bool,uint32_t,const char *,const double *,const String &,const String &){++httpCalls;EndpointBackendResult r;r.statusCode=204;return r;}
EndpointBackendResult executeBleRequest(JsonObjectConst,const String &,bool,uint32_t,const String &,const String &){++bleCalls;EndpointBackendResult r;r.statusCode=200;r.responseBody="{}";return r;}
bool beginBle(){++bleBegins;return bleBeginOk;}void serviceBle(){++bleServices;}
const char *bleOperation(const String &,JsonObjectConst,JsonObject response){response["ble"]=true;return nullptr;}
}
int main(){using namespace prakiva;const char *failed=nullptr;
#ifdef BROKEN_PROVIDER
assert(!beginEndpointTransports(failed)&&!strcmp(failed,"wrong_identity"));assert(bleBegins==0&&fixture::begins==0);return 0;
#else
if(TEST_BLE){bleBeginOk=false;assert(!beginEndpointTransports(failed)&&!strcmp(failed,"ble")&&fixture::begins==0);bleBeginOk=true;bleBegins=0;}
assert(beginEndpointTransports(failed)&&!failed);assert(fixture::begins==1&&bleBegins==TEST_BLE);
serviceEndpointTransports();assert(fixture::services==1&&bleServices==TEST_BLE);
JsonDocument endpoint,reply,configuration;std::string error;String payload="{}";
endpoint["contract_version"]=2;endpoint["protocol"]="mock-json";endpoint["direction"]="out";endpoint["mock"]["connection_id"]="test";endpoint["returns"]["value"]="float";
assert(validateEndpointDeclaration(endpoint.as<JsonObjectConst>(),error));
endpoint["mock"]["reject"]=true;assert(!validateEndpointDeclaration(endpoint.as<JsonObjectConst>(),error));endpoint["mock"].remove("reject");
auto result=executeEndpointTransport({endpoint.as<JsonObjectConst>(),payload,true,1,payload,payload});
assert(result.succeeded&&result.statusCode==0&&!strcmp(result.responseBody.c_str(),"{\"value\":42}")&&fixture::exchanges==1&&httpCalls==0&&bleCalls==0);
configuration["mock_connections"]["reject"]=true;assert(!validateEndpointTransportConfiguration(configuration.as<JsonObjectConst>(),error));configuration.clear();
assert(!endpointTransportOperation("inspect_mock",configuration.as<JsonObjectConst>(),reply.to<JsonObject>()));assert(reply["provider"]=="mock");
reply.clear();reply["operations"].to<JsonObject>();appendEndpointTransportCapabilities(reply.as<JsonObject>());
assert(reply["operations"]["inspect_mock"]==true&&reply["mock_capabilities"]["enabled"]==true);
assert((reply["operations"]["get_ble_status"]==true)==bool(TEST_BLE));assert(reply["ble_capabilities"].isNull()==!bool(TEST_BLE));
endpoint.clear();endpoint["protocol"]="http-post";endpoint["endpoint_uri"]="http://test";
result=executeEndpointTransport({endpoint.as<JsonObjectConst>(),payload,true,1,payload,payload});assert(result.succeeded&&httpCalls==1);
WiFi.state=0;result=executeEndpointTransport({endpoint.as<JsonObjectConst>(),payload,true,1,payload,payload});assert(!result.succeeded&&!strcmp(result.failureState,"OFFLINE")&&httpCalls==1);
endpoint["protocol"]="ble-json";result=executeEndpointTransport({endpoint.as<JsonObjectConst>(),payload,true,1,payload,payload});assert(result.succeeded==bool(TEST_BLE)&&bleCalls==TEST_BLE);
if(!TEST_BLE){assert(!strcmp(result.failureState,"TRANSPORT_UNAVAILABLE"));assert(!strcmp(endpointTransportOperation("get_ble_status",configuration.as<JsonObjectConst>(),reply.as<JsonObject>()),"FEATURE_NOT_COMPILED"));}
endpoint["protocol"]="unknown";result=executeEndpointTransport({endpoint.as<JsonObjectConst>(),payload,true,1,payload,payload});assert(!result.succeeded&&httpCalls==1);
configuration["ble_connections"]["peer"]["name"]="peer";assert(validateCompiledEndpointTransports(configuration.as<JsonObjectConst>(),error)==bool(TEST_BLE));
configuration.clear();configuration["user_resources"]["endpoint"]["protocol"]="unknown";assert(!validateCompiledEndpointTransports(configuration.as<JsonObjectConst>(),error));
puts("Transport providers passed: third-provider dispatch with non-HTTP success, validators/settings, lifecycle, API/capabilities, disabled providers, no HTTP fallback, and BLE independent of Wi-Fi.");return 0;
#endif
}
'''

def main():
    build=ROOT/'.pio/host-transports';fixture=build/'fixture';fixture.mkdir(parents=True,exist_ok=True)
    shutil.copytree(ROOT/'src/transports',fixture/'src/transports',dirs_exist_ok=True)
    shutil.copytree(ROOT/'include/transports',fixture/'include/transports',dirs_exist_ok=True)
    headers=fixture/'include/transports';sources=fixture/'src/transports/mock';sources.mkdir(exist_ok=True)
    (headers/'mock.h').write_text('#pragma once\n#include "transports/prakiva_transport_contract.h"\nnamespace prakiva {bool validateMockEndpoint(JsonObjectConst,std::string &);bool validateMockConfiguration(JsonObjectConst,std::string &);}\nnamespace fixture {extern int begins,services,exchanges;}\n',encoding='utf-8')
    (sources/'contract.cpp').write_text(MOCK_CONTRACT,encoding='utf-8');(sources/'provider.cpp').write_text(MOCK_PROVIDER,encoding='utf-8')
    catalogue=json.loads((fixture/'src/transports/catalog.json').read_text())
    mock=deepcopy(catalogue['ble']);mock.update(protocols=['mock-json'],configuration_key='mock_connections',connection_field='mock',operations=['inspect_mock'],contract_header='transports/mock.h',endpoint_validator='validateMockEndpoint',configuration_validator='validateMockConfiguration',provider='mockEndpointTransportProvider',sources={'contract':['src/transports/mock/contract.cpp'],'runtime':['src/transports/mock/provider.cpp']},libraries=[])
    catalogue['mock']=mock;path=fixture/'src/transports/catalog.json';path.write_text(json.dumps(catalogue))
    valid=deepcopy(catalogue)
    def rejected(change):
        bad=deepcopy(valid);change(bad);path.write_text(json.dumps(bad))
        try:load_transports(fixture,{'ble':False,'mock':True})
        except ValueError:return
        raise AssertionError('Invalid transport catalogue accepted')
    rejected(lambda d:d['mock'].update(protocols=['ble-json']))
    rejected(lambda d:d['mock'].update(operations=['get_ble_status']))
    rejected(lambda d:d['mock'].update(contract_header='../outside.h'))
    rejected(lambda d:d['mock'].update(sources={'contract':['../outside.cpp'],'runtime':['src/transports/mock/provider.cpp']}))
    rejected(lambda d:d['mock'].update(libraries=['unpinned']))
    path.write_text(json.dumps(valid))
    for flags in [{'http':False},{'missing':True},{'ble':1}]:
        try:load_transports(fixture,flags)
        except ValueError:pass
        else:raise AssertionError('Invalid transport flags accepted')
    harness=build/'provider_test.cpp';harness.write_text(HARNESS,encoding='utf-8')
    for ble,broken in [(True,False),(False,False),(True,True)]:
        selection=load_transports(fixture,{'ble':ble,'mock':True});generated=build/('include-'+str(int(ble)))
        for name,text in transport_headers(selection).items():
            destination=generated/name;destination.parent.mkdir(parents=True,exist_ok=True);destination.write_text(text,encoding='utf-8')
        files=[ROOT/'src/product/prakiva_endpoint_contract.cpp',ROOT/'src/transports/prakiva_transport_contract.cpp',ROOT/'src/transports/prakiva_endpoint_transport.cpp']
        for name in selection['selected']:
            entry=selection['catalogue'][name];files += [Path(p) for p in entry['sources']['contract']]
            files += [Path(p) for p in entry['sources']['runtime'] if p.endswith('_provider.cpp') or (Path(p).name=='provider.cpp' and Path(p).parent.name=='mock')]
        executable=build/('providers-'+str(int(ble))+'-'+str(int(broken))+'.exe')
        command=[str(host_compiler()),'c++','-O2','-DPRAKIVA_HOST_TEST','-DTEST_BLE='+str(int(ble)),'-I'+str(ROOT/'tools/tests/endpoint-stubs'),'-I'+str(ROOT/'include'),'-I'+str(generated),'-I'+str(fixture/'include'),'-I'+str(ROOT/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src')]
        if broken:command+=['-DBROKEN_PROVIDER']
        subprocess.run([*command,*map(str,files),str(harness),'-o',str(executable)],check=True)
        subprocess.run([str(executable)],check=True,timeout=20)
    print('Transport catalogue passed: duplicate ownership, invalid paths/libraries/flags, mandatory HTTP and mismatched-provider startup rejection.')
if __name__=='__main__':main()
