#pragma once
#include <ArduinoJson.h>

namespace prakiva
{
    // The app editor document contains nested controls, policies, curves and profiles.
    // Keep one bounded limit shared by protocol and persistent-storage parsing.
    constexpr unsigned int JSON_NESTING_LIMIT = 30;

    // All readers of a complete saved configuration must share the wire/storage
    // limit. ArduinoJson's default (10) rejects valid nested editor profiles.
    template<typename Input>
    DeserializationError parseConfigurationJson(JsonDocument &document, const Input &input)
    {
        return deserializeJson(document, input,
            DeserializationOption::NestingLimit(JSON_NESTING_LIMIT));
    }
}
