#pragma once

#include "game/math_types.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace star::game {

/// 游戏重力常量默认值（来自 sv_gravity @ r5apex_dx12.exe = 750.0）
inline constexpr float kDefaultSvGravity = 750.0f;

/// 投掷物枚举分类
enum class GrenadeKind : uint8_t {
    None = 0,
    Frag,       ///< 破片手雷（3.5s 延时起爆 / 高抛空爆）
    ArcStar,    ///< 电弧星（撞击黏附 / 快速高抛）
    Thermite,   ///< 铝热剂手雷（撞击燃烧 / 掩体后灼烧）
};

/// 当前手持武器/投掷物弹道属性（实机读取自 CWeaponX + 0x18F8 内嵌副本）
struct WeaponBallistics {
    bool        valid            = false;
    uint64_t    weaponPtr        = 0;
    uint16_t    fileInfo         = 0;
    float       svGravity        = kDefaultSvGravity;
    float       projectileSpeed  = 0.0f;   ///< projectile_launch_speed (+0x26c0, u/s)
    float       launchPitchOffset= 0.0f;   ///< projectile_launch_pitch_offset (+0x26c4, deg)
    float       gravityScale     = 1.0f;   ///< projectile_gravity_scale (+0x26c8)
    float       inheritOwnerVel  = 0.0f;   ///< projectile_inherit_owner_velocity_scale (+0x26b4)
    float       inheritBaseVel   = 0.0f;   ///< projectile_inherit_base_velocity_scale (+0x26b8)
    float       fuseTime         = 0.0f;   ///< grenade_fuse_time (+0x2958, sec)
    Vec3        viewLaunchOffset{};        ///< grenade_view_launch_offset (+0x294c)
    bool        isMelee          = false;  ///< is_melee_weapon (+0x28a2)
    GrenadeKind grenadeKind      = GrenadeKind::None;
    std::string menuIcon;                  ///< menu_icon (+0x23a8)
    std::string displayName;               ///< 规范化短名（如 R-301 / FRAG）

    bool isGrenade() const { return grenadeKind != GrenadeKind::None; }
    bool isFirearm() const {
        return valid && !isMelee && !isGrenade() && projectileSpeed > 1000.0f;
    }
    float effectiveGravity() const {
        return svGravity * ((gravityScale > 0.0f) ? gravityScale : 0.0f);
    }
};

/// 子弹预判求解结果
struct BallisticSolution {
    bool  valid        = false;
    Vec3  predictedPos{};    ///< 目标未来移动位置 p_t + v_t * t
    Vec3  aimWorldPoint{};   ///< 含重力补偿后的准星世界瞄准点
    float viewPitchDeg = 0.0f;
    float viewYawDeg   = 0.0f;
    float flightTime   = 0.0f; ///< 弹丸飞行时间 (s)
    float dropUnits    = 0.0f; ///< 重力下坠补偿 (units)
};

/// 高抛雷 (Sky-Nade) 求解结果
struct SkynadeSolution {
    bool        valid          = false;
    bool        outOfRange     = false;
    bool        highLob        = true;
    bool        exceedsFuse    = false;
    GrenadeKind grenadeKind    = GrenadeKind::None;

    Vec3        launchOrigin{};
    Vec3        launchVelocity{};
    Vec3        landingPos{};      ///< 预测命中/爆炸目标位置
    Vec3        aimWorldPoint{};   ///< 从相机原点沿 (viewPitchDeg, viewYawDeg) 投影的瞄准点
    float       viewPitchDeg   = 0.0f; ///< 所需的游戏视角 Pitch [-89, 89]，负值仰视
    float       viewYawDeg     = 0.0f; ///< 所需的游戏视角 Yaw [-180, 180]
    float       launchPitchDeg = 0.0f; ///< 经过 +0x26c4 补偿后的真实发射 Pitch
    float       effectiveSpeed = 0.0f;
    float       flightTime     = 0.0f;
    float       apexHeightM    = 0.0f; ///< 抛物线最高点相对抛出点高度 (m)
    float       maxRangeM      = 0.0f; ///< 当前仰角与速度理论最大水平射程 (m)
};

/// 角度归一化与游戏内建 ViewAngles <-> Forward 向量工具
float normalizeAngleDeg(float deg);
float shortestAngleDiffDeg(float targetDeg, float currentDeg);
void  angleVectors(float pitchDeg, float yawDeg, Vec3* outFwd, Vec3* outRight = nullptr, Vec3* outUp = nullptr);

/// 逆向校验函数 0x01F7BCFA (ComputeGrenadeLaunchAngles):
/// launchPitch = viewPitch - clamp((viewPitch + 90) / 90, 0, 1) * pitchOffset
float applyLaunchPitchOffset(float viewPitchDeg, float pitchOffsetDeg);

/// applyLaunchPitchOffset 的闭式解析反函数：给定物理所需 launchPitch，反算游戏视角 viewPitch
float invertLaunchPitchToViewPitch(float launchPitchDeg, float pitchOffsetDeg);

/// 根据 menu_icon 与模型路径识别手雷类型 / 武器显示名称
GrenadeKind classifyGrenade(const std::string& menuIcon, const std::string& modelName);
std::string formatWeaponDisplayName(const std::string& menuIcon, const std::string& modelName, GrenadeKind kind);

/// 枪械动态弹道预测求解器（精确处理俯仰抛射、重力下坠与目标水平/垂直提前量）
class BallisticSolver {
public:
    static BallisticSolution solveShot(const Vec3& shooterEye,
                                       const Vec3& targetPos,
                                       const Vec3& targetVel,
                                       float projectileSpeed,
                                       float gravityAccel,
                                       float launchPitchOffsetDeg = 0.0f);
};

/// 高抛雷（Sky-Nade）运动学求解器（对齐 0x01F7B9D0 / 0x01F8B650 / 0x01F46810）
class SkynadeSolver {
public:
    static SkynadeSolution solve(const Vec3& cameraOrigin,
                                 const Vec3& ownerVel,
                                 const Vec3& targetPos,
                                 const Vec3& targetVel,
                                 const WeaponBallistics& weapon,
                                 bool preferHighLob = true);

    static std::vector<Vec3> sampleArc(const SkynadeSolution& sol,
                                       float gravityAccel,
                                       int steps = 28);
};

} // namespace star::game
