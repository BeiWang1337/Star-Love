#include "core/hv_session.hpp"
#include "api.h"
#include <cstdio>

namespace star::core {

bool HvSession::probe() {
#if defined(_MSC_VER) && defined(_WIN32)
    // Windows + MSVC：通过 star_probe_seh 捕获非 Star-HV 环境下的 #UD (0xC000001D)
    if (!star_probe_seh()) {
        connected_ = false;
        lastError_ = "Star-HV 未激活或 Selector/ABI 版本不匹配（已安全捕获 #UD）";
        return false;
    }
#else
    if (!star_ping_unsafe()) {
        connected_ = false;
        lastError_ = "Star-HV ping 失败";
        return false;
    }
#endif
    connected_ = true;
    lastError_.clear();
    return true;
}

uint32_t HvSession::abiVersion() {
    return STAR_HV_ABI_VERSION;
}

uint32_t HvSession::selector() {
    return STAR_HV_SELECTOR;
}

} // namespace star::core
