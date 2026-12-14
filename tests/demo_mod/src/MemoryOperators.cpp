// 演示模组同样需要 LL 的统一内存分配器导出（否则 NativeModManager 拒绝加载）。
#define LL_MEMORY_OPERATORS

#include "ll/api/memory/MemoryOperators.h"
