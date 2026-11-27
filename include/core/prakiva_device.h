
#pragma once

namespace prakiva
{

    struct DeviceInfo
    {
        const char *productName;
        const char *firmwareVersion;
        const char *hardwareFamily;
        const char *firmwareBuild;
    };

    const DeviceInfo &getDeviceInfo();

} // namespace prakiva
