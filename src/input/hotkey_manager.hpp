#pragma once

#include <array>
#include <string>

namespace star::input {

/**
 * @brief 热键轮询与边沿触发管理器
 */
class HotkeyManager {
public:
    HotkeyManager() = default;

    /// 查询某虚拟键是否处于按住状态
    static bool isDown(int vk);

    /// 查询某虚拟键本帧是否刚刚按下（边沿触发）
    bool wasPressed(int vk);

    /// 将虚拟键码转为可读中文/英文标签（供菜单展示）
    static std::string keyName(int vk);

private:
    std::array<bool, 256> prevState_{};
};

} // namespace star::input
