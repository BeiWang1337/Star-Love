#pragma once

#include <cstdint>
#include <mutex>
#include <string>

namespace star::input {

/// xHCI 鼠标设备状态摘要（供 UI 展示）
struct MouseDeviceInfo {
    bool     ready = false;
    uint32_t place = 0;
    uint32_t generation = 0;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    std::string productName;
    std::string lastStatus;
};

/**
 * @brief 物理层鼠标注入器（Star-HV xHCI Shadow Ring + SendInput 兜底）
 *
 * 通过 Star-HV 截获物理 xHCI 控制器，在微帧间隙合成标准 HID 鼠标报告，
 * 绕过用户态钩子与常规内核输入过滤；若当前无可用物理鼠标（例如远程桌面），
 * 可选回退至 SendInput 便于离线调试。
 */
class StarMouse {
public:
    StarMouse() = default;

    /// 枚举 xHCI 控制器并锁定主物理鼠标（自动避开键盘辅助鼠标接口 030101）
    bool initialize();

    /// 发送相对位移（dx, dy）
    bool moveRelative(int32_t dx, int32_t dy, bool allowSendInputFallback = true);

    /// 发送原子左键点击（按下 + 松开）
    bool clickLeft(bool allowSendInputFallback = true);

    /// 释放所有可能卡住的合成按键
    void releaseAll();

    MouseDeviceInfo info() const;

private:
    bool reacquireIfStale(uint8_t injectStatus);

    mutable std::mutex mutex_;
    MouseDeviceInfo info_{};
};

} // namespace star::input
