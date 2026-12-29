#pragma once

#include "game/ballistics.hpp"
#include "game/math_types.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace star::game {

/// 统一 20 关节逻辑槽位（前 19 项对齐 UC 骨骼布局，第 20 项补齐右脚前掌）
constexpr int kJointCount = 20;
constexpr int kUcLinkCount = 17;
constexpr int kFullLinkCount = 19;

enum JointSlot : int {
    JOINT_HEAD = 0,       ///< def_c_neckB（头中心碰撞箱骨）
    JOINT_NECK = 1,       ///< def_c_neckA
    JOINT_CHEST_UPPER = 2,///< def_c_spineC
    JOINT_CHEST_MID = 3,  ///< def_c_spineB
    JOINT_WAIST = 4,      ///< def_c_spineA
    JOINT_PELVIS = 5,     ///< def_c_hip
    JOINT_L_SHOULDER = 6,
    JOINT_L_ELBOW = 7,
    JOINT_L_WRIST = 8,
    JOINT_R_SHOULDER = 9,
    JOINT_R_ELBOW = 10,
    JOINT_R_WRIST = 11,
    JOINT_L_THIGH = 12,
    JOINT_L_KNEE = 13,
    JOINT_L_ANKLE = 14,
    JOINT_L_BALL = 15,    ///< UC 表第 16 项 (45)
    JOINT_R_THIGH = 16,
    JOINT_R_KNEE = 17,
    JOINT_R_ANKLE = 18,
    JOINT_R_BALL = 19     ///< 补齐右脚前掌 (Dummy=46, Revenant=55)
};

/// 20 个关节对应的标准 Respawn 骨骼名称
inline const char* const kCanonicalBoneNames[kJointCount] = {
    "def_c_neckB",    "def_c_neckA",  "def_c_spineC", "def_c_spineB", "def_c_spineA", "def_c_hip",
    "def_l_shoulder", "def_l_elbow",  "def_l_wrist",
    "def_r_shoulder", "def_r_elbow",  "def_r_wrist",
    "def_l_thigh",    "def_l_knee",   "def_l_ankle",  "def_l_ball",
    "def_r_thigh",    "def_r_knee",   "def_r_ankle",  "def_r_ball"
};

/// 关节中文显示名称（供 UI / Dumper 使用）
inline const char* const kJointDisplayNames[kJointCount] = {
    "头部 (neckB)", "颈部 (neckA)", "上胸 (spineC)", "中胸 (spineB)", "腰部 (spineA)", "骨盆 (hip)",
    "左肩", "左肘", "左腕",
    "右肩", "右肘", "右腕",
    "左髋", "左膝", "左踝", "左脚掌",
    "右髋", "右膝", "右踝", "右脚掌"
};

/// UC 参照硬编码表（仅完全匹配 Dummy/中等骨架，用作无 studiohdr 时的兜底）
inline constexpr std::array<int, kJointCount> kUcReferenceBones = {
    11, 9, 7, 6, 5, 4,
    14, 16, 18,
    21, 23, 25,
    27, 28, 29, 45, 30, 31, 32, 46
};

/// 骨骼连线拓扑：前 17 段兼容 UC 原表，后 2 段补齐脚踝到前掌
inline constexpr int kSkeletonLinks[kFullLinkCount][2] = {
    {0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5},   // 躯干：头->颈->胸->腰->骨盆
    {2, 6}, {6, 7}, {7, 8},                   // 左臂：上胸->左肩->左肘->左腕
    {2, 9}, {9, 10}, {10, 11},                // 右臂：上胸->右肩->右肘->右腕
    {5, 12}, {12, 13}, {13, 14},              // 左腿：骨盆->左髋->左膝->左踝
    {5, 16}, {16, 17}, {17, 18},              // 右腿：骨盆->右髋->右膝->右踝
    {14, 15}, {18, 19}                        // 脚部：左/右踝->前掌
};

/// 解析后的实体骨骼映射结果
struct ResolvedBoneMap {
    std::array<int, kJointCount> bones = kUcReferenceBones;
    int      maxBoneIndex = 46;
    bool     resolvedDynamically = false;
    uint16_t numBones = 0;
    uint16_t numHitboxes = 0;
};

/// 单个实体的完整状态与骨骼数据
struct EntityState {
    int      id = 0;          ///< 实体列表槽位号 + 1
    uintptr_t ptr = 0;        ///< 实体指针
    uint64_t vtableRva = 0;
    uint64_t studioHdr = 0;
    bool     valid = false;
    bool     isLocal = false;
    bool     isDummy = false; ///< true = 靶场训练假人 (npc_dummie)

    Vec3     position{};
    Vec3     velocity{};
    int      health = 0;
    int      shield = 0;
    int      shieldMax = 0;
    int      team = 0;
    int      lifeState = 0;     ///< 0=存活, !=0=死亡
    int      bleedoutState = 0; ///< m_bleedoutState: 0=正常, >0=倒地

    std::string signifier;    ///< "player" / "npc_dummie"
    std::string modelName;    ///< .rmdl 资源路径

    bool     hasSkeleton = false;
    ResolvedBoneMap boneMap{};
    std::array<Vec3, kJointCount> joints{};
    std::array<uint8_t, kJointCount> jointValid{}; ///< 每关节有效性掩码（过滤 LOD 截断/零值/错位骨骼）

    bool isKnocked() const { return !isDummy && bleedoutState > 0 && bleedoutState < 16; }
    bool isAlive() const { return valid && lifeState == 0 && health > 0; }
};

/// 本地玩家信息
struct LocalPlayerState {
    bool     valid = false;
    uintptr_t ptr = 0;
    uint64_t vtable = 0;
    Vec3     position{};
    Vec3     velocity{};
    Vec3     cameraOrigin{};  ///< 镜头与弹道发射基准原点 (camera_origin)
    Vec3     viewAngles{};    ///< 当前本地视角 (pitch, yaw, roll)
    int      health = 0;
    int      shield = 0;
    int      shieldMax = 0;
    int      team = 0;
    WeaponBallistics weapon{};///< 当前手持武器或投掷物实时弹道参数
};

} // namespace star::game
