// LeviLamina 要求每个原生模组使用统一内存分配器。
// 该翻译单元同时导出 ll_memory_operator_overrided 标记；缺少它时
// NativeModManager 会直接拒绝加载模组。
#define LL_MEMORY_OPERATORS

#include "ll/api/memory/MemoryOperators.h"
