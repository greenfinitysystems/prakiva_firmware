#pragma once
namespace prakiva {
    void scheduleControllerReboot();
    bool scheduleControllerFactoryReset();
    bool controllerRebootPending();
    void processPendingControllerReboot();
}
