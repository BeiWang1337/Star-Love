#pragma once

#include "game/entity_types.hpp"
#include "game/math_types.hpp"
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace star::game {

/// 采集线程发布的不可变帧快照
struct WorldSnapshot {
    uint64_t sequence = 0;
    std::chrono::steady_clock::time_point captureTime{};
    std::string levelName;
    bool inGame = false;

    LocalPlayerState local{};
    Matrix4x4 viewMatrix{};
    std::vector<EntityState> entities;

    double scanMs = 0.0;
    size_t nonNullSlots = 0;
    size_t cachedModels = 0;
};

/// 线程安全的最新快照共享容器
class WorldSnapshotStore {
public:
    void publish(std::shared_ptr<const WorldSnapshot> snap) {
        std::lock_guard<std::mutex> lk(mutex_);
        latest_ = std::move(snap);
    }

    std::shared_ptr<const WorldSnapshot> latest() const {
        std::lock_guard<std::mutex> lk(mutex_);
        return latest_;
    }

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const WorldSnapshot> latest_;
};

} // namespace star::game
