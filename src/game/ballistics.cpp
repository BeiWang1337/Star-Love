#include "game/ballistics.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace star::game {

namespace {
constexpr float kPi        = 3.14159265358979323846f;
constexpr float kDegToRad  = kPi / 180.0f;
constexpr float kRadToDeg  = 180.0f / kPi;

bool containsAsciiCI(const std::string& haystack, const char* needle) {
    if (!needle || *needle == '\0') return false;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle, needle + std::char_traits<char>::length(needle),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}

struct QuadraticRoots {
    bool  valid      = false;
    float lowPitch   = 0.0f; ///< 物理发射角 pitch (负值向上)
    float highPitch  = 0.0f; ///< 物理高抛发射角 pitch (负值向上, 倾角更陡)
    float lowTime    = 0.0f;
    float highTime   = 0.0f;
};

/// 求解给定水平距离 dx, 垂直高度差 dz, 初速 v0, 重力 g 的抛体精确俯仰两解
QuadraticRoots solveProjectileRoots(float horizDist, float dz, float speed, float grav) {
    QuadraticRoots r{};
    if (speed < 10.0f) return r;

    if (horizDist < 1.0f) {
        // 近乎垂直目标
        r.valid     = true;
        r.lowPitch  = (dz >= 0.0f) ? -89.0f : 89.0f;
        r.highPitch = -89.0f;
        if (grav > 1e-3f && dz >= 0.0f) {
            float disc = speed * speed - 2.0f * grav * dz;
            if (disc < 0.0f) {
                r.valid = false;
                return r;
            }
            r.lowTime  = (speed - std::sqrt(disc)) / grav;
            r.highTime = (speed + std::sqrt(disc)) / grav;
        } else {
            float t = std::abs(dz) / speed;
            r.lowTime  = t;
            r.highTime = t;
        }
        return r;
    }

    if (grav < 1e-3f) {
        float pitchDeg = -std::atan2(dz, horizDist) * kRadToDeg;
        float dist3d   = std::sqrt(horizDist * horizDist + dz * dz);
        float t        = dist3d / speed;
        r.valid     = true;
        r.lowPitch  = std::clamp(pitchDeg, -89.0f, 89.0f);
        r.highPitch = r.lowPitch;
        r.lowTime   = t;
        r.highTime  = t;
        return r;
    }

    const double v2   = static_cast<double>(speed) * static_cast<double>(speed);
    const double v4   = v2 * v2;
    const double R    = static_cast<double>(horizDist);
    const double g    = static_cast<double>(grav);
    const double ddz  = static_cast<double>(dz);
    const double disc = v4 - g * (g * R * R + 2.0 * ddz * v2);
    if (disc < 0.0) {
        return r;
    }

    const double sDisc = std::sqrt(disc);
    const double gR    = g * R;

    // 精确展开，避免小 g 时直接相减发生有效数字抵消
    const double uLow  = (g * R < 0.01 * v2)
        ? (g * (g * R * R + 2.0 * ddz * v2) / (v2 + sDisc)) / gR
        : (v2 - sDisc) / gR;
    const double uHigh = (v2 + sDisc) / gR;

    const double alphaLow  = std::atan(uLow);
    const double alphaHigh = std::atan(uHigh);

    const double cosLow  = std::max(0.01, std::cos(alphaLow));
    const double cosHigh = std::max(0.01, std::cos(alphaHigh));

    r.valid     = true;
    r.lowPitch  = static_cast<float>(-alphaLow * kRadToDeg);
    r.highPitch = static_cast<float>(-alphaHigh * kRadToDeg);
    r.lowTime   = static_cast<float>(R / (static_cast<double>(speed) * cosLow));
    r.highTime  = static_cast<float>(R / (static_cast<double>(speed) * cosHigh));
    return r;
}

} // namespace

float normalizeAngleDeg(float deg) {
    if (!std::isfinite(deg)) return 0.0f;
    deg = std::fmod(deg, 360.0f);
    if (deg > 180.0f)  deg -= 360.0f;
    if (deg < -180.0f) deg += 360.0f;
    return deg;
}

float shortestAngleDiffDeg(float targetDeg, float currentDeg) {
    return normalizeAngleDeg(targetDeg - currentDeg);
}

void angleVectors(float pitchDeg, float yawDeg, Vec3* outFwd, Vec3* outRight, Vec3* outUp) {
    const float sp = std::sin(pitchDeg * kDegToRad);
    const float cp = std::cos(pitchDeg * kDegToRad);
    const float sy = std::sin(yawDeg * kDegToRad);
    const float cy = std::cos(yawDeg * kDegToRad);

    if (outFwd) {
        *outFwd = {cp * cy, cp * sy, -sp};
    }
    if (outRight) {
        // roll = 0 下的右手系右向向量
        *outRight = {sy, -cy, 0.0f};
    }
    if (outUp) {
        *outUp = {sp * cy, sp * sy, cp};
    }
}

float applyLaunchPitchOffset(float viewPitchDeg, float pitchOffsetDeg) {
    float vp = std::clamp(normalizeAngleDeg(viewPitchDeg), -89.0f, 89.0f);
    float t  = std::clamp((vp + 90.0f) / 90.0f, 0.0f, 1.0f);
    return vp - t * pitchOffsetDeg;
}

float invertLaunchPitchToViewPitch(float launchPitchDeg, float pitchOffsetDeg) {
    if (std::abs(pitchOffsetDeg) < 1e-4f) {
        return std::clamp(launchPitchDeg, -89.0f, 89.0f);
    }
    // 边界点 viewPitch = 0 时 launchPitch = -pitchOffsetDeg
    if (launchPitchDeg >= -pitchOffsetDeg) {
        return std::clamp(launchPitchDeg + pitchOffsetDeg, -89.0f, 89.0f);
    }
    const float denom = std::max(0.05f, 1.0f - pitchOffsetDeg / 90.0f);
    const float vp    = (launchPitchDeg + pitchOffsetDeg) / denom;
    return std::clamp(vp, -89.0f, 89.0f);
}

GrenadeKind classifyGrenade(const std::string& menuIcon, const std::string& modelName) {
    if (containsAsciiCI(menuIcon, "grenade_frag") || containsAsciiCI(modelName, "m20_f_grenade") ||
        containsAsciiCI(modelName, "frag_grenade")) {
        return GrenadeKind::Frag;
    }
    if (containsAsciiCI(menuIcon, "grenade_arc") || containsAsciiCI(modelName, "shuriken") ||
        containsAsciiCI(modelName, "arc_star")) {
        return GrenadeKind::ArcStar;
    }
    if (containsAsciiCI(menuIcon, "grenade_incendiary") || containsAsciiCI(modelName, "thermite")) {
        return GrenadeKind::Thermite;
    }
    return GrenadeKind::None;
}

std::string formatWeaponDisplayName(const std::string& menuIcon, const std::string& modelName, GrenadeKind kind) {
    switch (kind) {
        case GrenadeKind::Frag:     return "FRAG";
        case GrenadeKind::ArcStar:  return "ARC STAR";
        case GrenadeKind::Thermite: return "THERMITE";
        default: break;
    }
    if (containsAsciiCI(menuIcon, "melee_icon") || containsAsciiCI(menuIcon, "fist") ||
        containsAsciiCI(modelName, "emptyhand")) {
        return "MELEE";
    }
    std::string raw = menuIcon;
    auto slash = raw.find_last_of('/');
    if (slash != std::string::npos) raw = raw.substr(slash + 1);
    if (raw.rfind("weapon_", 0) == 0) raw = raw.substr(7);

    if (raw.empty()) return "WEAPON";
    if (raw == "r301")           return "R-301";
    if (raw == "r99")            return "R-99";
    if (raw == "dragon")         return "RAMPAGE";
    if (raw == "sniper")         return "KRABER";
    if (raw == "vinson")         return "FLATLINE";
    if (raw == "rspn101")        return "R-301";
    if (raw == "doubletake")     return "TRIPLE TAKE";
    if (raw == "defender")       return "CHARGE RIFLE";
    if (raw == "esaw")           return "DEVOTION";
    if (raw == "lstar")          return "L-STAR";
    if (raw == "pdw")            return "PROWLER";
    if (raw == "shotgun_pistol") return "MOZAMBIQUE";
    if (raw == "g2")             return "G7 SCOUT";
    if (raw == "3030")           return "30-30";
    if (raw == "smg_car" || raw == "car") return "C.A.R";

    std::string up;
    up.reserve(raw.size());
    for (char c : raw) {
        up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return up;
}

BallisticSolution BallisticSolver::solveShot(const Vec3& shooterEye,
                                             const Vec3& targetPos,
                                             const Vec3& targetVel,
                                             float projectileSpeed,
                                             float gravityAccel,
                                             float launchPitchOffsetDeg) {
    BallisticSolution sol{};
    if (!shooterEye.isFinite() || !targetPos.isFinite() || projectileSpeed < 100.0f) {
        return sol;
    }

    const Vec3 safeVel = targetVel.isFinite() ? targetVel : Vec3{};
    float flightTime = shooterEye.distanceTo(targetPos) / projectileSpeed;

    QuadraticRoots bestRoots{};
    Vec3 predPos = targetPos;
    float yawDeg = 0.0f;

    for (int iter = 0; iter < 6; ++iter) {
        predPos = targetPos + safeVel * flightTime;
        const Vec3 delta = predPos - shooterEye;
        const float horiz = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        yawDeg = std::atan2(delta.y, delta.x) * kRadToDeg;

        QuadraticRoots roots = solveProjectileRoots(horiz, delta.z, projectileSpeed, gravityAccel);
        if (!roots.valid) {
            return sol;
        }
        bestRoots = roots;
        if (std::abs(roots.lowTime - flightTime) < 1e-4f) {
            flightTime = roots.lowTime;
            break;
        }
        flightTime = roots.lowTime;
    }

    predPos = targetPos + safeVel * bestRoots.lowTime;
    const Vec3 delta = predPos - shooterEye;
    yawDeg = std::atan2(delta.y, delta.x) * kRadToDeg;

    const float viewPitch = invertLaunchPitchToViewPitch(bestRoots.lowPitch, launchPitchOffsetDeg);
    Vec3 aimDir{};
    angleVectors(viewPitch, yawDeg, &aimDir);

    const float dist = std::max(100.0f, shooterEye.distanceTo(predPos));
    sol.valid         = true;
    sol.predictedPos  = predPos;
    sol.aimWorldPoint = shooterEye + aimDir * dist;
    sol.viewPitchDeg  = viewPitch;
    sol.viewYawDeg    = normalizeAngleDeg(yawDeg);
    sol.flightTime    = bestRoots.lowTime;
    sol.dropUnits     = 0.5f * gravityAccel * bestRoots.lowTime * bestRoots.lowTime;
    return sol;
}

SkynadeSolution SkynadeSolver::solve(const Vec3& cameraOrigin,
                                     const Vec3& ownerVel,
                                     const Vec3& targetPos,
                                     const Vec3& targetVel,
                                     const WeaponBallistics& weapon,
                                     bool preferHighLob) {
    SkynadeSolution sol{};
    sol.grenadeKind = weapon.grenadeKind;
    if (!cameraOrigin.isFinite() || !targetPos.isFinite() || weapon.projectileSpeed < 50.0f) {
        return sol;
    }

    const float grav = std::max(1.0f, weapon.effectiveGravity());
    const float baseSpeed = weapon.projectileSpeed;
    sol.maxRangeM = unitsToMeters((baseSpeed * baseSpeed) / grav);

    const Vec3 safeOwnerVel  = ownerVel.isFinite()  ? ownerVel  : Vec3{};
    const Vec3 safeTargetVel = targetVel.isFinite() ? targetVel : Vec3{};

    float estTime = std::min(3.5f, cameraOrigin.distanceTo(targetPos) / baseSpeed);
    Vec3  predTarget = targetPos;
    Vec3  launchOrg  = cameraOrigin;
    float yawDeg     = 0.0f;
    float effSpeed   = baseSpeed;
    float chosenLaunchPitch = -45.0f;
    float chosenTime = estTime;
    bool  pickedHigh = preferHighLob;
    bool  hasRoots   = false;

    for (int iter = 0; iter < 8; ++iter) {
        predTarget = targetPos + safeTargetVel * estTime;
        const Vec3 rawDelta = predTarget - cameraOrigin;
        yawDeg = std::atan2(rawDelta.y, rawDelta.x) * kRadToDeg;

        // 对齐 0x01F8B81E: 仅继承水平朝向分量上正方向的移动速度
        const float yawRad = yawDeg * kDegToRad;
        const float fwdDot = std::cos(yawRad) * safeOwnerVel.x + std::sin(yawRad) * safeOwnerVel.y;
        const float inherited = (weapon.inheritOwnerVel > 0.0f && fwdDot > 0.0f)
            ? (fwdDot * weapon.inheritOwnerVel)
            : 0.0f;
        effSpeed = baseSpeed + inherited;

        if (weapon.viewLaunchOffset.length() > 0.01f) {
            Vec3 f{}, r{}, u{};
            angleVectors(chosenLaunchPitch, yawDeg, &f, &r, &u);
            launchOrg = cameraOrigin + f * weapon.viewLaunchOffset.x
                                     + r * weapon.viewLaunchOffset.y
                                     + u * weapon.viewLaunchOffset.z;
        } else {
            launchOrg = cameraOrigin;
        }

        const Vec3 delta = predTarget - launchOrg;
        const float horiz = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        const QuadraticRoots roots = solveProjectileRoots(horiz, delta.z, effSpeed, grav);
        if (!roots.valid) {
            hasRoots = false;
            break;
        }

        hasRoots = true;
        pickedHigh = preferHighLob;
        // 破片手雷高抛超过引信 +0.45s（例如远距离融丝被动高抛无法在引爆前落地）时，若低抛可达则自动回退低抛
        if (preferHighLob && weapon.fuseTime > 0.5f &&
            roots.highTime > weapon.fuseTime + 0.45f &&
            roots.lowTime <= weapon.fuseTime + 0.05f) {
            pickedHigh = false;
        }

        chosenLaunchPitch = pickedHigh ? roots.highPitch : roots.lowPitch;
        chosenTime        = pickedHigh ? roots.highTime  : roots.lowTime;

        if (std::abs(chosenTime - estTime) < 1e-4f) {
            estTime = chosenTime;
            break;
        }
        estTime = chosenTime;
    }

    if (!hasRoots) {
        sol.outOfRange = true;
        return sol;
    }

    const float viewPitch = invertLaunchPitchToViewPitch(chosenLaunchPitch, weapon.launchPitchOffset);
    // 用反算夹限后的 viewPitch 正向重新推导实际发射角与初速度（忠实还原游戏裁剪上限 -89/+89）
    const float actualLaunchPitch = applyLaunchPitchOffset(viewPitch, weapon.launchPitchOffset);

    Vec3 launchDir{};
    angleVectors(actualLaunchPitch, yawDeg, &launchDir);
    const Vec3 launchVel = launchDir * effSpeed;

    Vec3 aimDir{};
    angleVectors(viewPitch, yawDeg, &aimDir);
    const float aimDist = std::clamp(launchOrg.distanceTo(predTarget), 400.0f, 6000.0f);

    float apexZ = launchOrg.z;
    if (launchVel.z > 0.0f && grav > 1e-3f) {
        const float tApex = std::min(chosenTime, launchVel.z / grav);
        apexZ = launchOrg.z + launchVel.z * tApex - 0.5f * grav * tApex * tApex;
    }

    sol.valid          = true;
    sol.highLob        = pickedHigh;
    sol.exceedsFuse    = (weapon.fuseTime > 0.5f) && (chosenTime > weapon.fuseTime);
    sol.launchOrigin   = launchOrg;
    sol.launchVelocity = launchVel;
    sol.landingPos     = predTarget;
    sol.aimWorldPoint  = cameraOrigin + aimDir * aimDist;
    sol.viewPitchDeg   = viewPitch;
    sol.viewYawDeg     = normalizeAngleDeg(yawDeg);
    sol.launchPitchDeg = actualLaunchPitch;
    sol.effectiveSpeed = effSpeed;
    sol.flightTime     = chosenTime;
    sol.apexHeightM    = unitsToMeters(std::max(0.0f, apexZ - launchOrg.z));
    return sol;
}

std::vector<Vec3> SkynadeSolver::sampleArc(const SkynadeSolution& sol, float gravityAccel, int steps) {
    std::vector<Vec3> pts;
    if (!sol.valid || sol.flightTime <= 0.0f || steps < 2) return pts;
    pts.reserve(static_cast<size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        const float t = sol.flightTime * (static_cast<float>(i) / static_cast<float>(steps));
        Vec3 p = sol.launchOrigin + sol.launchVelocity * t;
        p.z -= 0.5f * gravityAccel * t * t;
        pts.push_back(p);
    }
    return pts;
}

} // namespace star::game
