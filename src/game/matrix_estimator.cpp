#include "game/matrix_estimator.hpp"
#include <algorithm>
#include <cmath>

namespace star::game {

namespace {
constexpr int kRotIdx[9] = {0, 1, 2, 4, 5, 6, 8, 9, 10};
constexpr int kTransIdx[3] = {3, 7, 11};
} // namespace

void MatrixEstimator::reset() {
    std::lock_guard<std::mutex> lk(mutex_);
    histHead_ = 0;
    histCount_ = 0;
    vel_.fill(0.0f);
    latestMat_ = {};
    lastGoodMat_ = {};
    lastGoodTime_ = {};
    haveLastGood_ = false;
    holdAnchor_ = false;
}

void MatrixEstimator::publish(const Matrix4x4& mat,
                              std::chrono::steady_clock::time_point sampleTime,
                              bool updateVel) {
    if (!mat.isFinite()) return;

    namespace sc = std::chrono;
    auto t = (sampleTime == sc::steady_clock::time_point{}) ? sc::steady_clock::now() : sampleTime;

    std::lock_guard<std::mutex> lk(mutex_);
    if (histCount_ > 0) {
        const Sample& prev = hist_[(histHead_ + kHistCap - 1) % kHistCap];
        if (t <= prev.time) return; // 丢弃乱序样本

        float dt = sc::duration<float>(t - prev.time).count();
        if (dt > 0.2f) {
            vel_.fill(0.0f);
            holdAnchor_ = false;
        } else {
            float rotSq = 0.0f, trSq = 0.0f;
            for (int idx : kRotIdx) {
                float d = mat[idx] - prev.mat[idx];
                rotSq += d * d;
            }
            for (int idx : kTransIdx) {
                float d = mat[idx] - prev.mat[idx];
                trSq += d * d;
            }
            float rotNorm = std::sqrt(rotSq);
            float trNorm = std::sqrt(trSq);
            // 注意：第 4 行平移分量 mat[15] (~7000u) 远大于近裁剪 mat[11]，抬头/低头时 mat[7] 变化由相机距原点距离决定
            float cNorm = std::sqrt(mat[3] * mat[3] + mat[7] * mat[7] + mat[15] * mat[15]);
            float dtEval = dt + 0.001f;
            float rotCap = 5.657f * std::sin(kRotMargin * kOmegaMax * dtEval * 0.5f);
            float trCap = (kOmegaMax * cNorm + kTransMargin) * dtEval * kRotMargin;

            if (rotNorm > rotCap || trNorm > trCap) {
                // 物理不可能的瞬间跳变：清零速度，锁住最后过门锚点
                vel_.fill(0.0f);
                holdAnchor_ = true;
            } else {
                holdAnchor_ = false;
                if (updateVel && dt >= 0.002f) {
                    float alpha = std::exp(-dt / kVelTc);
                    for (size_t i = 0; i < 16; ++i) {
                        float inst = (mat[i] - prev.mat[i]) / dt;
                        vel_[i] = alpha * vel_[i] + (1.0f - alpha) * inst;
                    }
                }
            }
        }
    }

    hist_[histHead_] = {mat, t};
    histHead_ = (histHead_ + 1) % kHistCap;
    if (histCount_ < kHistCap) ++histCount_;
    latestMat_ = mat;

    if (!holdAnchor_) {
        lastGoodMat_ = mat;
        lastGoodTime_ = t;
        haveLastGood_ = true;
    }
}

std::optional<Matrix4x4> MatrixEstimator::predictedMatrix() const {
    namespace sc = std::chrono;
    std::lock_guard<std::mutex> lk(mutex_);
    if (histCount_ == 0 || !latestMat_.valid) return std::nullopt;

    Matrix4x4 anchor = latestMat_;
    sc::steady_clock::time_point anchorT = hist_[(histHead_ + kHistCap - 1) % kHistCap].time;
    if (holdAnchor_ && haveLastGood_) {
        anchor = lastGoodMat_;
        anchorT = lastGoodTime_;
    }

    float vSq = 0.0f;
    for (float v : vel_) vSq += v * v;
    if (std::sqrt(vSq) < 0.05f) return anchor;

    float age = sc::duration<float>(sc::steady_clock::now() - anchorT).count();
    if (age < 0.0f) age = 0.0f;
    float lead = age + kPresentLead;
    float taper = (lead > kMaxExtrap) ? (kMaxExtrap / lead) : 1.0f;

    Matrix4x4 out{};
    for (size_t i = 0; i < 16; ++i) {
        float val = anchor[i] + vel_[i] * lead * taper;
        if (!std::isfinite(val)) return anchor;
        out[i] = val;
    }
    out.valid = true;
    return out;
}

std::optional<Matrix4x4> MatrixEstimator::smoothedMatrix(
    std::chrono::steady_clock::time_point tEval) const {
    namespace sc = std::chrono;
    std::lock_guard<std::mutex> lk(mutex_);
    if (histCount_ == 0 || !latestMat_.valid) return std::nullopt;
    if (histCount_ == 1) return latestMat_;

    // 高斯核加权均值（简单稳健；若窗口外无有效样本则返回最新矩阵）
    double wSum = 0.0;
    std::array<double, 16> acc{};
    const double inv2Sigma2 = 1.0 / (2.0 * kSmoothSigma * kSmoothSigma);

    for (size_t i = 0; i < histCount_; ++i) {
        size_t idx = (histHead_ + kHistCap - 1 - i) % kHistCap;
        const Sample& s = hist_[idx];
        float dt = std::fabs(sc::duration<float>(s.time - tEval).count());
        if (dt > kSmoothHalfWin) continue;
        double w = std::exp(-(dt * dt) * inv2Sigma2);
        wSum += w;
        for (size_t k = 0; k < 16; ++k) acc[k] += w * s.mat[k];
    }

    if (wSum <= 1e-9) return latestMat_;

    Matrix4x4 out{};
    for (size_t k = 0; k < 16; ++k) {
        float val = static_cast<float>(acc[k] / wSum);
        if (!std::isfinite(val)) return latestMat_;
        out[k] = val;
    }
    out.valid = true;
    return out;
}

std::chrono::steady_clock::time_point MatrixEstimator::newestSampleTime() const {
    std::lock_guard<std::mutex> lk(mutex_);
    if (histCount_ == 0) return {};
    return hist_[(histHead_ + kHistCap - 1) % kHistCap].time;
}

} // namespace star::game
