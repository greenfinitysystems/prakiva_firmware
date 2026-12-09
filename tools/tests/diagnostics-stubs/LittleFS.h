#pragma once
#include <cstddef>
struct FakeLittleFS {size_t total=3000000,used=100000;size_t totalBytes(){return total;}size_t usedBytes(){return used;}};
extern FakeLittleFS LittleFS;
