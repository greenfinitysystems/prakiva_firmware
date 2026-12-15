#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <cassert>
#include "core/prakiva_history.h"
#include "core/prakiva_data_acquisition.h"
#include "components/core/prakiva_sensor_driver.h"
HostSerial Serial;HostFilesystem hostFilesystem;HostLittleFS LittleFS;
static uint32_t epoch=1800000001,sampleTime=1800000001;static uint64_t revision=1;
static unsigned copies=0;static bool valid=true,clockValid=true;static double a=10,b=20;
uint32_t millis(){return epoch*1000U;}
struct Sensor:prakiva::ISensorDriver {bool begin()override{return true;}prakiva::ComponentStatus status()const override{return prakiva::ComponentStatus::Ready;}bool get(prakiva::SensorValue&)override{return false;}};
namespace prakiva {
bool isStorageReady(){return true;}bool getCurrentUnixTime(uint32_t &now){now=epoch;return clockValid;}
uint64_t sensorSnapshotRevision(){return revision;}
bool copySensorSnapshotEntry(const char *id,SensorSnapshotEntry &out){++copies;out={};out.readSucceeded=true;out.reading.valid=valid;out.reading.timestamp=sampleTime;out.reading.value.numericValue=String(!strcmp(id,"a")?a:b,4);out.reading.value.valueType=ValueType::Float64;return true;}
}
int main(){using namespace prakiva;
 ComponentRegistry registry;assert(registry.registerFactory("Sensor",[]{return static_cast<IComponent*>(new Sensor);}));assert(registry.create("a","Sensor"));assert(registry.create("b","Sensor"));
 JsonDocument manifest;manifest["history_policy"]["enabled"]=true;manifest["history_policy"]["aggregation_window_seconds"]=10;manifest["history_policy"]["retention_points"]=3;
 assert(history.begin(registry,manifest.as<JsonObjectConst>()));
 for(unsigned i=0;i<10000;++i)history.record();assert(copies==2);
 epoch=1800000010;history.record();history.flush();assert(copies==2);
 JsonDocument rows;assert(history.appendSensorHistory("a",3,rows.to<JsonArray>()));assert(rows.size()==1&&rows[0]["value"]==10);
 history.record();assert(copies==4); // The held sample still seeds the next window.
 ++revision;sampleTime=epoch=1800000011;a=30;b=40;history.record();assert(copies==6);
 ++revision;valid=false;sampleTime=epoch=1800000012;history.record();assert(copies==8);
 epoch=1800000020;history.record();history.flush();
 assert(history.appendSensorHistory("a",3,rows.to<JsonArray>()));assert(rows.size()==2&&rows[1]["value"]==20);
 history.record();assert(copies==10);
 epoch=1800000030;history.record();history.flush();assert(history.appendSensorHistory("a",3,rows.to<JsonArray>()));assert(rows[2]["value"].isNull());
 history.record();++revision;valid=true;sampleTime=epoch=1800000031;a=50;b=60;clockValid=false;const auto heldCopies=copies;history.record();assert(copies==heldCopies);clockValid=true;history.record();
 epoch=1800000040;history.record();hostFilesystem.failWrite=true;history.flush();++revision;history.record();const auto pendingCopies=copies;history.record();assert(copies==pendingCopies);hostFilesystem.failWrite=false;history.flush();history.record();assert(copies==pendingCopies+2);
 assert(history.appendSensorHistory("a",3,rows.to<JsonArray>()));assert(rows.size()==3&&rows[0]["value"]==20&&rows[1]["value"].isNull()&&rows[2]["value"]==50);
 ComponentRegistry changed;assert(changed.registerFactory("Sensor",[]{return static_cast<IComponent*>(new Sensor);}));assert(changed.create("b","Sensor"));assert(history.begin(changed,manifest.as<JsonObjectConst>()));
 assert(history.appendSensorHistory("b",3,rows.to<JsonArray>()));assert(rows.size()==3&&rows[0]["value"]==30&&rows[2]["value"]==60);
 puts("History passed: 10,000 unchanged-loop calls copy two sensor entries instead of 20,000; window averages/held samples, invalid gaps, clock recovery, write retry, retention and topology remapping preserved.");
}
