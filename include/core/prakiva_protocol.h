#pragma once

#include <Arduino.h>

namespace prakiva
{

    String handleProtocolRequest(const String &requestJson);
    // Called by the main loop after the HTTP handler has sent its response.
    void processPendingControllerReboot();

} // namespace prakiva
