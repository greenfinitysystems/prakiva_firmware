#include "core/prakiva_ota_security.h"
#include "core/prakiva_firmware_identity.h"
#include "core/prakiva_device.h"
#include "core/prakiva_psram_allocator.h"
#include "product/prakiva_product_specification.h"
#include <vector>
#include <cassert>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if(!(expr)){fprintf(stderr,"failed line %d: %s\n",__LINE__,#expr);exit(2);} } while(0)
bool otaSignatureValid=true;
std::vector<unsigned char> flash;
int esp_partition_read(const esp_partition_t*,size_t offset,void *data,size_t n){
    if(offset>flash.size()||n>flash.size()-offset)return -1;
    memcpy(data,flash.data()+offset,n);return 0;
}
void delay(unsigned long){}
namespace prakiva {
const FirmwareIdentity &getFirmwareIdentity(){
    static FirmwareIdentity identity={"PRKV-ID-V1-2026","unused","1.0","ESP32-S3","0.1.0","host",11632,"0.1.0"};return identity;
}
const DeviceInfo &getDeviceInfo(){static DeviceInfo device={"test","0.1.0","ESP32-S3","host","0.1.0"};return device;}
struct Allocator final:ArduinoJson::Allocator{
    void *allocate(size_t n)override{return malloc(n);}
    void deallocate(void *p)override{free(p);}
    void *reallocate(void *p,size_t n)override{return realloc(p,n);}
};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator allocator;return &allocator;}
}
int main(){
    setbuf(stdout,nullptr);setbuf(stderr,nullptr);
    using namespace prakiva;
    JsonDocument spec;CHECK(!deserializeJson(spec,PRAKIVA_PRODUCT_SPEC,DeserializationOption::NestingLimit(30)));
    FirmwareIdentity candidate=getFirmwareIdentity();
    strcpy(candidate.product,spec["specification"]["product_id"].as<const char*>());
    candidate.sequence=11633;strcpy(candidate.productVersion,"1.2.0");
    JsonDocument manifest;
    manifest["manifest_version"]=1;manifest["release_sequence"]=candidate.sequence;
    manifest["product_id"]=candidate.product;manifest["hardware_revision"]=candidate.revision;
    manifest["hardware_family"]=candidate.family;manifest["firmware_version"]=candidate.version;
    manifest["firmware_build"]=candidate.build;manifest["product_version"]=candidate.productVersion;
    manifest["sha256"]=std::string(64,'a');manifest["size_bytes"]=2048;
    auto encode=[&](){String json;serializeJson(manifest,json);return json;};
    size_t bytes=0;String hash;
    CHECK(!verifyOtaManifest(encode(),"00",bytes,hash));
    otaSignatureValid=false;CHECK(!strcmp(verifyOtaManifest(encode(),"00",bytes,hash),"OTA_INVALID_SIGNATURE"));otaSignatureValid=true;
    manifest["release_sequence"]=11632;CHECK(!strcmp(verifyOtaManifest(encode(),"00",bytes,hash),"OTA_DOWNGRADE"));manifest["release_sequence"]=11633;
    manifest.remove("product_version");CHECK(!strcmp(verifyOtaManifest(encode(),"00",bytes,hash),"OTA_INVALID_MANIFEST"));manifest["product_version"]="1.2.0";
    const esp_partition_t partition{};
    for(size_t offset: {size_t(0),size_t(1009),size_t(1023),size_t(2040)}){
        flash.assign(offset+sizeof(candidate)+32,0xff);memcpy(flash.data()+offset,&candidate,sizeof(candidate));
        CHECK(!verifyStagedIdentity(&partition,flash.size(),encode()));
        manifest["product_version"]="wrong";CHECK(!strcmp(verifyStagedIdentity(&partition,flash.size(),encode()),"OTA_IDENTITY_MISMATCH"));manifest["product_version"]="1.2.0";
    }
    flash.assign(2*sizeof(candidate),0xff);memcpy(flash.data(),&candidate,sizeof(candidate));memcpy(flash.data()+sizeof(candidate),&candidate,sizeof(candidate));
    CHECK(!strcmp(verifyStagedIdentity(&partition,flash.size(),encode()),"OTA_IDENTITY_AMBIGUOUS"));
    flash.assign(244,0xff);memcpy(flash.data(),&candidate,244);
    CHECK(!strcmp(verifyStagedIdentity(&partition,flash.size(),encode()),"OTA_IDENTITY_INVALID"));
    candidate.productVersion[31]='x';flash.resize(sizeof(candidate));memcpy(flash.data(),&candidate,sizeof(candidate));
    CHECK(!strcmp(verifyStagedIdentity(&partition,flash.size(),encode()),"OTA_IDENTITY_INVALID"));
    puts("Production OTA identity passed: product version, signature rejection, sequence floor, legacy prefix, chunk boundaries, duplicate/truncated/noncanonical records.");
}
