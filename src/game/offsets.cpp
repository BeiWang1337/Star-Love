#include "game/offsets.hpp"
#include "nlohmann/json.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>

namespace star::game {

namespace {
uint64_t parseHexOrDec(const nlohmann::json& j, const char* key, uint64_t fallback) {
    if (!j.contains(key)) return fallback;
    const auto& v = j[key];
    if (v.is_number_unsigned()) return v.get<uint64_t>();
    if (v.is_number_integer()) return static_cast<uint64_t>(v.get<int64_t>());
    if (v.is_string()) {
        std::string s = v.get<std::string>();
        try {
            return std::stoull(s, nullptr, 0);
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

std::string toHexStr(uint64_t v) {
    std::ostringstream oss;
    oss << "0x" << std::hex << v;
    return oss.str();
}
} // namespace

OffsetStore& OffsetStore::instance() {
    static OffsetStore inst;
    return inst;
}

OffsetTable OffsetStore::snapshot() const {
    std::lock_guard<std::mutex> lk(mutex_);
    return table_;
}

void OffsetStore::set(const OffsetTable& next) {
    std::lock_guard<std::mutex> lk(mutex_);
    table_ = next;
}

bool OffsetStore::loadFromJson(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;

    nlohmann::json j;
    try {
        ifs >> j;
    } catch (...) {
        return false;
    }
    if (!j.is_object()) return false;

    OffsetTable next = snapshot();
    next.localPlayer      = parseHexOrDec(j, "localPlayer", next.localPlayer);
    next.entityList       = parseHexOrDec(j, "entityList", next.entityList);
    next.viewRender       = parseHexOrDec(j, "viewRender", next.viewRender);
    next.viewMatrix       = parseHexOrDec(j, "viewMatrix", next.viewMatrix);
    next.levelName        = parseHexOrDec(j, "levelName", next.levelName);
    next.svGravityPtr     = parseHexOrDec(j, "svGravityPtr", next.svGravityPtr);
    next.entitySlots      = static_cast<uint32_t>(parseHexOrDec(j, "entitySlots", next.entitySlots));
    next.entityStride     = static_cast<uint32_t>(parseHexOrDec(j, "entityStride", next.entityStride));
    next.entModelNamePtr  = parseHexOrDec(j, "entModelNamePtr", next.entModelNamePtr);
    next.entVecVelocity   = parseHexOrDec(j, "entVecVelocity", next.entVecVelocity);
    next.entOriginPtr     = parseHexOrDec(j, "entOriginPtr", next.entOriginPtr);
    next.entShieldHealth  = parseHexOrDec(j, "entShieldHealth", next.entShieldHealth);
    next.entShieldMax     = parseHexOrDec(j, "entShieldMax", next.entShieldMax);
    next.entHealth        = parseHexOrDec(j, "entHealth", next.entHealth);
    next.entTeam          = parseHexOrDec(j, "entTeam", next.entTeam);
    next.entSignifierPtr  = parseHexOrDec(j, "entSignifierPtr", next.entSignifierPtr);
    next.entLifeState       = parseHexOrDec(j, "entLifeState", next.entLifeState);
    next.entBoneMaxComputed = parseHexOrDec(j, "entBoneMaxComputed", next.entBoneMaxComputed);
    next.entBoneObj         = parseHexOrDec(j, "entBoneObj", next.entBoneObj);
    next.entCStudioHdr    = parseHexOrDec(j, "entCStudioHdr", next.entCStudioHdr);
    next.cstudioShdrOff   = parseHexOrDec(j, "cstudioShdrOff", next.cstudioShdrOff);
    next.entBleedoutState = parseHexOrDec(j, "entBleedoutState", next.entBleedoutState);

    next.playerLatestWeapons       = parseHexOrDec(j, "playerLatestWeapons", next.playerLatestWeapons);
    next.playerSelectedOffhands    = parseHexOrDec(j, "playerSelectedOffhands", next.playerSelectedOffhands);
    next.playerCameraOrigin        = parseHexOrDec(j, "playerCameraOrigin", next.playerCameraOrigin);
    next.playerViewAngles          = parseHexOrDec(j, "playerViewAngles", next.playerViewAngles);

    next.weaponSettingsBase        = parseHexOrDec(j, "weaponSettingsBase", next.weaponSettingsBase);
    next.weaponSettingMenuIcon     = parseHexOrDec(j, "weaponSettingMenuIcon", next.weaponSettingMenuIcon);
    next.weaponSettingInheritOwner = parseHexOrDec(j, "weaponSettingInheritOwner", next.weaponSettingInheritOwner);
    next.weaponSettingInheritBase  = parseHexOrDec(j, "weaponSettingInheritBase", next.weaponSettingInheritBase);
    next.weaponSettingLaunchSpeed  = parseHexOrDec(j, "weaponSettingLaunchSpeed", next.weaponSettingLaunchSpeed);
    next.weaponSettingPitchOffset  = parseHexOrDec(j, "weaponSettingPitchOffset", next.weaponSettingPitchOffset);
    next.weaponSettingGravityScale = parseHexOrDec(j, "weaponSettingGravityScale", next.weaponSettingGravityScale);
    next.weaponSettingIsMelee      = parseHexOrDec(j, "weaponSettingIsMelee", next.weaponSettingIsMelee);
    next.weaponSettingGrenadeOff   = parseHexOrDec(j, "weaponSettingGrenadeOff", next.weaponSettingGrenadeOff);
    next.weaponSettingFuseTime     = parseHexOrDec(j, "weaponSettingFuseTime", next.weaponSettingFuseTime);

    set(next);
    return true;
}

bool OffsetStore::saveToJson(const std::string& path) const {
    OffsetTable t = snapshot();
    nlohmann::json j;
    j["localPlayer"]      = toHexStr(t.localPlayer);
    j["entityList"]       = toHexStr(t.entityList);
    j["viewRender"]       = toHexStr(t.viewRender);
    j["viewMatrix"]       = toHexStr(t.viewMatrix);
    j["levelName"]        = toHexStr(t.levelName);
    j["svGravityPtr"]     = toHexStr(t.svGravityPtr);
    j["entitySlots"]      = toHexStr(t.entitySlots);
    j["entityStride"]     = toHexStr(t.entityStride);
    j["entModelNamePtr"]  = toHexStr(t.entModelNamePtr);
    j["entVecVelocity"]   = toHexStr(t.entVecVelocity);
    j["entOriginPtr"]     = toHexStr(t.entOriginPtr);
    j["entShieldHealth"]  = toHexStr(t.entShieldHealth);
    j["entShieldMax"]     = toHexStr(t.entShieldMax);
    j["entHealth"]        = toHexStr(t.entHealth);
    j["entTeam"]          = toHexStr(t.entTeam);
    j["entSignifierPtr"]  = toHexStr(t.entSignifierPtr);
    j["entLifeState"]       = toHexStr(t.entLifeState);
    j["entBoneMaxComputed"] = toHexStr(t.entBoneMaxComputed);
    j["entBoneObj"]         = toHexStr(t.entBoneObj);
    j["entCStudioHdr"]    = toHexStr(t.entCStudioHdr);
    j["cstudioShdrOff"]   = toHexStr(t.cstudioShdrOff);
    j["entBleedoutState"] = toHexStr(t.entBleedoutState);

    j["playerLatestWeapons"]       = toHexStr(t.playerLatestWeapons);
    j["playerSelectedOffhands"]    = toHexStr(t.playerSelectedOffhands);
    j["playerCameraOrigin"]        = toHexStr(t.playerCameraOrigin);
    j["playerViewAngles"]          = toHexStr(t.playerViewAngles);

    j["weaponSettingsBase"]        = toHexStr(t.weaponSettingsBase);
    j["weaponSettingMenuIcon"]     = toHexStr(t.weaponSettingMenuIcon);
    j["weaponSettingInheritOwner"] = toHexStr(t.weaponSettingInheritOwner);
    j["weaponSettingInheritBase"]  = toHexStr(t.weaponSettingInheritBase);
    j["weaponSettingLaunchSpeed"]  = toHexStr(t.weaponSettingLaunchSpeed);
    j["weaponSettingPitchOffset"]  = toHexStr(t.weaponSettingPitchOffset);
    j["weaponSettingGravityScale"] = toHexStr(t.weaponSettingGravityScale);
    j["weaponSettingIsMelee"]      = toHexStr(t.weaponSettingIsMelee);
    j["weaponSettingGrenadeOff"]   = toHexStr(t.weaponSettingGrenadeOff);
    j["weaponSettingFuseTime"]     = toHexStr(t.weaponSettingFuseTime);

    std::ofstream ofs(path);
    if (!ofs.is_open()) return false;
    ofs << std::setw(2) << j << "\n";
    return true;
}

} // namespace star::game
