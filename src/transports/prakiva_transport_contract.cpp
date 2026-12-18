#include "transports/prakiva_transport_contract.h"
#include "transports/prakiva_selected_transport_contracts.h"
#include <cstring>
namespace prakiva {
size_t endpointTransportContractCount(){return sizeof(selectedTransportContracts)/sizeof(selectedTransportContracts[0]);}
const EndpointTransportContract &endpointTransportContractAt(size_t index){return selectedTransportContracts[index];}
const EndpointTransportContract *endpointTransportForProtocol(const char *protocol) {
    if(!protocol)return nullptr;
    for(const auto &entry:selectedTransportContracts)if(entry.compiled)
        for(size_t i=0;i<entry.protocolCount;++i)if(!strcmp(protocol,entry.protocols[i]))return &entry;
    return nullptr;
}
const EndpointTransportContract *endpointTransportForOperation(const char *operation) {
    if(!operation)return nullptr;
    for(const auto &entry:selectedTransportContracts)
        for(size_t i=0;i<entry.operationCount;++i)if(!strcmp(operation,entry.operations[i]))return &entry;
    return nullptr;
}
bool validateCompiledEndpointTransports(JsonObjectConst configuration,std::string &error) {
    for(const auto &entry:selectedTransportContracts)if(!entry.compiled&&*entry.configurationKey) {
        const auto value=configuration[entry.configurationKey];
        if(!value.isUnbound()&&!value.isNull()&&(!value.is<JsonObjectConst>()||value.size())) {
            error=std::string(entry.id)+" transport is excluded from this build";return false;
        }
    }
    for(JsonPairConst pair:configuration["user_resources"].as<JsonObjectConst>())
        if(!endpointTransportForProtocol(pair.value()["protocol"]|"")) {
            error=std::string("Endpoint ")+pair.key().c_str()+" requires an unknown or excluded transport";return false;
        }
    return true;
}
bool validateEndpointTransportConfiguration(JsonObjectConst configuration,std::string &error) {
    if(!validateCompiledEndpointTransports(configuration,error))return false;
    for(const auto &entry:selectedTransportContracts)
        if(entry.compiled&&entry.validateConfiguration&&!entry.validateConfiguration(configuration,error))return false;
    return true;
}
}
