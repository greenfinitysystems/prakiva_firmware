#include "transports/prakiva_endpoint_transport.h"
#include "transports/prakiva_selected_transport_providers.h"
#include <cstring>
namespace prakiva {namespace {
const EndpointTransportProvider *provider(const char *id) {
    for(const auto *entry:selectedTransportProviders)if(!strcmp(id,entry->id))return entry;
    return nullptr;
}
}
bool beginEndpointTransports(const char *&failedProvider) {
    failedProvider=nullptr;
    // Check the complete registry before starting any provider or touching hardware.
    for(const auto *entry:selectedTransportProviders) {
        const EndpointTransportContract *contract=nullptr;
        if(entry&&entry->id)for(size_t i=0;i<endpointTransportContractCount();++i)
            if(!strcmp(entry->id,endpointTransportContractAt(i).id))contract=&endpointTransportContractAt(i);
        if(!entry||!entry->id||!contract||!contract->compiled||!entry->exchange||(contract->operationCount&&!entry->operation)) {
            failedProvider=entry&&entry->id?entry->id:"transport_registry";return false;
        }
        size_t matches=0;for(const auto *other:selectedTransportProviders)if(other&&other->id&&!strcmp(entry->id,other->id))++matches;
        if(matches!=1){failedProvider=entry->id;return false;}
    }
    for(const auto *entry:selectedTransportProviders)if(entry->begin&&!entry->begin()){failedProvider=entry->id;return false;}
    return true;
}
void serviceEndpointTransports(){for(const auto *entry:selectedTransportProviders)if(entry->service)entry->service();}
EndpointExchangeResult executeEndpointTransport(const EndpointExchangeRequest &request) {
    const auto *contract=endpointTransportForProtocol(request.declaration["protocol"]|"");
    const auto *entry=contract?provider(contract->id):nullptr;
    if(entry&&entry->exchange)return entry->exchange(request);
    EndpointExchangeResult result;result.failureState="TRANSPORT_UNAVAILABLE";return result;
}
const char *endpointTransportOperation(const String &operation,JsonObjectConst request,JsonObject response) {
    const auto *contract=endpointTransportForOperation(operation.c_str());
    const auto *entry=contract&&contract->compiled?provider(contract->id):nullptr;
    return entry&&entry->operation?entry->operation(operation,request,response):"FEATURE_NOT_COMPILED";
}
void appendEndpointTransportCapabilities(JsonObject data) {
    JsonObject operations=data["operations"].as<JsonObject>();
    for(size_t i=0;i<endpointTransportContractCount();++i) {
        const auto &contract=endpointTransportContractAt(i);if(!contract.compiled)continue;
        for(size_t op=0;op<contract.operationCount;++op)operations[contract.operations[op]]=true;
        const auto *entry=provider(contract.id);if(entry&&entry->capabilities)entry->capabilities(data);
    }
}
}
