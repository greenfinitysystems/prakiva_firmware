#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cstring>
namespace prakiva {
enum class NetworkPhase:uint8_t {Maintenance,HttpServer,ApiProcessing,ResponseSend,Discovery,PasswordHash,Count};
constexpr size_t NETWORK_PHASE_COUNT=static_cast<size_t>(NetworkPhase::Count);
inline const char *networkPhaseName(size_t phase) {
    static const char *const names[]={"maintenance_us","http_server_us","api_processing_us","response_send_us","discovery_us","password_hash_us"};
    return phase<NETWORK_PHASE_COUNT?names[phase]:"unknown";
}
enum class HttpHandlerKind:uint8_t {None,Protocol,IncomingEndpoint,Health,OtaUpload,NotFound};
constexpr size_t API_OPERATION_COUNT=20;
inline const char *httpHandlerName(HttpHandlerKind kind) {
    static const char *const names[]={"none","protocol","incoming_endpoint","health","ota_upload","not_found"};
    size_t index=static_cast<size_t>(kind);return index<sizeof(names)/sizeof(*names)?names[index]:"unknown";
}
inline const char *apiOperationName(size_t index) {
    // Only these fixed labels may be retained. Never retain a caller-provided string.
    static const char *const names[API_OPERATION_COUNT]={"none","other","authenticate_owner","claim_controller","change_owner_password","reset_controller",
        "get_capabilities","get_configuration","prepare_configuration","set_configuration","get_system_diagnostics",
        "get_device_info","get_setup_status","get_capability","get_functions","get_resources","get_events","get_procedures","validate_session","get_authentication_result"};
    return index<sizeof(names)/sizeof(*names)?names[index]:"other";
}
inline uint8_t classifyApiOperation(const char *operation) {
    if(!operation||strlen(operation)>48)return 1;
    for(uint8_t i=2;i<API_OPERATION_COUNT;++i)if(!strcmp(operation,apiOperationName(i)))return i;
    return 1;
}
struct NetworkTiming {
    uint64_t phases[NETWORK_PHASE_COUNT]={};
    uint64_t handlerUs=0,beforeHandlerUs=0,afterHandlerUs=0,passwordCalls=0;
    HttpHandlerKind handler=HttpHandlerKind::None;
    bool handlerEntered=false;
    uint8_t operation=0;
};
class NetworkProfile {
    uint64_t httpStart=0,handlerStart=0,handlerEnd=0;
    bool httpActive=false,handlerSeen=false;
public:
    NetworkTiming current;
    void reset(){current=NetworkTiming{};httpStart=handlerStart=handlerEnd=0;httpActive=handlerSeen=false;}
    void add(NetworkPhase phase,uint64_t us){size_t i=static_cast<size_t>(phase);if(i<NETWORK_PHASE_COUNT)current.phases[i]+=us;if(phase==NetworkPhase::PasswordHash)++current.passwordCalls;}
    void beginHttp(uint64_t now){httpStart=now;httpActive=true;handlerSeen=false;}
    void identify(HttpHandlerKind kind){current.handler=kind;}
    void beginHandler(HttpHandlerKind kind,uint64_t now){identify(kind);current.handlerEntered=true;handlerStart=now;if(httpActive&&!handlerSeen){current.beforeHandlerUs=now>=httpStart?now-httpStart:0;handlerSeen=true;}}
    void endHandler(uint64_t now){current.handlerUs+=now>=handlerStart?now-handlerStart:0;handlerEnd=now;}
    void endHttp(uint64_t now){add(NetworkPhase::HttpServer,now>=httpStart?now-httpStart:0);if(handlerSeen)current.afterHandlerUs=now>=handlerEnd?now-handlerEnd:0;httpActive=false;}
};
}
