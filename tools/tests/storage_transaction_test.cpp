#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <cassert>
#include "core/prakiva_storage.h"
#include "core/prakiva_configuration_response.h"
HostSerial Serial;HostFilesystem hostFilesystem;HostLittleFS LittleFS;
namespace prakiva {
struct Allocator:ArduinoJson::Allocator{void *allocate(size_t n)override{return malloc(n);}void deallocate(void *p)override{free(p);}void *reallocate(void *p,size_t n)override{return realloc(p,n);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
bool migrateSensorSources(JsonObject,String &){return true;}bool migrateUserComponents(JsonObject,String &){return true;}bool migrateEndpoints(JsonObject,String &){return true;}bool migrateChannels(JsonObject,String &){return true;}
}
int main(int argc,char **argv){using namespace prakiva;
 if(argc>1&&!strcmp(argv[1],"bad-marker")){
   hostFilesystem.files["/configuration.json"]=std::make_shared<std::string>("preserve me");
   hostFilesystem.files["/configuration.ignore-once"]=std::make_shared<std::string>("");
   assert(!beginStorage()&&!configurationBypassed());assert(std::string(storageStartupError()).find("bypass marker")!=std::string::npos);assert(*hostFilesystem.files["/configuration.json"]=="preserve me");
   String error;assert(bypassUserConfigurationOnce(error));assert(*hostFilesystem.files["/configuration.ignore-once"]=="1");
   puts("Recovery marker passed: incomplete marker cannot silently bypass configuration; explicit repair persists a verified marker.");return 0;
 }
 if(argc>1&&!strcmp(argv[1],"bypass")){
   const std::string raw="invalid saved JSON";
   hostFilesystem.files["/configuration.json"]=std::make_shared<std::string>(raw);
   hostFilesystem.files["/configuration.ignore-once"]=std::make_shared<std::string>("1");
   hostFilesystem.files["/configuration.bak"]=std::make_shared<std::string>(R"({"configuration_timestamp":1800000000,"configuration":{"wrong":"must not replace the original"}})");
   assert(beginStorage()&&configurationBypassed());String text,error,code;uint32_t time=0;
   assert(!LittleFS.exists("/configuration.ignore-once"));assert(*hostFilesystem.files["/configuration.json"]==raw);
   assert(!loadConfigurationJson(text,time,code,error)&&code=="CONFIGURATION_NOT_FOUND");
   assert(exportRecoveryConfiguration(false,text,error)&&std::string(text.c_str())==raw);
   assert(clearUserConfigurationForRecovery(error));assert(!savedConfigurationPresent()&&recoveryArchivePresent());
   assert(!LittleFS.exists("/configuration.bak"));assert(exportRecoveryConfiguration(true,text,error)&&std::string(text.c_str())==raw);
   puts("Recovery bypass passed: consumed once, invalid original preserved, no backup replacement, explicit quarantine.");return 0;
 }
 // Exercise the real response assembler with the pinned ArduinoJson String writer.
 // Repeated serializeJson(..., String) calls clear the success envelope.
 JsonDocument envelope,candidate,decoded;
 envelope["request_id"]="prepare-test";envelope["protocol_version"]="0.1";envelope["status"]="ok";
 envelope["data"]["base_revision"]=7;envelope["data"]["reboot_required"]=false;
 candidate.to<JsonObject>();String response="previous response";
 assert(serializeConfigurationResponse(envelope.as<JsonObjectConst>(),candidate.as<JsonObjectConst>(),response));
 assert(!deserializeJson(decoded,response));assert(decoded["status"]=="ok"&&decoded["data"]["configuration"].is<JsonObject>());
 candidate["procedures"]["blink"]["source"]="for i=1,2 do procedure.wait(500) end\n-- \"escaped\"";
 candidate["enabled"]=false;candidate["zero"]=0;
 candidate["app_configuration"]["padding"]=std::string(26115,'x');
 assert(serializeConfigurationResponse(envelope.as<JsonObjectConst>(),candidate.as<JsonObjectConst>(),response));
 assert(!deserializeJson(decoded,response));assert(decoded["request_id"]=="prepare-test"&&decoded["status"]=="ok");
 assert(decoded["data"]["base_revision"]==7&&decoded["data"]["reboot_required"]==false);
 assert(decoded["data"]["configuration"]["enabled"]==false&&decoded["data"]["configuration"]["zero"]==0);
 assert(decoded["data"]["configuration"]["procedures"]["blink"]["source"]==candidate["procedures"]["blink"]["source"]);
 assert(decoded["data"]["configuration"]["app_configuration"]["padding"].as<JsonString>().size()==26115);
 assert(response[response.length()-2]=='}'&&response[response.length()-1]=='}');
 assert(response.length()==measureJson(envelope)+measureJson(candidate)+strlen(",\"configuration\":"));
 String overwritten=response;serializeJson(candidate,overwritten);
 assert(!deserializeJson(decoded,overwritten)&&decoded["status"].isUnbound());
 puts("Configuration response: success envelope, revisions, empty/26 KiB declarations and escaping preserved; destructive String serialization reproduced.");
 const bool recover=argc>1&&!strcmp(argv[1],"recover"),legacy=argc>1&&!strcmp(argv[1],"legacy");
 if(recover){hostFilesystem.files["/configuration.json"]=std::make_shared<std::string>("corrupt");hostFilesystem.files["/configuration.bak"]=std::make_shared<std::string>(R"({"configuration_revision":9,"configuration_timestamp":1800000000,"configuration":{"value":1}})");}
 if(legacy)hostFilesystem.files["/configuration.json"]=std::make_shared<std::string>(R"({"configuration_timestamp":1800000000,"configuration":{"value":1}})");
 assert(beginStorage());assert(configurationRevision()==(recover?9:0));
 String code,error,readback;uint32_t timestamp=0;
 if(recover||legacy)assert(loadConfigurationJson(readback,timestamp,code,error));
 JsonDocument config;config["value"]=1;config["nested"]["profile"]["unchanged"]=true;
 const uint32_t base=configurationRevision();assert(saveConfiguration(config.as<JsonVariantConst>(),1800000000,code,error));assert(configurationRevision()==base+1);
 assert(loadConfigurationJson(readback,timestamp,code,error)&&timestamp==1800000000);const std::string original=readback.c_str();
 JsonDocument expected;expected["revision"]=base+1;assert(configurationRevisionMatches(expected["revision"],configurationRevision()));expected["revision"]=base;assert(!configurationRevisionMatches(expected["revision"],configurationRevision()));expected["revision"]="1";assert(!configurationRevisionMatches(expected["revision"],configurationRevision()));
 config["value"]=2;
 for(int fault=0;fault<5;++fault){
   hostFilesystem.failWrite=fault==0;hostFilesystem.failBackup=fault==1;hostFilesystem.failCommit=fault==2;hostFilesystem.corruptTemp=fault==3;hostFilesystem.badCommittedSize=fault==4;
   assert(!saveConfiguration(config.as<JsonVariantConst>(),1800000000,code,error));assert(configurationRevision()==base+1);
   hostFilesystem.failWrite=hostFilesystem.failBackup=hostFilesystem.failCommit=hostFilesystem.corruptTemp=hostFilesystem.badCommittedSize=false;
   assert(loadConfigurationJson(readback,timestamp,code,error)&&std::string(readback.c_str())==original);
 }
 assert(saveConfiguration(config.as<JsonVariantConst>(),1800000000,code,error));assert(configurationRevision()==base+2); // Same-second saves still get distinct revisions.
 const size_t bytes=configurationRecordBytes(config.as<JsonVariantConst>(),1800000000,configurationRevision());assert(bytes==hostFilesystem.files["/configuration.json"]->size());
 config["large"]=std::string(49152,'x');assert(!saveConfiguration(config.as<JsonVariantConst>(),1800000000,code,error));assert(code=="CONFIGURATION_TOO_LARGE"&&configurationRevision()==base+2);
 // Recovery never formats storage or touches unrelated files. Failed removal/rename
 // retains the active model; completed quarantine cannot resurrect from backup.
 hostFilesystem.files["/history.keep"]=std::make_shared<std::string>("keep");
 const std::string rawRecord=*hostFilesystem.files["/configuration.json"];
 hostFilesystem.failRemovePath="/configuration.bak";
 assert(!clearUserConfigurationForRecovery(error)&&savedConfigurationPresent());
 hostFilesystem.failRemovePath="";hostFilesystem.failQuarantine=true;
 assert(!clearUserConfigurationForRecovery(error)&&savedConfigurationPresent());
 assert(*hostFilesystem.files["/configuration.json"]==rawRecord);
 hostFilesystem.failQuarantine=false;assert(clearUserConfigurationForRecovery(error));
 assert(!savedConfigurationPresent()&&recoveryArchivePresent()&&configurationRevision()==0);
 assert(!LittleFS.exists("/configuration.tmp")&&!LittleFS.exists("/configuration.bak"));
 assert(exportRecoveryConfiguration(true,readback,error)&&std::string(readback.c_str())==rawRecord);
 assert(*hostFilesystem.files["/history.keep"]=="keep");
 assert(!loadConfigurationJson(readback,timestamp,code,error)&&code=="CONFIGURATION_NOT_FOUND");
 assert(saveConfiguration(config["small"].to<JsonObject>(),1800000000,code,error));
 hostFilesystem.failWrite=true;assert(!bypassUserConfigurationOnce(error)&&!LittleFS.exists("/configuration.ignore-once"));
 hostFilesystem.failWrite=false;assert(bypassUserConfigurationOnce(error)&&LittleFS.exists("/configuration.ignore-once"));
 puts("Production configuration storage passed: revisions, legacy loading, recovery, same-second saves, record budgets and write/verify/rename failure rollback.");
}
