#pragma once
#include <stdint.h>
namespace prakiva {
struct FirmwareIdentity {
    char magic[16];
    char product[64];
    char revision[32];
    char family[32];
    char version[32];
    char build[64];
    uint32_t sequence;
};
static_assert(sizeof(FirmwareIdentity)==244, "Identity layout changed");
const FirmwareIdentity &getFirmwareIdentity();
}
