#pragma once
#include <ArduinoJson.h>
#include "core/prakiva_auth_hash.h"
namespace prakiva {
enum class AuthHashState:uint8_t {Idle,Pending,Complete,Failed};
enum class AuthHashAdmission:uint8_t {Accepted,Busy,NoMemory};
// These entry points belong to the serialized controller loop. The worker owns
// crypto only; callers never block waiting for a hash or mailbox acquisition.
AuthHashAdmission submitAuthHash(const uint8_t *password,size_t length,const uint8_t salt[AUTH_SALT_BYTES],uint32_t &id);
AuthHashState authHashState(uint32_t id,uint8_t *result=nullptr,uint64_t *finishedAtMs=nullptr);
void discardAuthHash(uint32_t id);
void appendAuthWorkerDiagnostics(JsonObject target);
}
