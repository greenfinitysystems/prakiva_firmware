#pragma once
#include <Arduino.h>
#include "core/prakiva_psram_object.h"
#include <ArduinoJson.h>
#include "core/prakiva_calibration_curve.h"
#include "components/core/prakiva_component_types.h"
namespace prakiva {
class CalibrationService {
public:
    static constexpr size_t MAX_SENSORS=16;
    bool begin();
    bool get(const String &componentId, JsonObject data, String &error) const;
    bool set(const String &componentId, double minimum, double maximum,
             JsonArrayConst points, String &error);
    bool clear(const String &componentId, String &error);
    bool correct(const String &componentId, const SensorValue &raw, SensorValue &calibrated) const;
private:
    struct Entry {
        String componentId;
        double minimum=0, maximum=0;
        size_t count=0;
        CalibrationPoint points[CalibrationCurve::MAX_USER_POINTS]={};
        CalibrationCurve curve;
    };
    struct Entries { Entry values[MAX_SENSORS]; };
    PsramObject<Entries> entries_;
    size_t count_=0;
    bool ready_=false;
    bool persist(const Entry *entries, size_t count, String &error) const;
    int find(const String &id) const;
};
extern CalibrationService calibration;
}
