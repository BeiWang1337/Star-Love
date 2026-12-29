#include "input/hotkey_manager.hpp"
#include <Windows.h>
#include <cstdio>

namespace star::input {

bool HotkeyManager::isDown(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool HotkeyManager::wasPressed(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    bool down = isDown(vk);
    bool edge = down && !prevState_[static_cast<size_t>(vk)];
    prevState_[static_cast<size_t>(vk)] = down;
    return edge;
}

std::string HotkeyManager::keyName(int vk) {
    switch (vk) {
        case 0x01: return "鼠标左键";
        case 0x02: return "鼠标右键";
        case 0x04: return "鼠标中键";
        case 0x05: return "鼠标侧键 X1";
        case 0x06: return "鼠标侧键 X2";
        case 0x10: return "Shift";
        case 0x11: return "Ctrl";
        case 0x12: return "Alt";
        case 0x20: return "Space";
        case 0x23: return "End";
        case 0x24: return "Home";
        case 0x2D: return "Insert";
        case 0x2E: return "Delete";
        default: break;
    }
    if (vk >= 0x70 && vk <= 0x7B) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "F%d", vk - 0x6F);
        return buf;
    }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        return std::string(1, static_cast<char>(vk));
    }
    char hex[16];
    std::snprintf(hex, sizeof(hex), "VK_0x%02X", vk);
    return hex;
}

} // namespace star::input
