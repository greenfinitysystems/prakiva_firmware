#include "transports/prakiva_endpoint_transport.h"
#include <utility>
#include "components/core/prakiva_remote_http_transport.h"
#include <WiFi.h>
namespace prakiva {namespace {
EndpointExchangeResult exchange(const EndpointExchangeRequest &request) {
    EndpointExchangeResult result;result.failureState="OFFLINE";
    if(WiFi.status()!=WL_CONNECTED)return result;
    auto response=executeRemoteHttpRequest(request.declaration["protocol"]|"",request.declaration["endpoint_uri"]|"",
        request.requestConfig,request.timeValid,request.unixTime,nullptr,nullptr,request.arguments,request.argumentSchema);
    result.statusCode=response.statusCode;result.succeeded=response.statusCode>=200&&response.statusCode<300;
    result.timedOut=response.statusCode==-11;result.responseBody=std::move(response.responseBody);
    result.failureState=response.dependencyUnavailable?"DEPENDENCY_UNAVAILABLE":"HTTP_ERROR";
    return result;
}
}
extern const EndpointTransportProvider httpEndpointTransportProvider={"http",nullptr,nullptr,exchange,nullptr,nullptr};
}
