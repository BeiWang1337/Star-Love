#include "config/app_config.hpp"
#include "nlohmann/json.hpp"
#include <fstream>
#include <iomanip>

namespace star::config {

ConfigManager& ConfigManager::instance() {
    static ConfigManager inst;
    return inst;
}

AppConfig ConfigManager::snapshot() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return config_;
}

void ConfigManager::update(const AppConfig& cfg) {
    std::lock_guard<std::mutex> lk(mutex_);
    config_ = cfg;
}

bool ConfigManager::loadFromFile(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;

    nlohmann::json j;
    try {
        ifs >> j;
    } catch (...) {
        return false;
    }
    if (!j.is_object()) return false;

    AppConfig c = snapshot();
    const int fileVer = j.value("configVersion", 1);
    auto readColor = [](const nlohmann::json& obj, const char* key, std::array<float, 4>& dst) {
        if (obj.contains(key) && obj[key].is_array() && obj[key].size() == 4) {
            for (size_t i = 0; i < 4; ++i) dst[i] = obj[key][i].get<float>();
        }
    };

    if (j.contains("esp") && j["esp"].is_object()) {
        const auto& e = j["esp"];
        c.esp.enabled           = e.value("enabled", c.esp.enabled);
        c.esp.maxDistance       = e.value("maxDistance", c.esp.maxDistance);
        c.esp.showBoxes         = e.value("showBoxes", c.esp.showBoxes);
        c.esp.cornerBox         = e.value("cornerBox", c.esp.cornerBox);
        c.esp.showSkeleton      = e.value("showSkeleton", c.esp.showSkeleton);
        c.esp.includeFootLinks  = e.value("includeFootLinks", c.esp.includeFootLinks);
        c.esp.showHeadCircle    = e.value("showHeadCircle", c.esp.showHeadCircle);
        c.esp.showHealthBar     = e.value("showHealthBar", c.esp.showHealthBar);
        c.esp.showShieldBar     = e.value("showShieldBar", c.esp.showShieldBar);
        c.esp.showDistance      = e.value("showDistance", c.esp.showDistance);
        c.esp.showTeamInfo      = e.value("showTeamInfo", c.esp.showTeamInfo);
        c.esp.showModelName     = e.value("showModelName", c.esp.showModelName);
        c.esp.showSnaplines     = e.value("showSnaplines", c.esp.showSnaplines);
        c.esp.showCrosshair     = e.value("showCrosshair", c.esp.showCrosshair);
        c.esp.showFovCircle     = e.value("showFovCircle", c.esp.showFovCircle);
        c.esp.showHud           = e.value("showHud", c.esp.showHud);
        c.esp.boxThickness      = e.value("boxThickness", c.esp.boxThickness);
        c.esp.skeletonThickness = e.value("skeletonThickness", c.esp.skeletonThickness);
        readColor(e, "enemyColor", c.esp.enemyColor);
        readColor(e, "dummyColor", c.esp.dummyColor);
        readColor(e, "teamColor", c.esp.teamColor);
        readColor(e, "skeletonColor", c.esp.skeletonColor);
    }

    if (j.contains("radar") && j["radar"].is_object()) {
        const auto& r = j["radar"];
        c.radar.enabled     = r.value("enabled", c.radar.enabled);
        c.radar.posX        = r.value("posX", c.radar.posX);
        c.radar.posY        = r.value("posY", c.radar.posY);
        c.radar.size        = r.value("size", c.radar.size);
        c.radar.rangeMeters = r.value("rangeMeters", c.radar.rangeMeters);
        c.radar.bgAlpha     = r.value("bgAlpha", c.radar.bgAlpha);
    }

    if (j.contains("humanizer") && j["humanizer"].is_object()) {
        const auto& h = j["humanizer"];
        c.humanizer.enabled          = h.value("enabled", c.humanizer.enabled);
        c.humanizer.reactionDelayMs  = h.value("reactionDelayMs", c.humanizer.reactionDelayMs);
        c.humanizer.tremorAmplitude  = h.value("tremorAmplitude", c.humanizer.tremorAmplitude);
        c.humanizer.tremorFreqHz     = h.value("tremorFreqHz", c.humanizer.tremorFreqHz);
        c.humanizer.overshootRatio   = h.value("overshootRatio", c.humanizer.overshootRatio);
        c.humanizer.satisficingBias  = h.value("satisficingBias", c.humanizer.satisficingBias);
        c.humanizer.speedVariability = h.value("speedVariability", c.humanizer.speedVariability);
        c.humanizer.fbmAmplitude     = h.value("fbmAmplitude", c.humanizer.fbmAmplitude);
    }

    if (j.contains("aimbot") && j["aimbot"].is_object()) {
        const auto& a = j["aimbot"];
        c.aimbot.enabled          = a.value("enabled", c.aimbot.enabled);
        c.aimbot.useHardwareMouse = a.value("useHardwareMouse", c.aimbot.useHardwareMouse);
        c.aimbot.predictVelocity  = a.value("predictVelocity", c.aimbot.predictVelocity);
        c.aimbot.projectileSpeed  = a.value("projectileSpeed", c.aimbot.projectileSpeed);
        c.aimbot.fovDegrees       = a.value("fovDegrees", c.aimbot.fovDegrees);
        c.aimbot.smooth           = a.value("smooth", c.aimbot.smooth);
        c.aimbot.maxStepPx        = a.value("maxStepPx", c.aimbot.maxStepPx);
        c.aimbot.targetBone       = a.value("targetBone", c.aimbot.targetBone);
        c.aimbot.aimKey           = a.value("aimKey", c.aimbot.aimKey);
        c.aimbot.ignoreKnocked    = a.value("ignoreKnocked", c.aimbot.ignoreKnocked);
        c.aimbot.maxDistance      = a.value("maxDistance", c.aimbot.maxDistance);
    }

    if (j.contains("trigger") && j["trigger"].is_object()) {
        const auto& t = j["trigger"];
        c.trigger.enabled          = t.value("enabled", c.trigger.enabled);
        c.trigger.useHardwareMouse = t.value("useHardwareMouse", c.trigger.useHardwareMouse);
        c.trigger.triggerKey       = t.value("triggerKey", c.trigger.triggerKey);
        c.trigger.hitRadiusPx      = t.value("hitRadiusPx", c.trigger.hitRadiusPx);
        c.trigger.delayBeforeMs    = t.value("delayBeforeMs", c.trigger.delayBeforeMs);
        c.trigger.cooldownMs       = t.value("cooldownMs", c.trigger.cooldownMs);
        c.trigger.maxDistance      = t.value("maxDistance", c.trigger.maxDistance);
    }

    if (j.contains("system") && j["system"].is_object()) {
        const auto& s = j["system"];
        c.system.includeDummies        = s.value("includeDummies", c.system.includeDummies);
        c.system.includeTeammates      = s.value("includeTeammates", c.system.includeTeammates);
        c.system.useDynamicStudioBones = s.value("useDynamicStudioBones", c.system.useDynamicStudioBones);
        c.system.useSmoothedMatrix     = s.value("useSmoothedMatrix", c.system.useSmoothedMatrix);
        c.system.overlayFpsLimit       = s.value("overlayFpsLimit", c.system.overlayFpsLimit);
        c.system.menuToggleKey         = s.value("menuToggleKey", c.system.menuToggleKey);
        c.system.espToggleKey          = s.value("espToggleKey", c.system.espToggleKey);
        c.system.unloadKey             = s.value("unloadKey", c.system.unloadKey);
    }

    // 从 v1 (早期滞后矩阵默认开启 / 脚趾默认开启) 自动升级至 v2 零延迟与安全骨骼默认值
    if (fileVer < 2) {
        c.system.useSmoothedMatrix = false;
        c.esp.includeFootLinks = false;
        c.configVersion = 2;
        update(c);
        saveToFile(path);
        return true;
    }

    c.configVersion = fileVer;
    update(c);
    return true;
}

bool ConfigManager::saveToFile(const std::string& path) const {
    AppConfig c = snapshot();
    nlohmann::json j;
    j["configVersion"] = c.configVersion;

    j["esp"] = {
        {"enabled", c.esp.enabled},
        {"maxDistance", c.esp.maxDistance},
        {"showBoxes", c.esp.showBoxes},
        {"cornerBox", c.esp.cornerBox},
        {"showSkeleton", c.esp.showSkeleton},
        {"includeFootLinks", c.esp.includeFootLinks},
        {"showHeadCircle", c.esp.showHeadCircle},
        {"showHealthBar", c.esp.showHealthBar},
        {"showShieldBar", c.esp.showShieldBar},
        {"showDistance", c.esp.showDistance},
        {"showTeamInfo", c.esp.showTeamInfo},
        {"showModelName", c.esp.showModelName},
        {"showSnaplines", c.esp.showSnaplines},
        {"showCrosshair", c.esp.showCrosshair},
        {"showFovCircle", c.esp.showFovCircle},
        {"showHud", c.esp.showHud},
        {"boxThickness", c.esp.boxThickness},
        {"skeletonThickness", c.esp.skeletonThickness},
        {"enemyColor", c.esp.enemyColor},
        {"dummyColor", c.esp.dummyColor},
        {"teamColor", c.esp.teamColor},
        {"skeletonColor", c.esp.skeletonColor}
    };

    j["radar"] = {
        {"enabled", c.radar.enabled},
        {"posX", c.radar.posX},
        {"posY", c.radar.posY},
        {"size", c.radar.size},
        {"rangeMeters", c.radar.rangeMeters},
        {"bgAlpha", c.radar.bgAlpha}
    };

    j["humanizer"] = {
        {"enabled", c.humanizer.enabled},
        {"reactionDelayMs", c.humanizer.reactionDelayMs},
        {"tremorAmplitude", c.humanizer.tremorAmplitude},
        {"tremorFreqHz", c.humanizer.tremorFreqHz},
        {"overshootRatio", c.humanizer.overshootRatio},
        {"satisficingBias", c.humanizer.satisficingBias},
        {"speedVariability", c.humanizer.speedVariability},
        {"fbmAmplitude", c.humanizer.fbmAmplitude}
    };

    j["aimbot"] = {
        {"enabled", c.aimbot.enabled},
        {"useHardwareMouse", c.aimbot.useHardwareMouse},
        {"predictVelocity", c.aimbot.predictVelocity},
        {"projectileSpeed", c.aimbot.projectileSpeed},
        {"fovDegrees", c.aimbot.fovDegrees},
        {"smooth", c.aimbot.smooth},
        {"maxStepPx", c.aimbot.maxStepPx},
        {"targetBone", c.aimbot.targetBone},
        {"aimKey", c.aimbot.aimKey},
        {"ignoreKnocked", c.aimbot.ignoreKnocked},
        {"maxDistance", c.aimbot.maxDistance}
    };

    j["trigger"] = {
        {"enabled", c.trigger.enabled},
        {"useHardwareMouse", c.trigger.useHardwareMouse},
        {"triggerKey", c.trigger.triggerKey},
        {"hitRadiusPx", c.trigger.hitRadiusPx},
        {"delayBeforeMs", c.trigger.delayBeforeMs},
        {"cooldownMs", c.trigger.cooldownMs},
        {"maxDistance", c.trigger.maxDistance}
    };

    j["system"] = {
        {"includeDummies", c.system.includeDummies},
        {"includeTeammates", c.system.includeTeammates},
        {"useDynamicStudioBones", c.system.useDynamicStudioBones},
        {"useSmoothedMatrix", c.system.useSmoothedMatrix},
        {"overlayFpsLimit", c.system.overlayFpsLimit},
        {"menuToggleKey", c.system.menuToggleKey},
        {"espToggleKey", c.system.espToggleKey},
        {"unloadKey", c.system.unloadKey}
    };

    std::ofstream ofs(path);
    if (!ofs.is_open()) return false;
    ofs << std::setw(2) << j << "\n";
    return true;
}

} // namespace star::config
