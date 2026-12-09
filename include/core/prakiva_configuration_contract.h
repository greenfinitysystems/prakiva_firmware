#pragma once
#include <ArduinoJson.h>
#include <cstdio>
#include <cstdint>
namespace prakiva {
constexpr size_t MAX_CONFIGURATION_RECORD_BYTES=48*1024;
inline size_t configurationRecordBytes(JsonVariantConst configuration,uint32_t timestamp,uint32_t revision) {
    char prefix[128];
    const int length=snprintf(prefix,sizeof(prefix),"{\"configuration_revision\":%lu,\"configuration_timestamp\":%lu,\"configuration\":",static_cast<unsigned long>(revision),static_cast<unsigned long>(timestamp));
    return length>0?static_cast<size_t>(length)+measureJson(configuration)+1:SIZE_MAX;
}
inline bool configurationRevisionMatches(JsonVariantConst expected,uint32_t current) {
    return expected.is<uint32_t>()&&expected.as<uint32_t>()==current;
}
}
