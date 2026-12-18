#pragma once
#include "transports/prakiva_transport_contract.h"
namespace prakiva {
bool validateBleEndpointTransport(JsonObjectConst,std::string &);
bool validateBleConfiguration(JsonObjectConst,std::string &);
}
