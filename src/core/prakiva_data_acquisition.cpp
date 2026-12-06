#include "core/prakiva_data_acquisition.h"
#include "components/core/prakiva_sensor_driver.h"
#include "core/prakiva_time.h"
#include "core/prakiva_calibration_service.h"
#include "scripting/prakiva_functions.h"
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace prakiva {
namespace {
ISensorDriver *drivers[MAX_COMPONENT_INSTANCES] = {};
size_t count = 0;
bool ready = false;
SensorSnapshot currentSnapshot;
SensorSnapshot stagingSnapshot;
SemaphoreHandle_t snapshotMutex = nullptr;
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

bool beginDataAcquisition(ComponentRegistry &registry) {
    if (!snapshotMutex) snapshotMutex = xSemaphoreCreateMutex();
    if (!snapshotMutex) return false;
    SnapshotLock lock;
    if (!lock) return false;
    count = 0;
    for (size_t i=0; i<registry.instanceCount() && count<MAX_COMPONENT_INSTANCES; ++i) {
        const char *id = registry.componentIdAt(i);
        IComponent *component = id ? registry.find(id) : nullptr;
        ISensorDriver *driver = component ? component->asSensorDriver() : nullptr;
        if (!driver) continue;
        currentSnapshot.sensors[count].componentId = id;
        currentSnapshot.sensors[count].reading = SensorValue{};
        currentSnapshot.sensors[count].rawReading = SensorValue{};
        currentSnapshot.sensors[count].readSucceeded = false;
        drivers[count] = driver;
        ++count;
    }
    currentSnapshot.sensorCount = count;
    stagingSnapshot = currentSnapshot;
    ready = true;
    Serial.printf("[DATA ACQUISITION] Ready: sensors=%u\n", static_cast<unsigned>(count));
    return true;
}

bool copySensorSnapshot(SensorSnapshot &out) {
    SnapshotLock lock;
    if (!lock || !ready) return false;
    out = currentSnapshot;
    return true;
}
bool copySnapshotDateTime(SystemDateTimeValue &out) {
    SnapshotLock lock;
    if (!lock || !ready) return false;
    out = currentSnapshot.datetime;
    return true;
}

void updateDataAcquisition() {
    if (!ready) return;
    uint32_t now=0;
    stagingSnapshot.datetime = SystemDateTimeValue{};
    if (getCurrentUnixTime(now)) {
        const time_t localEpoch = static_cast<time_t>(static_cast<int64_t>(now) + static_cast<int64_t>(getScheduleOffsetMinutes())*60);
        struct tm parts;
        if (gmtime_r(&localEpoch, &parts)) {
            stagingSnapshot.datetime.unixTimestamp=now;
            stagingSnapshot.datetime.year=parts.tm_year+1900;
            stagingSnapshot.datetime.month=parts.tm_mon+1;
            stagingSnapshot.datetime.day=parts.tm_mday;
            stagingSnapshot.datetime.weekday=parts.tm_wday==0?7:parts.tm_wday;
            stagingSnapshot.datetime.hour=parts.tm_hour;
            stagingSnapshot.datetime.minute=parts.tm_min;
            stagingSnapshot.datetime.second=parts.tm_sec;
            stagingSnapshot.datetime.valid=true;
        }
    }
    for (size_t i=0; i<count; ++i) {
        SensorValue latest;
        const bool succeeded = drivers[i]->get(latest);
        stagingSnapshot.sensors[i].readSucceeded = succeeded;
        if (succeeded) {
            stagingSnapshot.sensors[i].rawReading = latest;
            SensorValue calibrated;
            if (calibration.correct(stagingSnapshot.sensors[i].componentId, latest, calibrated))
                stagingSnapshot.sensors[i].reading = calibrated;
            else stagingSnapshot.sensors[i].reading = latest;
        }
        else {
            stagingSnapshot.sensors[i].rawReading.valid = false;
            stagingSnapshot.sensors[i].rawReading.status = MeasurementStatus::Error;
            stagingSnapshot.sensors[i].reading.valid = false;
            stagingSnapshot.sensors[i].reading.status = MeasurementStatus::Error;
        }
    }
    updateFunctions(stagingSnapshot);
    // Only the acquisition owner writes stagingSnapshot. Readers see a complete cycle.
    SnapshotLock lock;
    if (lock) currentSnapshot = stagingSnapshot;
}

size_t sensorSnapshotCount() {
    SnapshotLock lock;
    return (lock && ready) ? currentSnapshot.sensorCount : 0;
}
bool copySensorSnapshotAt(size_t index, SensorSnapshotEntry &out) {
    SnapshotLock lock;
    if (!lock || !ready || index >= currentSnapshot.sensorCount) return false;
    out = currentSnapshot.sensors[index];
    return true;
}
bool copySensorSnapshotEntry(const char *id, SensorSnapshotEntry &out) {
    SnapshotLock lock;
    if (!lock || !ready || !id) return false;
    for (size_t i=0; i<currentSnapshot.sensorCount; ++i) {
        if (currentSnapshot.sensors[i].componentId == id) {
            out = currentSnapshot.sensors[i];
            return true;
        }
    }
    return false;
}
DataAcquisitionService data_acquisition;
bool DataAcquisitionService::begin(ComponentRegistry &registry) { return beginDataAcquisition(registry); }
void DataAcquisitionService::get() { updateDataAcquisition(); }

}
