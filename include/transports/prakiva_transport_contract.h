#pragma once
#include <ArduinoJson.h>
#include <string>
#include <stddef.h>
namespace prakiva {
// Pure declaration/configuration hooks. No radio, Wi-Fi or live state access here.
struct EndpointTransportContract {
    const char *id;
    bool compiled;
    const char *const *protocols;
    size_t protocolCount;
    const char *configurationKey;
    const char *connectionField;
    bool httpRoutes;
    const char *const *operations;
    size_t operationCount;
    bool (*validateEndpoint)(JsonObjectConst,std::string &);
    bool (*validateConfiguration)(JsonObjectConst,std::string &);
};
const EndpointTransportContract *endpointTransportForProtocol(const char *protocol);
const EndpointTransportContract *endpointTransportForOperation(const char *operation);
bool validateCompiledEndpointTransports(JsonObjectConst configuration,std::string &error);
bool validateEndpointTransportConfiguration(JsonObjectConst configuration,std::string &error);
size_t endpointTransportContractCount();
const EndpointTransportContract &endpointTransportContractAt(size_t index);
}
