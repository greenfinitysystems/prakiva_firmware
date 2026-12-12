#include "core/prakiva_log.h"
#include "core/prakiva_psram_object.h"
#include "core/prakiva_data_acquisition.h"
#include "components/core/prakiva_sensor_driver.h"
#include "core/prakiva_time.h"
#include "core/prakiva_calibration_service.h"
#include "scripting/prakiva_functions.h"
#include <time.h>
#include <algorithm>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <esp_timer.h>
#include <esp_system.h>
#include "core/prakiva_cycle_settings.h"

namespace prakiva {
namespace {
ISensorDriver *drivers[MAX_COMPONENT_INSTANCES] = {};
size_t count = 0;
bool ready = false;
SemaphoreHandle_t snapshotMutex = nullptr;
struct NativeProgress {uint32_t timestamp=0;String numeric,id;uint64_t capturedAt=0;bool valid=false;};
struct AcquisitionState {
    SensorSnapshot currentSnapshot, stagingSnapshot;
    NativeProgress nativeProgress[MAX_COMPONENT_INSTANCES];
};
PsramObject<AcquisitionState> state;
bool acquired=false;uint32_t lastAcquisition=0;
bool serviced=false;uint32_t lastService=0;
void readDateTime(SystemDateTimeValue &value) {
    value=SystemDateTimeValue{};
    uint32_t now=0;
    if(!getCurrentUnixTime(now))return;
    const time_t localEpoch=static_cast<time_t>(static_cast<int64_t>(now)+static_cast<int64_t>(getScheduleOffsetMinutes())*60);
    struct tm parts;
    if(!gmtime_r(&localEpoch,&parts))return;
    value.unixTimestamp=now;value.year=parts.tm_year+1900;value.month=parts.tm_mon+1;
    value.day=parts.tm_mday;value.weekday=parts.tm_wday==0?7:parts.tm_wday;
    value.hour=parts.tm_hour;value.minute=parts.tm_min;value.second=parts.tm_sec;value.valid=true;
}
class SnapshotLock {
public:
    SnapshotLock() : locked(snapshotMutex && xSemaphoreTake(snapshotMutex, portMAX_DELAY) == pdTRUE) {}
    ~SnapshotLock() { if (locked) xSemaphoreGive(snapshotMutex); }
    explicit operator bool() const { return locked; }
    SnapshotLock(const SnapshotLock &) = delete;
    SnapshotLock &operator=(const SnapshotLock &) = delete;
private:
    bool locked;
};
}

String nextAcquisitionSampleId() {
    static const uint32_t boot=esp_random();static uint64_t sequence=0;
    char text[64];snprintf(text,sizeof(text),"%08lx-%llu",static_cast<unsigned long>(boot),static_cast<unsigned long long>(++sequence));return String(text);
}

bool beginDataAcquisition(ComponentRegistry &registry) {
    if (!snapshotMutex) snapshotMutex = xSemaphoreCreateMutex();
    if (!snapshotMutex) return false;
    SnapshotLock lock;
    if (!lock) return false;
    if (!state) state = makePsramObject<AcquisitionState>();
    if (!state) { PRAKIVA_LOGE("SENSORS", "PSRAM allocation failed"); return false; }
    count = 0;
    for (size_t i=0; i<registry.instanceCount() && count<MAX_COMPONENT_INSTANCES; ++i) {
        const char *id = registry.componentIdAt(i);
        IComponent *component = id ? registry.find(id) : nullptr;
        ISensorDriver *driver = component ? component->asSensorDriver() : nullptr;
        if (!driver) continue;
        state->currentSnapshot.sensors[count].componentId = id;
        state->currentSnapshot.sensors[count].reading = SensorValue{};
        state->currentSnapshot.sensors[count].rawReading = SensorValue{};
        state->currentSnapshot.sensors[count].readSucceeded = false;
        drivers[count] = driver;
        ++count;
    }
    state->currentSnapshot.sensorCount = count;
    state->stagingSnapshot = state->currentSnapshot;
    acquired=false;serviced=false;
    ready = true;
    PRAKIVA_LOGI("SENSORS", "Ready: sensors=%u", static_cast<unsigned>(count));
    return true;
}

bool copySensorSnapshot(SensorSnapshot &out) {
    SnapshotLock lock;
    if (!lock || !ready) return false;
    out = state->currentSnapshot;
    return true;
}
bool dataAcquisitionReady(){return ready;}
void restartAcquisitionCadence(){acquired=false;serviced=false;}
bool acquireDebugSensors(SensorSnapshot &out) {
    if(!ready||!state)return false;
    out=state->currentSnapshot;
    out.monotonicMilliseconds=uint64_t(esp_timer_get_time())/1000ULL;
    readDateTime(out.datetime);
    for(size_t i=0;i<count;++i){
        drivers[i]->update();
        auto &entry=out.sensors[i];SensorValue value;
        entry.readSucceeded=drivers[i]->get(value);
        entry.rawReading=value;entry.reading=value;
        entry.sampleId=nextAcquisitionSampleId();
        const auto &previous=state->nativeProgress[i];
        entry.sampleAtMs=previous.valid&&previous.timestamp==value.timestamp&&previous.numeric==value.value.numericValue?previous.capturedAt:out.monotonicMilliseconds;
        entry.freshnessKnown=value.timestamp!=0;
        entry.freshnessLimitMs=std::max<uint32_t>(15000,controllerCycleSeconds()*2000+4000);
    }
    return true;
}
bool copySnapshotDateTime(SystemDateTimeValue &out) {
    SnapshotLock lock;
    if (!lock || !ready) return false;
    // Calendar triggers observe the live clock independently of sensor cycles.
    readDateTime(out);
    return true;
}

void updateDataAcquisition() {
    if (!ready) return;
    const uint32_t acquisitionNow=millis();
    // Hardware conversion progress is independent of snapshot publication.
    if(!serviced||uint32_t(acquisitionNow-lastService)>=100) {
        serviced=true;lastService=acquisitionNow;
        for(size_t i=0;i<count;++i)drivers[i]->update();
    }
    if(acquired&&uint32_t(acquisitionNow-lastAcquisition)<controllerCycleSeconds()*1000U)return;
    acquired=true;lastAcquisition=acquisitionNow;
    const uint64_t capturedAt=uint64_t(esp_timer_get_time())/1000ULL;
    state->stagingSnapshot.monotonicMilliseconds=capturedAt;
    readDateTime(state->stagingSnapshot.datetime);
    for (size_t i=0; i<count; ++i) {
        SensorValue latest;
        const bool succeeded = drivers[i]->get(latest);
        auto &progress=state->nativeProgress[i];auto &entry=state->stagingSnapshot.sensors[i];
        if(succeeded&&latest.valid) {
            if(!progress.valid||progress.timestamp!=latest.timestamp||progress.numeric!=latest.value.numericValue){progress.id=nextAcquisitionSampleId();progress.capturedAt=capturedAt;}
            progress.valid=true;progress.timestamp=latest.timestamp;progress.numeric=latest.value.numericValue;
            entry.sampleId=progress.id;entry.sampleAtMs=progress.capturedAt;entry.freshnessKnown=latest.timestamp!=0;
            entry.freshnessLimitMs=std::max<uint32_t>(15000,controllerCycleSeconds()*2000+4000);
        } else {progress.valid=false;entry.sampleId="";entry.freshnessKnown=false;}
        state->stagingSnapshot.sensors[i].readSucceeded = succeeded;
        if (succeeded) {
            state->stagingSnapshot.sensors[i].rawReading = latest;
            SensorValue calibrated;
            if (calibration.correct(state->stagingSnapshot.sensors[i].componentId, latest, calibrated))
                state->stagingSnapshot.sensors[i].reading = calibrated;
            else state->stagingSnapshot.sensors[i].reading = latest;
        }
        else {
            state->stagingSnapshot.sensors[i].rawReading.valid = false;
            state->stagingSnapshot.sensors[i].rawReading.status = MeasurementStatus::Error;
            state->stagingSnapshot.sensors[i].reading.valid = false;
            state->stagingSnapshot.sensors[i].reading.status = MeasurementStatus::Error;
        }
    }
    updateFunctions(state->stagingSnapshot);
    // Only the acquisition owner writes state->stagingSnapshot. Readers see a complete cycle.
    SnapshotLock lock;
    if (lock) state->currentSnapshot = state->stagingSnapshot;
}

size_t sensorSnapshotCount() {
    SnapshotLock lock;
    return (lock && ready) ? state->currentSnapshot.sensorCount : 0;
}
bool copySensorSnapshotAt(size_t index, SensorSnapshotEntry &out) {
    SnapshotLock lock;
    if (!lock || !ready || index >= state->currentSnapshot.sensorCount) return false;
    out = state->currentSnapshot.sensors[index];
    return true;
}
bool copySensorSnapshotEntry(const char *id, SensorSnapshotEntry &out) {
    SnapshotLock lock;
    if (!lock || !ready || !id) return false;
    for (size_t i=0; i<state->currentSnapshot.sensorCount; ++i) {
        if (state->currentSnapshot.sensors[i].componentId == id) {
            out = state->currentSnapshot.sensors[i];
            return true;
        }
    }
    return false;
}
DataAcquisitionService data_acquisition;
bool DataAcquisitionService::begin(ComponentRegistry &registry) { return beginDataAcquisition(registry); }
void DataAcquisitionService::get() { updateDataAcquisition(); }

}
