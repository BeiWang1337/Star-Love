#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace star::game {

/// 2D 屏幕/平面向量
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
    bool  visible = false;
};

/// 3D 世界坐标向量
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(const Vec3& rhs) const { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    Vec3 operator-(const Vec3& rhs) const { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    float length() const { return std::sqrt(x * x + y * y + z * z); }
    float distanceTo(const Vec3& other) const { return (*this - other).length(); }

    bool isFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

/// 4×4 视角投影矩阵（行主序）
struct Matrix4x4 {
    std::array<float, 16> m{};
    bool valid = false;

    float operator[](size_t i) const { return m[i]; }
    float& operator[](size_t i) { return m[i]; }

    bool isFinite() const {
        if (!valid) return false;
        for (float v : m) {
            if (!std::isfinite(v)) return false;
        }
        return true;
    }
};

/// 3×4 骨骼矩阵（步长 0x30 = 48 字节，局部平移位于 [3], [7], [11]）
struct BoneMatrix3x4 {
    float m[12]{};

    Vec3 translation() const { return {m[3], m[7], m[11]}; }
};
static_assert(sizeof(BoneMatrix3x4) == 0x30, "骨骼矩阵步长必须为 0x30 字节");

/// Apex 单位换算：游戏内部 100 单位 ≈ 2.5 米（1u ≈ 0.025m / ~1 inch）
inline float unitsToMeters(float distUnits) {
    return distUnits * 0.025f;
}

/// 世界坐标转屏幕坐标（4×4 行主序矩阵）
inline Vec2 worldToScreen(const Vec3& pos, const Matrix4x4& mat, float screenW, float screenH) {
    if (!mat.valid || !pos.isFinite()) return {};

    float w = mat[12] * pos.x + mat[13] * pos.y + mat[14] * pos.z + mat[15];
    if (!std::isfinite(w) || w < 0.001f) {
        return {0.0f, 0.0f, false};
    }

    float nx = (mat[0] * pos.x + mat[1] * pos.y + mat[2] * pos.z + mat[3]) / w;
    float ny = (mat[4] * pos.x + mat[5] * pos.y + mat[6] * pos.z + mat[7]) / w;
    if (!std::isfinite(nx) || !std::isfinite(ny)) {
        return {0.0f, 0.0f, false};
    }

    float sx = screenW * 0.5f * nx + screenW * 0.5f + 0.5f;
    float sy = -screenH * 0.5f * ny + screenH * 0.5f + 0.5f;
    return {sx, sy, true};
}

/// 计算屏幕坐标点与准星中心的像素距离及近似视场角（度）
inline float screenAngleFromCrosshair(const Vec2& pt, float screenW, float screenH, float fovDeg = 110.0f) {
    if (!pt.visible) return 180.0f;
    float dx = pt.x - screenW * 0.5f;
    float dy = pt.y - screenH * 0.5f;
    float px = std::sqrt(dx * dx + dy * dy);
    float pxPerDeg = (screenW > 1.0f && fovDeg > 1.0f) ? (screenW / fovDeg) : 16.0f;
    return px / pxPerDeg;
}

/// 计算点 p 到线段 ab 的二维最短距离（供骨骼射线自动扳机使用）
inline float pointToSegmentDist2D(float px, float py, float ax, float ay, float bx, float by) {
    float vx = bx - ax;
    float vy = by - ay;
    float lenSq = vx * vx + vy * vy;
    if (lenSq < 1e-4f) {
        float dx = px - ax, dy = py - ay;
        return std::sqrt(dx * dx + dy * dy);
    }
    float t = ((px - ax) * vx + (py - ay) * vy) / lenSq;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float cx = ax + t * vx;
    float cy = ay + t * vy;
    float dx = px - cx, dy = py - cy;
    return std::sqrt(dx * dx + dy * dy);
}

} // namespace star::game
