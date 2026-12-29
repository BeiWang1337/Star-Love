#include "game/studio_hdr.hpp"
#include "api.h"
#include <cstring>

namespace star::game {

StudioModelSummary StudioHdrCache::parseBuffer(uint64_t shdrAddr,
                                               const std::vector<uint8_t>& buf) const {
    StudioModelSummary summary{};
    summary.shdrAddress = shdrAddr;
    summary.boneMap.bones = kUcReferenceBones;
    summary.boneMap.maxBoneIndex = 46;

    const size_t got = buf.size();
    if (got < 0x100) return summary;

    uint16_t hbSetOff = 0, numBones = 0, boneIndex = 0;
    std::memcpy(&hbSetOff, buf.data() + 0x34, 2);
    std::memcpy(&numBones, buf.data() + 0x74, 2);
    std::memcpy(&boneIndex, buf.data() + 0x76, 2);
    summary.numBones = numBones;
    summary.boneMap.numBones = numBones;

    uint32_t mappedMask = 0;

    // 1. 解析 12 字节打包 mstudiobone_t 骨骼表，按规范名称精确匹配
    if (numBones > 0 && numBones < 512 &&
        static_cast<size_t>(boneIndex) + static_cast<size_t>(numBones) * 12 <= got) {
        summary.bones.reserve(numBones);
        for (uint16_t b = 0; b < numBones; ++b) {
            size_t entryOff = static_cast<size_t>(boneIndex) + static_cast<size_t>(b) * 12;
            uint16_t nameRel = 0;
            std::memcpy(&nameRel, buf.data() + entryOff + 10, 2);
            size_t nameOff = entryOff + nameRel;
            if (nameOff >= got) continue;

            const char* rawName = reinterpret_cast<const char*>(buf.data() + nameOff);
            size_t avail = got - nameOff;
            size_t nameLen = strnlen(rawName, avail);
            if (nameLen == avail) continue;

            std::string bname(rawName, nameLen);
            summary.bones.push_back({b, bname});

            for (int j = 0; j < kJointCount; ++j) {
                if ((mappedMask & (1u << j)) == 0 && bname == kCanonicalBoneNames[j]) {
                    summary.boneMap.bones[j] = static_cast<int>(b);
                    mappedMask |= (1u << j);
                    summary.boneMap.resolvedDynamically = true;
                }
            }
        }
    }

    // 2. 解析 HitboxSet（shdr + 0x34），补充未命中项并记录完整 Hitbox 信息
    if (static_cast<size_t>(hbSetOff) + 8 <= got) {
        uint16_t numHitboxes = 0;
        int32_t hbRel = 0;
        std::memcpy(&numHitboxes, buf.data() + hbSetOff + 2, 2);
        std::memcpy(&hbRel, buf.data() + hbSetOff + 4, 4);
        summary.numHitboxes = numHitboxes;
        summary.boneMap.numHitboxes = numHitboxes;

        size_t hbStart = static_cast<size_t>(hbSetOff) + static_cast<size_t>(hbRel);
        if (hbRel >= 8 && numHitboxes > 0 && numHitboxes <= 64 &&
            hbStart + static_cast<size_t>(numHitboxes) * 0x20 <= got) {
            summary.hitboxes.reserve(numHitboxes);
            for (uint16_t h = 0; h < numHitboxes; ++h) {
                size_t ho = hbStart + static_cast<size_t>(h) * 0x20;
                StudioHitboxEntry hb{};
                std::memcpy(&hb.bone, buf.data() + ho, 2);
                std::memcpy(&hb.group, buf.data() + ho + 2, 2);
                std::memcpy(&hb.bbMin, buf.data() + ho + 4, 12);
                std::memcpy(&hb.bbMax, buf.data() + ho + 16, 12);
                summary.hitboxes.push_back(hb);

                const uint16_t boneLimit = (numBones > 0 && numBones < 512) ? numBones : 256;
                if (h < kJointCount && (mappedMask & (1u << h)) == 0 && hb.bone < boneLimit) {
                    summary.boneMap.bones[h] = static_cast<int>(hb.bone);
                    mappedMask |= (1u << h);
                    summary.boneMap.resolvedDynamically = true;
                }
            }
        }
    }

    const int validUpper = (numBones > 0 && numBones < 512) ? static_cast<int>(numBones) : 256;
    int maxB = 0;
    for (int j = 0; j < kJointCount; ++j) {
        if (summary.boneMap.bones[j] >= validUpper || summary.boneMap.bones[j] < 0) {
            summary.boneMap.bones[j] = -1;
        } else if (summary.boneMap.bones[j] > maxB) {
            maxB = summary.boneMap.bones[j];
        }
    }
    summary.boneMap.maxBoneIndex = maxB;
    return summary;
}

ResolvedBoneMap StudioHdrCache::resolve(core::MemoryAccessor& mem, uint64_t shdrAddr) {
    if (!core::isValidUserPtr(shdrAddr, 0x100)) {
        ResolvedBoneMap fallback;
        fallback.bones = kUcReferenceBones;
        fallback.maxBoneIndex = 46;
        return fallback;
    }

    {
        std::lock_guard<std::mutex> lk(mutex_);
        auto it = cache_.find(shdrAddr);
        if (it != cache_.end()) return it->second;
    }

    std::vector<uint8_t> buf(0x3000, 0);
    star_touch_writable(buf.data(), buf.size());
    size_t got = mem.readExact(shdrAddr, buf.data(), buf.size());
    buf.resize(got);

    StudioModelSummary parsed = parseBuffer(shdrAddr, buf);

    std::lock_guard<std::mutex> lk(mutex_);
    cache_[shdrAddr] = parsed.boneMap;
    return parsed.boneMap;
}

bool StudioHdrCache::inspectFull(core::MemoryAccessor& mem,
                                 uint64_t shdrAddr,
                                 StudioModelSummary& out) {
    if (!core::isValidUserPtr(shdrAddr, 0x100)) return false;
    std::vector<uint8_t> buf(0x4000, 0);
    star_touch_writable(buf.data(), buf.size());
    size_t got = mem.readExact(shdrAddr, buf.data(), buf.size());
    if (got < 0x400) return false;
    buf.resize(got);
    out = parseBuffer(shdrAddr, buf);
    return true;
}

void StudioHdrCache::clear() {
    std::lock_guard<std::mutex> lk(mutex_);
    cache_.clear();
}

size_t StudioHdrCache::cachedModelCount() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return cache_.size();
}

} // namespace star::game
