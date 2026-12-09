#include "core/prakiva_log.h"
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_calibration_service.h"
#include "product/prakiva_product_runtime.h"
#include <LittleFS.h>
#include <math.h>
#include <stdlib.h>
namespace prakiva {
namespace {
constexpr const char *PATH="/calibration.json";
constexpr const char *TEMP="/calibration.tmp";
constexpr const char *BACKUP="/calibration.bak";
bool numeric(JsonVariantConst v) {
    return v.is<double>() || v.is<float>() || v.is<int>() ||
           v.is<unsigned int>() || v.is<long>() || v.is<unsigned long>();
}
}
CalibrationService calibration;
int CalibrationService::find(const String &id) const {
    for(size_t i=0;i<count_;++i) if(entries_->values[i].componentId==id) return static_cast<int>(i);
    return -1;
}
bool CalibrationService::persist(const Entry *entries,size_t count,String &error) const {
    JsonDocument doc{psramJsonAllocator()};
    doc["schema_version"]=1;
    JsonArray sensors=doc["sensors"].to<JsonArray>();
    for(size_t i=0;i<count;++i) {
        JsonObject item=sensors.add<JsonObject>();
        item["component_id"]=entries[i].componentId;
        item["minimum"]=entries[i].minimum;
        item["maximum"]=entries[i].maximum;
        JsonArray points=item["points"].to<JsonArray>();
        for(size_t j=0;j<entries[i].count;++j) {
            JsonObject p=points.add<JsonObject>();
            p["raw"]=entries[i].points[j].raw;
            p["reference"]=entries[i].points[j].reference;
        }
    }
    if(doc.overflowed()) {error="Insufficient PSRAM for calibration";return false;}
    LittleFS.remove(TEMP);
    File f=LittleFS.open(TEMP,"w");
    if(!f) {error="Unable to open calibration temporary file";return false;}
    size_t written=serializeJson(doc,f);
    f.flush();f.close();
    if(!written) {LittleFS.remove(TEMP);error="Unable to write calibration";return false;}
    LittleFS.remove(BACKUP);
    const bool previous=LittleFS.exists(PATH);
    if(previous && !LittleFS.rename(PATH,BACKUP)) {LittleFS.remove(TEMP);error="Unable to preserve calibration backup";return false;}
    if(!LittleFS.rename(TEMP,PATH)) {
        if(previous) LittleFS.rename(BACKUP,PATH);
        LittleFS.remove(TEMP);error="Unable to commit calibration";return false;
    }
    LittleFS.remove(BACKUP);
    return true;
}
bool CalibrationService::begin() {
    count_=0;ready_=false;
    if(!entries_) entries_=makePsramObject<Entries>();
    if(!entries_) {PRAKIVA_LOGE("CALIBRATION", "PSRAM allocation failed");return false;}
    ready_=true;
    if(!LittleFS.exists(PATH) && LittleFS.exists(BACKUP)) LittleFS.rename(BACKUP,PATH);
    if(!LittleFS.exists(PATH)) return true;
    File f=LittleFS.open(PATH,"r");
    if(!f) {PRAKIVA_LOGE("CALIBRATION", "Storage read failed");ready_=false;return false;}
    JsonDocument doc{psramJsonAllocator()};
    DeserializationError parse=deserializeJson(doc,f);
    f.close();
    if(parse || doc["schema_version"].as<int>()!=1 || !doc["sensors"].is<JsonArray>()) {
        PRAKIVA_LOGE("CALIBRATION", "Invalid stored document; calibration disabled");ready_=false;count_=0;return false;
    }
    JsonArrayConst sensors=doc["sensors"].as<JsonArrayConst>();
    bool removed=false;
    for(JsonObjectConst item:sensors) {
        const char *id=item["component_id"]|"";auto *component=productComponentRegistry().find(id);
        if(!component||!component->asSensorDriver()){removed=true;continue;}
        if(count_>=MAX_SENSORS){ready_=false;return false;}
        Entry &entry=entries_->values[count_];
        entry.componentId=item["component_id"].as<String>();
        entry.minimum=item["minimum"].as<double>();
        entry.maximum=item["maximum"].as<double>();
        JsonArrayConst points=item["points"].as<JsonArrayConst>();
        if(entry.componentId.isEmpty() || !points || points.size()>CalibrationCurve::MAX_USER_POINTS) {ready_=false;count_=0;return false;}
        entry.count=points.size();size_t j=0;
        for(JsonObjectConst p:points) {
            if(!numeric(p["raw"]) || !numeric(p["reference"])) {ready_=false;count_=0;return false;}
            entry.points[j++]={p["raw"].as<double>(),p["reference"].as<double>()};
        }
        if(!entry.curve.prepare(entry.minimum,entry.maximum,entry.points,entry.count)) {ready_=false;count_=0;return false;}
        ++count_;
    }
    if(removed){String error;if(!persist(entries_->values,count_,error)){PRAKIVA_LOGE("CALIBRATION", "Retired sensor cleanup failed: %s",error.c_str());ready_=false;return false;}}
    PRAKIVA_LOGD("CALIBRATION", "Loaded %u sensor calibration records",static_cast<unsigned>(count_));
    return true;
}
bool CalibrationService::get(const String &id,JsonObject data,String &error) const {
    if(!ready_) {error="Calibration service unavailable";return false;}
    int index=find(id);
    data["component_id"]=id;
    data["calibrated"]=index>=0;
    JsonArray points=data["points"].to<JsonArray>();
    if(index>=0) {
        const Entry &e=entries_->values[index];
        data["minimum"]=e.minimum;data["maximum"]=e.maximum;
        for(size_t i=0;i<e.count;++i) {
            JsonObject p=points.add<JsonObject>();p["raw"]=e.points[i].raw;p["reference"]=e.points[i].reference;
        }
    }
    return true;
}
bool CalibrationService::set(const String &id,double minimum,double maximum,JsonArrayConst points,String &error) {
    if(!ready_) {error="Calibration service unavailable";return false;}
    if(!points || points.size()>CalibrationCurve::MAX_USER_POINTS) {error="Invalid calibration point count";return false;}
    int index=find(id);
    if(index<0 && count_>=MAX_SENSORS) {error="Calibration capacity exceeded";return false;}
    // Prepare and validate before changing live state or persistent data.
    CalibrationPoint parsed[CalibrationCurve::MAX_USER_POINTS]={};
    size_t n=0;
    for(JsonVariantConst v:points) {
        if(!v.is<JsonObjectConst>() || !numeric(v["raw"]) || !numeric(v["reference"])) {error="Points require numeric raw and reference";return false;}
        parsed[n++]={v["raw"].as<double>(),v["reference"].as<double>()};
    }
    CalibrationCurve candidate;
    if(!candidate.prepare(minimum,maximum,parsed,n)) {error="Invalid calibration points or sensor bounds";return false;}
    // Never overwrite a live calibration until the durable commit succeeds.
    Entry &target=entries_->values[index<0?count_:static_cast<size_t>(index)];
    Entry backup=target;
    target.componentId=id;target.minimum=minimum;target.maximum=maximum;target.count=n;
    for(size_t i=0;i<n;++i) target.points[i]=parsed[i];
    target.curve=candidate;
    size_t newCount=count_+(index<0?1:0);
    if(!persist(entries_->values,newCount,error)) {target=backup;return false;}
    count_=newCount;
    return true;
}
bool CalibrationService::clear(const String &id,String &error) {
    if(!ready_) {error="Calibration service unavailable";return false;}
    int index=find(id);
    if(index<0) return true;
    // Temporarily remove by swapping the final entry; rollback if commit fails.
    Entry old=entries_->values[index];Entry last=entries_->values[count_-1];
    if(static_cast<size_t>(index)!=count_-1) entries_->values[index]=last;
    if(!persist(entries_->values,count_-1,error)) {entries_->values[index]=old;entries_->values[count_-1]=last;return false;}
    --count_;return true;
}
bool CalibrationService::correct(const String &id,const SensorValue &raw,SensorValue &out) const {
    out=raw;
    if(!ready_) return false;
    int index=find(id);
    if(index<0 || !raw.valid || raw.status!=MeasurementStatus::Ok || !raw.value.isValid()) return false;
    const char *start=raw.value.numericValue.c_str();char *end=nullptr;
    double x=strtod(start,&end);
    if(start==end || *end!='\0' || !isfinite(x)) return false;
    const Entry &e=entries_->values[index];
    if(x<e.minimum || x>e.maximum) return false;
    double y=e.curve.correct(x);
    if(!isfinite(y)) return false;
    if(y<e.minimum) y=e.minimum;
    if(y>e.maximum) y=e.maximum;
    out.value.numericValue=String(y,6);
    out.value.valueType=ValueType::Float64;
    return true;
}
}
