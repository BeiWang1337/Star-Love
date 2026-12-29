#pragma once

#include <cstdint>
#include <string>

namespace star::core {

/**
 * @brief Star-HV 虚拟化会话管理器
 *
 * 负责安全探测当前机器是否由 Star-HV (ABI v19) 接管，
 * 避免在裸机或异构虚拟机中直接执行 VMMCALL 触发 #UD 崩溃。
 */
class HvSession {
public:
    HvSession() = default;

    /// 执行两段式 SEH 安全探测（叶函数 #UD 捕获 + 栈金丝雀回读验真）
    bool probe();

    /// 是否已确认 Star-HV 在线且 ABI 版本匹配
    bool isConnected() const { return connected_; }

    /// 返回编译期配置的 ABI 版本号与 4CC 选择子
    static uint32_t abiVersion();
    static uint32_t selector();

    /// 查询调试诊断信息（仅在固件启用 trusted-guest 或未开启 restricted 时有效）
    std::string statusSummary() const { return lastError_; }

private:
    bool connected_ = false;
    std::string lastError_;
};

} // namespace star::core
