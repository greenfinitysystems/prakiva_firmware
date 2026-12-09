#pragma once
#include <cstdint>
struct FakeEsp {uint32_t getFlashChipSize(){return 16*1024*1024;}};
extern FakeEsp ESP;
