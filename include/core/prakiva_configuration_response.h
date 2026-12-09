#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

namespace prakiva {
namespace configuration_response_detail {
// ArduinoJson's String writer clears its destination on construction. This
// writer deliberately appends so the second serialization retains the envelope.
class StringAppender {
    String &destination;
public:
    explicit StringAppender(String &output):destination(output){}
    size_t write(uint8_t byte) {
        const char character=static_cast<char>(byte);
        return destination.concat(&character,1)?1:0;
    }
    size_t write(const uint8_t *bytes,size_t count) {
        return destination.concat(reinterpret_cast<const char *>(bytes),count)?count:0;
    }
};
}

// Add data.configuration without allocating a second copy of its JSON tree.
inline bool serializeConfigurationResponse(JsonObjectConst envelope,
    JsonObjectConst configuration,String &output) {
    if(!envelope["data"].is<JsonObjectConst>() ||
       !envelope["data"]["configuration"].isUnbound())return false;
    constexpr char field[]=",\"configuration\":";
    const size_t envelopeBytes=measureJson(envelope);
    const size_t configurationBytes=measureJson(configuration);
    const size_t expected=envelopeBytes+sizeof(field)-1+configurationBytes;
    output="";
    if(!output.reserve(expected))return false;
    configuration_response_detail::StringAppender writer(output);
    if(serializeJson(envelope,writer)!=envelopeBytes || output.length()!=envelopeBytes ||
       envelopeBytes<2 || output[envelopeBytes-2]!='}' || output[envelopeBytes-1]!='}')return false;
    output.remove(envelopeBytes-2);
    if(!output.concat(field))return false;
    if(serializeJson(configuration,writer)!=configurationBytes)return false;
    return output.concat("}}") && output.length()==expected;
}
}
