#pragma once

#include "api.h"
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace star::core {

/// 进程基本解析结果（含静态 DTB 与硬件捕获的影子 CR3 集合）
struct TargetProcessInfo {
    uint64_t pid = 0;
    uint64_t baseAddress = 0;
    uint32_t imageSize = 0;
    uint64_t activeCr3 = 0;      ///< 当前正在使用的已验证有效 CR3
    uint64_t staticCr3 = 0;      ///< _KPROCESS.DirectoryTableBase 静态根
    std::array<uint64_t, STAR_NTOS_ADDRESS_SPACES> observedCr3{};
    uint32_t matchSource = 0;
    std::string imageName;
    StarNtosLayout ntosLayout{};
};

/// CR3 诊断统计（供 UI 监控轮换根切换情况）
struct Cr3Diagnostics {
    uint64_t activeCr3 = 0;
    uint64_t staticCr3 = 0;
    std::array<uint64_t, STAR_NTOS_ADDRESS_SPACES> observedCr3{};
    uint32_t rotationCount = 0;  ///< 触发轮换根重选的次数
    uint32_t trackWindows = 0;   ///< 开启硬件 CR3 拦截窗口的次数
    bool     usingShadowCr3 = false;
    std::string lastEvent;
};

/**
 * @brief 轮换根（Shadow CR3）自适应解析与热切换器
 *
 * 解决反作弊将 _KPROCESS.DirectoryTableBase 与 CPU 硬件 CR3 分离
 * （或周期性轮换影子 PML4 页表）导致物理内存读写失效的问题：
 *   1. 通过 star_ntos_find_by_name 获取静态 cr3 与 observed_cr3[4]；
 *   2. 逐个验证候选 CR3 是否能够解出目标模块 PE 头（"MZ" + "PE\0\0"）
 *      及核心数据页；
 *   3. 若静态 CR3 失效或运行中遭遇页表切换（连续读取不可达），自动调用
 *      star_ntos_initialize + star_ntos_track 开启短时硬件 CR3 拦截窗口
 *      （最多 5 秒或捕获满 16 个进程自动停止，窗口外零开销）并切至新根。
 */
class Cr3Resolver {
public:
    Cr3Resolver() = default;

    /// 按进程名查找目标并选出首个通过 PE 验真的有效 CR3
    bool resolveByName(const std::string& processName, bool enableTrackFallback = true);

    /// 手动开启一次短时硬件 CR3 捕获窗口（捕获真实载入寄存器的影子根）
    bool captureShadowCr3(uint64_t maxTrackedProcesses = 16, uint32_t waitMs = 250);

    /// 运行时重校验：当连续读取失败或需定期排查影子根静默轮换时调用
    bool revalidateOrRotate(bool forceTrackRefresh = false,
                            bool requireDynamicOrigin = false,
                            uint32_t trackWaitMs = 60);

    uint64_t activeCr3() const;
    TargetProcessInfo info() const;
    Cr3Diagnostics diagnostics() const;

private:
    struct CandidateScore {
        bool peOk = false;
        bool dynamicOk = false;
        int score = 0;
        uint32_t imageSize = 0;
    };

    /// 对给定 CR3 执行 PE 签名（MZ + PE\0\0）与 SizeOfImage 验真
    bool verifyCr3WithPe(uint64_t cr3, uint64_t baseAddress, uint32_t& outImageSize) const;

    /// 综合评估候选 CR3：PE 有效性 + 非静态影子优先 + 动态数据页（LocalPlayer Origin / EntityList）可读性
    CandidateScore scoreCandidateCr3(uint64_t cr3, uint64_t baseAddress, uint64_t staticCr3) const;

    /// 从候选 CR3 集合中评分选优（解决 obs[0]/obs[1] 乱序及静态/过期影子表诱饵问题）
    bool selectBestFromCandidates(const StarNtosFoundProcess& proc,
                                  const std::vector<uint64_t>& extraCandidates,
                                  const std::array<uint64_t, STAR_NTOS_ADDRESS_SPACES>* previousObs,
                                  uint64_t preferredActive,
                                  uint64_t& outCr3,
                                  uint32_t& outSize,
                                  bool& outDynamicOk) const;

    mutable std::mutex mutex_;
    mutable std::mutex trackMutex_;
    TargetProcessInfo info_{};
    Cr3Diagnostics diag_{};
    bool ntosInitialized_ = false;
};

} // namespace star::core
