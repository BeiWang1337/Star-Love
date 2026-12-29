#include "input/star_mouse.hpp"
#include "api.h"
#include <Windows.h>
#include <cstdio>
#include <memory>

namespace star::input {

bool StarMouse::initialize() {
    auto list = std::make_unique<StarXhciList>();
    uint64_t st = star_xhci_enumerate(list.get());
    if (st != STAR_STATUS_OK ||
        star_validate_header(&list->header, STAR_MAGIC_XHCI_LIST, sizeof(*list)) != 0 ||
        (list->header.present & STAR_XHCI_PRESENT_LAYER) == 0) {
        std::lock_guard<std::mutex> lk(mutex_);
        info_.ready = false;
        info_.lastStatus = std::string("xHCI 枚举失败: ") + star_status_name(st);
        return false;
    }

    StarMouseRecord best{};
    if (!star_mouse_find_best(list.get(), &best)) {
        std::lock_guard<std::mutex> lk(mutex_);
        info_.ready = false;
        info_.lastStatus = "未发现可注入的物理 USB 鼠标";
        return false;
    }

    const StarDeviceRecord* dev = nullptr;
    const StarInterfaceRecord* ifc = nullptr;
    star_mouse_owner_info(list.get(), &best, &dev, &ifc);

    std::lock_guard<std::mutex> lk(mutex_);
    info_.ready = true;
    info_.place = best.place;
    info_.generation = best.generation;
    info_.vendorId = static_cast<uint16_t>(dev ? dev->vendor : 0);
    info_.productId = static_cast<uint16_t>(dev ? dev->product : 0);
    if (dev && dev->product_name_length > 0) {
        size_t n = (dev->product_name_length < sizeof(dev->product_name))
                       ? dev->product_name_length
                       : sizeof(dev->product_name);
        info_.productName.assign(reinterpret_cast<const char*>(dev->product_name), n);
    } else {
        info_.productName = "USB Mouse";
    }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "已锁定物理鼠标 %u.%u (VID=%04X PID=%04X)",
                  info_.place, info_.generation, info_.vendorId, info_.productId);
    info_.lastStatus = buf;
    return true;
}

bool StarMouse::reacquireIfStale(uint8_t injectStatus) {
    if (injectStatus == STAR_INJECT_STALE_GENERATION ||
        injectStatus == STAR_INJECT_UNKNOWN_TARGET) {
        return initialize();
    }
    return false;
}

bool StarMouse::moveRelative(int32_t dx, int32_t dy, bool allowSendInputFallback) {
    if (dx == 0 && dy == 0) return true;

    MouseDeviceInfo snap;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snap = info_;
    }

    if (snap.ready) {
        uint8_t ist = 0;
        uint64_t st = star_mouse_move(snap.place, snap.generation, dx, dy, 0, &ist);
        if (st == STAR_STATUS_OK && ist == STAR_INJECT_QUEUED) {
            return true;
        }
        if (st == STAR_STATUS_OK && reacquireIfStale(ist)) {
            std::lock_guard<std::mutex> lk(mutex_);
            snap = info_;
            if (snap.ready) {
                st = star_mouse_move(snap.place, snap.generation, dx, dy, 0, &ist);
                if (st == STAR_STATUS_OK && ist == STAR_INJECT_QUEUED) return true;
            }
        }
        std::lock_guard<std::mutex> lk(mutex_);
        info_.lastStatus = std::string("xHCI 注入异常: ") + star_inject_status_name(ist);
    }

    if (!allowSendInputFallback) return false;

    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    return SendInput(1, &in, sizeof(INPUT)) == 1;
}

bool StarMouse::clickLeft(bool allowSendInputFallback) {
    MouseDeviceInfo snap;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snap = info_;
    }

    if (snap.ready) {
        uint8_t ist[2]{};
        uint64_t st = star_mouse_click(
            snap.place, snap.generation, STAR_MOUSE_BTN_LEFT, 0, ist);
        if (st == STAR_STATUS_OK &&
            ist[0] == STAR_INJECT_QUEUED && ist[1] == STAR_INJECT_QUEUED) {
            return true;
        }
        reacquireIfStale(ist[0]);
    }

    if (!allowSendInputFallback) return false;

    INPUT ins[2]{};
    ins[0].type = INPUT_MOUSE;
    ins[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    ins[1].type = INPUT_MOUSE;
    ins[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    return SendInput(2, ins, sizeof(INPUT)) == 2;
}

void StarMouse::releaseAll() {
    MouseDeviceInfo snap;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        snap = info_;
    }
    if (snap.ready) {
        uint8_t ist = 0;
        star_mouse_release_all(snap.place, snap.generation, 0, &ist);
    }
}

MouseDeviceInfo StarMouse::info() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return info_;
}

} // namespace star::input
