#include "transports/prakiva_endpoint_transport.h"
#include <utility>
#include "core/prakiva_ble.h"
#include "product/prakiva_ble_contract.h"
namespace prakiva {namespace {
EndpointExchangeResult exchange(const EndpointExchangeRequest &request) {
    auto response=executeBleRequest(request.declaration,request.requestConfig,request.timeValid,request.unixTime,request.arguments,request.argumentSchema);
    EndpointExchangeResult result;result.statusCode=response.statusCode;result.succeeded=response.statusCode>=200&&response.statusCode<300;
    result.timedOut=response.statusCode==-11;result.responseBody=std::move(response.responseBody);
    result.failureState=response.dependencyUnavailable?"DEPENDENCY_UNAVAILABLE":"BLE_ERROR";
    return result;
}
void capabilities(JsonObject data) {
    auto ble=data["ble_capabilities"].to<JsonObject>();ble["contract_version"]=1;
    ble["max_connections"]=BLE_CONNECTION_LIMIT;ble["max_message_bytes"]=BLE_MESSAGE_LIMIT;
}
}
extern const EndpointTransportProvider bleEndpointTransportProvider={"ble",beginBle,serviceBle,exchange,bleOperation,capabilities};
}
