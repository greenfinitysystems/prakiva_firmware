#include "core/prakiva_device.h"
#include "core/prakiva_firmware_identity.h"
#include "core/prakiva_identity_generated.h"

namespace prakiva {

namespace {

const FirmwareIdentity identity = PRAKIVA_IDENTITY_INITIALIZER;

const DeviceInfo DEVICE_INFO = {
    "Prakiva",
    identity.version,
    identity.family,
    identity.build,
    identity.productVersion
};

}

const FirmwareIdentity &getFirmwareIdentity() {
    return identity;
}

const DeviceInfo &getDeviceInfo() {
    return DEVICE_INFO;
}

}