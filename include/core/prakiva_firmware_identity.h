#pragma once
#include <stdint.h>
#include <stddef.h>
namespace prakiva {
struct FirmwareIdentity {
    char magic[16];
    char product[64];
    char revision[32];
    char family[32];
    char version[32];
    char build[64];
    uint32_t sequence;
    // Append only: installed V1 firmware verifies the unchanged 244-byte prefix.
    char productVersion[32];
};
static_assert(offsetof(FirmwareIdentity,productVersion)==244, "Legacy identity prefix changed");
static_assert(sizeof(FirmwareIdentity)==276, "Identity layout changed");
const FirmwareIdentity &getFirmwareIdentity();
}
