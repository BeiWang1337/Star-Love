#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>

namespace star::config {

/// ESP 视觉绘制配置
struct EspConfig {
    bool  enabled = true;
    float maxDistance = 350.0f;
    bool  showBoxes = true;
    bool  cornerBox = true;        ///< true=四角框, false=完整矩形框
    bool  showSkeleton = true;
    bool  includeFootLinks = false; ///< 是否绘制脚踝->前掌连线（注：Dummy 等中远 LOD 会停更脚趾骨）
    bool  showHeadCircle = true;
    bool  showHealthBar = true;
    bool  showShieldBar = true;
    bool  showDistance = true;
    bool  showTeamInfo = true;
    bool  showModelName = false;
    bool  showSnaplines = false;
    bool  showCrosshair = true;
    bool  showFovCircle = true;
    bool  showHud = true;
    bool  showWeaponHud = true;       ///< 显示当前手持武器弹速/重力遥测徽章
    bool  showPredictionPoint = true; ///< 显示动态弹道预判提前点
    bool  showSkynadeArc = true;      ///< 手持投掷物时绘制 Sky-Nade 抛物线与落点圈
    float boxThickness = 1.6f;
    float skeletonThickness = 1.4f;
    std::array<float, 4> enemyColor = {1.0f, 0.28f, 0.28f, 1.0f};
    std::array<float, 4> dummyColor = {0.25f, 0.85f, 1.0f, 1.0f};
    std::array<float, 4> teamColor  = {0.30f, 0.90f, 0.45f, 1.0f};
    std::array<float, 4> skeletonColor = {1.0f, 0.92f, 0.35f, 1.0f};
};

/// 2D 小地图雷达配置
struct RadarConfig {
    bool  enabled = true;
    float posX = 24.0f;
    float posY = 120.0f;
    float size = 190.0f;
    float rangeMeters = 120.0f;
    float bgAlpha = 0.72f;
};

/// 仿生拟人化配置
struct HumanizerConfig {
    bool  enabled = true;
    float reactionDelayMs = 95.0f;
    float tremorAmplitude = 0.65f;
    float tremorFreqHz = 9.5f;
    float overshootRatio = 0.04f;
    float satisficingBias = 0.15f;
    float speedVariability = 0.08f;
    float fbmAmplitude = 0.12f;
};

/// 自瞄配置
struct AimbotConfig {
    bool  enabled = false;
    bool  useHardwareMouse = true;     ///< 优先使用 Star-HV xHCI 硬件鼠标注入
    bool  predictVelocity = true;
    bool  autoWeaponBallistics = true; ///< 自动从 CWeaponX + 0x18F8 读取当前武器弹速与重力倍率
    float projectileSpeed = 28000.0f;  ///< 手动/无武器兜底弹速 (Apex units/s)
    float fovDegrees = 8.0f;
    float smooth = 5.5f;               ///< 越大越柔和
    float maxStepPx = 28.0f;
    int   targetBone = 0;              ///< 0=头(neckB), 1=颈(neckA), 2=上胸(spineC), 3=骨盆(hip)
    int   aimKey = 0x02;               ///< 默认右键 (VK_RBUTTON)
    bool  ignoreKnocked = true;
    float maxDistance = 200.0f;

    // 高抛雷 (Sky-Nade) 求解与瞄准辅助配置
    bool  skynadeEnabled = true;
    bool  skynadeAimAssist = true;
    int   skynadeAimKey = 0x06;        ///< 默认鼠标侧键 X2 (VK_XBUTTON2)
    bool  skynadePreferHighLob = true; ///< 优先高抛陡角空爆/越障抛投
};

/// 骨骼射线自动扳机配置
struct TriggerConfig {
    bool  enabled = false;
    bool  useHardwareMouse = true;
    int   triggerKey = 0x05;          ///< 默认鼠标侧键 X1 (VK_XBUTTON1)
    float hitRadiusPx = 10.0f;        ///< 准星距骨骼线段像素阈值
    int   delayBeforeMs = 15;
    int   cooldownMs = 140;
    float maxDistance = 120.0f;
};

/// 系统与采集配置
struct SystemConfig {
    bool  includeDummies = true;      ///< 离线靶场显示并锁定 npc_dummie
    bool  includeTeammates = false;
    bool  useDynamicStudioBones = true;
    bool  useSmoothedMatrix = false;
    int   overlayFpsLimit = 144;
    int   menuToggleKey = 0x2D;       ///< VK_INSERT
    int   espToggleKey = 0x70;        ///< VK_F1
    int   unloadKey = 0x23;           ///< VK_END
};

/// 全局聚合配置
struct AppConfig {
    int             configVersion = 3; ///< v3: 自动武器弹道库与 Sky-Nade 高抛雷支持
    EspConfig       esp;
    RadarConfig     radar;
    HumanizerConfig humanizer;
    AimbotConfig    aimbot;
    TriggerConfig   trigger;
    SystemConfig    system;
};

/// 线程安全的配置单例
class ConfigManager {
public:
    static ConfigManager& instance();

    AppConfig snapshot() const;
    void update(const AppConfig& cfg);

    bool loadFromFile(const std::string& path = "config.json");
    bool saveToFile(const std::string& path = "config.json") const;

private:
    ConfigManager() = default;
    mutable std::mutex mutex_;
    AppConfig config_{};
};

} // namespace star::config
