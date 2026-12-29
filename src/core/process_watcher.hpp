#pragma once

#include "core/cr3_resolver.hpp"
#include "core/memory.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace star::core {

/// PE 节区元信息（供 Dumper 与特征码扫描使用）
struct PeSectionInfo {
    std::string name;
    uint32_t virtualAddress = 0;
    uint32_t virtualSize = 0;
    uint32_t rawAddress = 0;
    uint32_t rawSize = 0;
    uint32_t characteristics = 0;
};

/// 目标主模块 PE 指纹
struct ModulePeInfo {
    bool     valid = false;
    uint64_t baseAddress = 0;
    uint32_t sizeOfImage = 0;
    uint32_t timeDateStamp = 0;
    uint32_t checkSum = 0;
    std::vector<PeSectionInfo> sections;
};

/**
 * @brief 游戏进程附着与 PE 节区解析器
 *
 * 负责监控目标进程（默认 r5apex_dx12.exe）是否存活；
 * 当游戏重启或重新进入桌面时，自动刷新 PID / Base / CR3 与 PE 节表。
 */
class ProcessWatcher {
public:
    explicit ProcessWatcher(std::string targetProcessName = "r5apex_dx12.exe");

    /// 尝试连接目标进程并解析 PE 头（非阻塞）
    bool attach(Cr3Resolver& resolver, MemoryAccessor& mem);

    /// 检查当前附着进程是否依然有效（通过读 PE 头验证）
    bool verifyAlive(Cr3Resolver& resolver);

    /// 返回当前解析出的 PE 指纹与节区列表
    const ModulePeInfo& peInfo() const { return peInfo_; }
    const std::string& processName() const { return processName_; }
    bool isAttached() const { return attached_; }
    void reset() { attached_ = false; peInfo_ = {}; }

private:
    bool parseRemotePe(MemoryAccessor& mem, uint64_t baseAddress);

    std::string processName_;
    bool attached_ = false;
    ModulePeInfo peInfo_{};
};

} // namespace star::core
