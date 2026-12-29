#pragma once

#include "game/math_types.hpp"
#include <array>
#include <chrono>
#include <mutex>
#include <optional>

namespace star::game {

/**
 * @brief ViewMatrix 时序滤波器（物理离群门 + 恒速外推 + 固定滞后平滑）
 *
 * 解决独立采集线程与高刷 ImGui 渲染线程之间的频率失配与视角甩枪锯齿：
 *   - 物理界离群门：过滤换图、死亡视角切屏导致的矩阵瞬间跳变；
 *   - predictedMatrix()：依据旋转/平移速度做微秒级前向补偿（<24ms），供自瞄/即时 W2S 使用；
 *   - smoothedMatrix(tEval)：在 [now - 10ms] 做高斯核加权平滑，供 ESP 绘图消除帧间抖动。
 */
class MatrixEstimator {
public:
    void reset();

    /// 喂入新采样的矩阵；updateVel=true 表示来自高频主矩阵采样流
    void publish(const Matrix4x4& mat,
                 std::chrono::steady_clock::time_point sampleTime = {},
                 bool updateVel = true);

    /// 返回前向补偿后的最新有效矩阵（适合低延迟自瞄/扳机）
    std::optional<Matrix4x4> predictedMatrix() const;

    /// 返回评估时刻 tEval 附近的高斯平滑矩阵（适合视觉稳定的 ESP）
    std::optional<Matrix4x4> smoothedMatrix(std::chrono::steady_clock::time_point tEval) const;

    /// 最新合法矩阵的时间戳
    std::chrono::steady_clock::time_point newestSampleTime() const;

private:
    struct Sample {
        Matrix4x4 mat{};
        std::chrono::steady_clock::time_point time{};
    };

    static constexpr size_t kHistCap = 32;
    static constexpr float kOmegaMax = 30.0f;
    static constexpr float kRotMargin = 1.5f;
    static constexpr float kTransMargin = 4000.0f;
    static constexpr float kVelTc = 0.013f;
    static constexpr float kPresentLead = 0.003f;
    static constexpr float kMaxExtrap = 0.024f;
    static constexpr float kSmoothSigma = 0.012f;
    static constexpr float kSmoothHalfWin = 0.060f;

    mutable std::mutex mutex_;
    std::array<Sample, kHistCap> hist_{};
    size_t histHead_ = 0;
    size_t histCount_ = 0;

    std::array<float, 16> vel_{};
    Matrix4x4 latestMat_{};
    Matrix4x4 lastGoodMat_{};
    std::chrono::steady_clock::time_point lastGoodTime_{};
    bool haveLastGood_ = false;
    bool holdAnchor_ = false;
};

} // namespace star::game
