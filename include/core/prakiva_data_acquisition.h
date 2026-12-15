#pragma once
#include <Arduino.h>
#include <stddef.h>
#include "components/core/prakiva_component_registry.h"
#include "components/core/prakiva_component_types.h"

namespace prakiva {
struct SystemDateTimeValue {
    uint64_t unixTimestamp = 0;
    int year = 0; int month = 0; int day = 0;
    int weekday = 0; // Monday=1 ... Sunday=7
    int hour = 0; int minute = 0; int second = 0;
    bool valid = false;
};

struct SensorSnapshotEntry {
    String componentId;
    SensorValue reading;
    SensorValue rawReading;
    bool readSucceeded = false;
    String sampleId;
    uint64_t sampleAtMs=0;
    uint32_t freshnessLimitMs=0;
    bool freshnessKnown=false;
};

struct SensorSnapshot {
    uint64_t imageId=0;
    uint64_t monotonicMilliseconds=0;
    SystemDateTimeValue datetime;
    SensorSnapshotEntry sensors[MAX_COMPONENT_INSTANCES];
    size_t sensorCount = 0;
};

class DataAcquisitionService {
public:
    bool begin(ComponentRegistry &registry);
    void get();
};
extern DataAcquisitionService data_acquisition;
bool copySensorSnapshot(SensorSnapshot &out);
bool dataAcquisitionReady();
// Read native drivers once into caller-owned storage; no publication/history/policies.
bool acquireDebugSensors(SensorSnapshot &out);
void restartAcquisitionCadence();
// Live schedule clock for calendar observation; does not publish/acquire sensors.
bool copySnapshotDateTime(SystemDateTimeValue &out);
void updateDataAcquisition();
// Changes only when a complete production snapshot is published; zero before the first.
uint64_t sensorSnapshotRevision();
bool copySensorSnapshotEntry(const char *componentId, SensorSnapshotEntry &out);
String nextAcquisitionSampleId();
}
