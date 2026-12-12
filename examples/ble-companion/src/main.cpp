#include <Arduino.h>
#include "core/prakiva_log.h"
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <cmath>
#include "product/prakiva_ble_contract.h"

// Demonstration key only. Change on the test device and its Prakiva OUT endpoints.
static constexpr const char *ENDPOINT_KEY="change-me";
static SemaphoreHandle_t mutex;
static char input[513]={},output[513]="{}";
static bool pending=false,led=false;
static uint16_t owner=0xffff;
static uint32_t requests=0,lastRequest=0;
class Mailbox final:public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *characteristic,NimBLEConnInfo &info)override{
        if(!info.isEncrypted()||xSemaphoreTake(mutex,0)!=pdTRUE)return;
        const auto value=characteristic->getValue();
        if(!pending&&(owner==0xffff||owner==info.getConnHandle())&&value.size()&&value.size()<=512){
            owner=info.getConnHandle();memcpy(input,value.data(),value.size());input[value.size()]=0;output[0]=0;pending=true;
        }
        xSemaphoreGive(mutex);
    }
    void onRead(NimBLECharacteristic *characteristic,NimBLEConnInfo &info)override{
        if(xSemaphoreTake(mutex,0)!=pdTRUE){characteristic->setValue("{}");return;}
        characteristic->setValue(info.isEncrypted()&&owner==info.getConnHandle()&&*output?output:"{}");xSemaphoreGive(mutex);
    }
} mailbox;
class ServerCallbacks final:public NimBLEServerCallbacks {
    void onDisconnect(NimBLEServer*,NimBLEConnInfo &info,int)override{
        xSemaphoreTake(mutex,portMAX_DELAY);if(owner==info.getConnHandle()){owner=0xffff;pending=false;strcpy(output,"{}");}xSemaphoreGive(mutex);
        NimBLEDevice::startAdvertising();
    }
} callbacks;
void setup(){
    Serial.begin(115200);pinMode(TEST_LED_GPIO,OUTPUT);digitalWrite(TEST_LED_GPIO,LOW);
    mutex=xSemaphoreCreateMutex();if(!mutex)return;
    NimBLEDevice::init("Prakiva BLE Companion");NimBLEDevice::setMTU(517);
    NimBLEDevice::setSecurityAuth(true,false,true);NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    auto *server=NimBLEDevice::createServer();server->setCallbacks(&callbacks,false);
    auto *service=server->createService(prakiva::BLE_ENDPOINT_SERVICE);
    auto *request=service->createCharacteristic(prakiva::BLE_ENDPOINT_REQUEST,NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_ENC,512);
    auto *response=service->createCharacteristic(prakiva::BLE_ENDPOINT_RESPONSE,NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::READ_ENC,512);
    request->setCallbacks(&mailbox);response->setCallbacks(&mailbox);service->start();
    auto *advertising=NimBLEDevice::getAdvertising();advertising->setName("Prakiva BLE Companion");advertising->addServiceUUID(prakiva::BLE_ENDPOINT_SERVICE);advertising->enableScanResponse(true);advertising->start();
    PRAKIVA_LOGI("BLE_COMPANION", "Ready; address=%s; LED GPIO=%d",NimBLEDevice::getAddress().toString().c_str(),TEST_LED_GPIO);
}
void loop(){
    if(!mutex){delay(1000);return;}
    char message[513];uint16_t handle;
    xSemaphoreTake(mutex,portMAX_DELAY);if(!pending){xSemaphoreGive(mutex);delay(5);return;}strcpy(message,input);handle=owner;xSemaphoreGive(mutex);
    JsonDocument request,response;int code=400;
    if(!deserializeJson(request,message)&&request["v"]==1&&request["id"].is<uint32_t>()&&request["data"].is<JsonObject>()){
        response["id"]=request["id"];
        if(strcmp(request["key"]|"",ENDPOINT_KEY))code=401;
        else if(requests&&uint32_t(millis()-lastRequest)<1000)code=429;
        else if(request["path"]=="/temperature"){
            ++requests;lastRequest=millis();code=200;
            response["data"]["temperature"]=24.0+2.0*sin(double(millis())/30000.0);
            response["data"]["humidity"]=50.0+5.0*sin(double(millis())/45000.0);
            response["data"]["requests"]=requests;
        }else if(request["path"]=="/led"&&request["data"]["value"].is<double>()&&std::isfinite(request["data"]["value"].as<double>())){
            ++requests;lastRequest=millis();code=200;led=request["data"]["value"].as<double>()>0;
            digitalWrite(TEST_LED_GPIO,led?HIGH:LOW);response["data"]["value"]=led?1.0:0.0;response["data"]["requests"]=requests;
            PRAKIVA_LOGI("BLE_COMPANION", "LED=%s; accepted requests=%lu",led?"ON":"OFF",(unsigned long)requests);
        }else code=404;
    }
    response["v"]=1;response["code"]=code;if(code!=200)response["data"]["error"]=code==401?"UNAUTHENTICATED":code==429?"FLOOD_CONTROL":"INVALID_REQUEST";
    xSemaphoreTake(mutex,portMAX_DELAY);if(owner==handle){serializeJson(response,output,sizeof(output));pending=false;}xSemaphoreGive(mutex);
    delay(5);
}
