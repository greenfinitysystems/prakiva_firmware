
#pragma once

namespace prakiva
{

    struct DeviceInfo
    {
        const char *productName;
        const char *firmwareVersion;
        const char *hardwareFamily;
        const char *firmwareBuild;
        const char *productVersion = nullptr;
    };

    const DeviceInfo &getDeviceInfo();

} // namespace prakiva
