#pragma once
#include <stdint.h>
namespace prakiva {
bool procedureCommandAllowed(const char *capability, const char *channel, uint32_t owner);
bool procedureNeedsRefresh(const char *capability, const char *channel);
void procedureCommandAccepted(const char *capability, const char *channel, uint32_t owner);
}
