#pragma once

#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include <cstdint>
#include <string>

namespace star::dumper {

/// PE 转储结果
struct PeDumpResult {
    bool success = false;
    uint64_t bytesWritten = 0;
    uint64_t bytesCopiedFromMem = 0;
    double elapsedMs = 0.0;
    std::string outputPath;
    std::string message;
};

/**
 * @brief 运行时内存 PE 镜像平铺转储器
 *
 * 通过 Star-HV star_read_gva_exact 自动跳过未提交页空洞读取整个模块镜像，
 * 并自动将节表 PointerToRawData / SizeOfRawData 对齐为 VirtualAddress / VirtualSize
 * （Flat Image 布局，可直接拖入 IDA / Ghidra 做静态逆向分析）。
 */
class PeDumper {
public:
    static PeDumpResult dumpModuleToDisk(core::MemoryAccessor& mem,
                                         const core::ModulePeInfo& pe,
                                         const std::string& outputPath = "r5apex_dx12_dump.bin");
};

} // namespace star::dumper
