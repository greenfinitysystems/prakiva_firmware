#pragma once
// Included before NimBLE's exp_nimble_mem.c by its generated source shim only.
// Load the SDK/library defaults first; defining EXTERNAL alone does not cancel
// sdkconfig.h's INTERNAL option, which has priority in the upstream allocator.
#include "nimconfig.h"
#undef CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_INTERNAL
#undef CONFIG_NIMBLE_MEM_ALLOC_MODE_INTERNAL
#undef CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_IRAM_8BIT
#undef CONFIG_NIMBLE_MEM_ALLOC_MODE_IRAM_8BIT
#undef CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_DEFAULT
#undef CONFIG_NIMBLE_MEM_ALLOC_MODE_DEFAULT
#undef CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL
#undef CONFIG_NIMBLE_MEM_ALLOC_MODE_EXTERNAL
#define CONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL 1
#define CONFIG_NIMBLE_MEM_ALLOC_MODE_EXTERNAL 1
