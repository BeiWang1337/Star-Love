#include "dumper/offset_dumper.hpp"
#include "dumper/pattern_scanner.hpp"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace star::dumper {

namespace {
/// 在 .data typedescription_t 静态表与 .text RecvProp 初始化指令中投票提取 NetVar 偏移
bool findNetVarOffset(const std::vector<uint8_t>& text,
                      uint32_t textVa,
                      const std::vector<uint8_t>& rdata,
                      uint32_t rdataVa,
                      const std::vector<uint8_t>& dataTail,
                      uint64_t imageBase,
                      const std::string& propName,
                      uint64_t& outOffset,
                      std::string& outSource) {
    uint64_t strRva = PatternScanner::findCStringRva(rdata, rdataVa, propName);
    if (strRva == 0) return false;
    uint64_t strVa = imageBase + strRva;

    // 1) 扫描 .data 末段中 8 字节对齐的静态表项: [qword ptrToName][uint32 offset]
    if (!dataTail.empty()) {
        for (size_t k = 0; k + 16 <= dataTail.size(); k += 8) {
            uint64_t ptr = 0;
            std::memcpy(&ptr, dataTail.data() + k, 8);
            if (ptr != strVa) continue;
            uint32_t off = 0;
            std::memcpy(&off, dataTail.data() + k + 8, 4);
            if (off >= 0x10 && off < 0x8000) {
                outOffset = off;
                outSource = ".data 静态描述符";
                return true;
            }
        }
    }

    // 2) 回退扫描 .text 初始化函数：对每个指向 propName 的 LEA 块按单条属性边界截取并投票
    std::unordered_map<uint32_t, int> pairedVotes;
    std::unordered_map<uint32_t, int> singleVotes;

    for (size_t k = 0; k + 7 <= text.size(); ++k) {
        if ((text[k] == 0x48 || text[k] == 0x4c) &&
            text[k + 1] == 0x8d &&
            ((text[k + 2] & 0xc7) == 0x05)) {
            int32_t disp = 0;
            std::memcpy(&disp, text.data() + k + 3, 4);
            uint64_t tgt = static_cast<uint64_t>(textVa) + k + 7 + disp;
            if (tgt != strRva) continue;

            // 截断到下一个 LEA [rip+disp]，防止跨属性串扰（如 m_shieldHealth vs m_shieldHealthMax）
            size_t end = (k + 0x60 < text.size()) ? (k + 0x60) : text.size();
            for (size_t j = k + 7; j + 7 <= end; ++j) {
                if ((text[j] == 0x48 || text[j] == 0x4c) &&
                    text[j + 1] == 0x8d &&
                    ((text[j + 2] & 0xc7) == 0x05)) {
                    end = j;
                    break;
                }
            }

            std::vector<uint32_t> qimms;
            std::vector<uint32_t> dimms;
            for (size_t i = k + 7; i < end; ++i) {
                if (i + 11 <= end && text[i] == 0x48 && text[i + 1] == 0xc7 && text[i + 2] == 0x05) {
                    uint32_t imm = 0;
                    std::memcpy(&imm, text.data() + i + 7, 4);
                    if (imm >= 0x10 && imm < 0x8000) qimms.push_back(imm);
                } else if (i + 10 <= end && text[i] == 0xc7 && text[i + 1] == 0x05) {
                    uint32_t imm = 0;
                    std::memcpy(&imm, text.data() + i + 6, 4);
                    if (imm >= 0x10 && imm < 0x8000 && imm != 0xFFFFFFFFu) dimms.push_back(imm);
                }
            }

            bool foundPair = false;
            for (uint32_t q : qimms) {
                if (std::find(dimms.begin(), dimms.end(), q) != dimms.end()) {
                    pairedVotes[q] += 1;
                    foundPair = true;
                    break;
                }
            }
            if (!foundPair) {
                for (uint32_t q : qimms) singleVotes[q] += 1;
                for (uint32_t d : dimms) singleVotes[d] += 1;
            }
        }
    }

    if (!pairedVotes.empty()) {
        uint32_t bestOff = 0;
        int bestCnt = -1;
        for (const auto& kv : pairedVotes) {
            if (kv.second > bestCnt || (kv.second == bestCnt && kv.first < bestOff)) {
                bestCnt = kv.second;
                bestOff = kv.first;
            }
        }
        outOffset = bestOff;
        outSource = ".text 成对初始化器 (" + std::to_string(bestCnt) + " 票)";
        return true;
    }

    if (!singleVotes.empty()) {
        uint32_t bestOff = 0;
        int bestCnt = -1;
        for (const auto& kv : singleVotes) {
            if (kv.second > bestCnt || (kv.second == bestCnt && kv.first < bestOff)) {
                bestCnt = kv.second;
                bestOff = kv.first;
            }
        }
        outOffset = bestOff;
        outSource = ".text 单指令初始化器 (" + std::to_string(bestCnt) + " 票)";
        return true;
    }
    return false;
}
} // namespace

OffsetDumpReport OffsetDumper::run(core::MemoryAccessor& mem,
                                   const core::ModulePeInfo& pe,
                                   bool dumpLiveModels) {
    auto t0 = std::chrono::steady_clock::now();
    OffsetDumpReport report{};
    report.timeDateStamp = pe.timeDateStamp;
    report.sizeOfImage = pe.sizeOfImage;
    report.table = game::OffsetStore::instance().snapshot();

    if (!pe.valid || pe.baseAddress == 0) {
        report.summaryMessage = "目标 PE 元数据无效，请先附着游戏进程。";
        return report;
    }

    std::vector<uint8_t> textBytes, rdataBytes;
    uint32_t textVa = 0, rdataVa = 0;
    if (!PatternScanner::readSectionBytes(mem, pe, ".text", textBytes, textVa)) {
        report.summaryMessage = "读取远程 .text 节区失败。";
        return report;
    }
    PatternScanner::readSectionBytes(mem, pe, ".rdata", rdataBytes, rdataVa);

    // 读取 .data 末段 16 MiB（保持 8 字节边界对齐，避免静态描述符指针扫描失步）
    std::vector<uint8_t> dataTail;
    uint32_t dataTailVa = 0;
    for (const auto& sec : pe.sections) {
        if (sec.name == ".data" && sec.virtualSize > 0x200000u) {
            uint32_t tailLen = 0x1000000u; // 末尾 16 MiB
            if (tailLen > sec.virtualSize) tailLen = sec.virtualSize;
            dataTailVa = sec.virtualAddress + (sec.virtualSize - tailLen);
            const uint32_t rem = dataTailVa & 7u;
            if (rem != 0) {
                const uint32_t adj = 8u - rem;
                dataTailVa += adj;
                tailLen = (tailLen > adj) ? (tailLen - adj) : 0;
            }
            if (tailLen > 0) {
                dataTail.assign(tailLen, 0);
                star_touch_writable(dataTail.data(), dataTail.size());
                mem.readExact(pe.baseAddress + dataTailVa, dataTail.data(), dataTail.size());
            }
            break;
        }
    }

    // ---- 1. 全局指针签名扫描 ----
    struct GlobalSig {
        const char* name;
        PatternSpec spec;
        uint64_t* dst;
    };
    GlobalSig gSigs[] = {
        {
            "LOCAL_PLAYER",
            {"48 8B 05 ? ? ? ? 48 8D 0D ? ? ? ? 44 88 25", 3, 7, 8},
            &report.table.localPlayer
        },
        {
            "ENTITY_LIST",
            {"8B 01 83 F8 FF 74 1F 0F B7 C8 48 8D 15 ? ? ? ? 48 C1 E1 05", 13, 17, 0},
            &report.table.entityList
        },
        {
            "VIEW_RENDER",
            {"44 39 70 5C 74 6C 48 8B 05 ? ? ? ? 48 85 C0 48 8D 48 10", 9, 13, 0},
            &report.table.viewRender
        },
        {
            "LEVEL_NAME",
            {"48 8B F9 41 B8 00 01 00 00 48 8D 0D ? ? ? ? E8", 12, 16, 0},
            &report.table.levelName
        }
    };

    int okCount = 0;
    for (const auto& gs : gSigs) {
        auto hits = PatternScanner::findAllInBuffer(textBytes, gs.spec.pattern);
        if (!hits.empty()) {
            uint64_t rva = PatternScanner::resolveRipRva(
                textBytes, textVa, hits[0],
                gs.spec.dispOffset, gs.spec.instrLength, gs.spec.extraAdjust);
            if (rva != 0) {
                *gs.dst = rva;
                report.entries.push_back({gs.name, rva, true, ".text 特征码 (" + std::to_string(hits.size()) + " 命中)"});
                ++okCount;
                continue;
            }
        }
        report.entries.push_back({gs.name, *gs.dst, false, "未命中，保留当前值"});
    }

    // VIEW_MATRIX 提取（验证访问 VIEW_MATRIX 的渲染指令偏移 0x11a390）
    {
        auto hits = PatternScanner::findAllInBuffer(textBytes, "48 8B 82 ? ? ? ? 4C 8B E1 41 8B B8");
        if (!hits.empty() && hits[0] + 7 <= textBytes.size()) {
            uint32_t disp = 0;
            std::memcpy(&disp, textBytes.data() + hits[0] + 3, 4);
            report.table.viewMatrix = disp;
            report.entries.push_back({"VIEW_MATRIX", disp, true, ".text CViewRender 指令偏移"});
            ++okCount;
        } else {
            report.entries.push_back({"VIEW_MATRIX", report.table.viewMatrix, false, "沿用默认值"});
        }
    }

    // ---- 2. NetVar / DataMap 字段偏移提取 ----
    struct NetVarTask {
        const char* label;
        const char* prop;
        uint64_t* dst;
    };
    NetVarTask nvs[] = {
        {"ENT_MODEL_NAME_PTR",  "m_ModelName",       &report.table.entModelNamePtr},
        {"ENT_VEC_VELOCITY",    "m_vecAbsVelocity",  &report.table.entVecVelocity},
        {"ENT_SHIELD_HEALTH",   "m_shieldHealth",    &report.table.entShieldHealth},
        {"ENT_SHIELD_MAX",      "m_shieldHealthMax", &report.table.entShieldMax},
        {"ENT_HEALTH",          "m_iHealth",         &report.table.entHealth},
        {"ENT_TEAM",            "m_iTeamNum",        &report.table.entTeam},
        {"ENT_SIGNIFIER_PTR",   "m_iSignifierName",  &report.table.entSignifierPtr},
        {"ENT_LIFESTATE",       "m_lifeState",       &report.table.entLifeState}
    };

    if (!rdataBytes.empty()) {
        for (const auto& nv : nvs) {
            uint64_t val = 0;
            std::string src;
            if (findNetVarOffset(textBytes, textVa, rdataBytes, rdataVa,
                                 dataTail, pe.baseAddress,
                                 nv.prop, val, src)) {
                *nv.dst = val;
                report.entries.push_back({nv.label, val, true, src});
                ++okCount;
            } else {
                report.entries.push_back({nv.label, *nv.dst, false, "沿用当前值"});
            }
        }
    }

    // ---- 3. 实时模型 studiohdr_t 骨骼字典采集 ----
    if (dumpLiveModels) {
        const size_t listBytes = static_cast<size_t>(report.table.entitySlots) * report.table.entityStride;
        std::vector<uint8_t> entList(listBytes, 0);
        star_touch_writable(entList.data(), entList.size());
        if (mem.readExact(pe.baseAddress + report.table.entityList, entList.data(), entList.size()) == listBytes) {
            game::StudioHdrCache cache;
            std::unordered_set<uint64_t> seenShdr;
            for (uint32_t i = 0; i < report.table.entitySlots && report.models.size() < 16; ++i) {
                uint64_t ent = 0;
                std::memcpy(&ent, entList.data() + static_cast<size_t>(i) * report.table.entityStride, 8);
                if (!core::isValidUserPtr(ent, 0x1000)) continue;

                int hp = 0;
                uint64_t cstudio = 0, shdr = 0;
                if (!mem.read(ent + report.table.entHealth, hp) || hp <= 0 || hp > 1000) continue;
                if (!mem.read(ent + report.table.entCStudioHdr, cstudio) || !core::isValidUserPtr(cstudio, 16)) continue;
                if (!mem.read(cstudio + report.table.cstudioShdrOff, shdr) || !core::isValidUserPtr(shdr, 0x400)) continue;
                if (!seenShdr.insert(shdr).second) continue;

                game::StudioModelSummary summary;
                if (cache.inspectFull(mem, shdr, summary)) {
                    report.models.push_back(std::move(summary));
                }
            }
        }
    }

    report.success = (okCount > 0);
    report.elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();

    std::ostringstream oss;
    oss << "Dump 完成: 校验成功 " << okCount << " 项, 导出模型 " << report.models.size()
        << " 个, 耗时 " << std::fixed << std::setprecision(1) << report.elapsedMs << " ms";
    report.summaryMessage = oss.str();
    return report;
}

bool OffsetDumper::exportCppHeader(const OffsetDumpReport& report, const std::string& path) {
    std::ofstream ofs(path);
    if (!ofs.is_open()) return false;

    ofs << "#pragma once\n"
        << "#include <cstdint>\n\n"
        << "// 由 StarDumper 自动导出 (TimeDateStamp=0x" << std::hex << report.timeDateStamp
        << ", SizeOfImage=0x" << report.sizeOfImage << std::dec << ")\n"
        << "namespace dumped_offsets {\n";
    for (const auto& e : report.entries) {
        ofs << "    constexpr uint64_t " << std::left << std::setw(22) << e.name
            << " = 0x" << std::hex << e.value << std::dec << "; // "
            << (e.verified ? "[VERIFIED] " : "[FALLBACK] ") << e.source << "\n";
    }
    ofs << "    constexpr uint64_t ENT_ORIGIN_PTR         = 0x" << std::hex << report.table.entOriginPtr << ";\n"
        << "    constexpr uint64_t ENT_BONE_OBJ           = 0x" << report.table.entBoneObj << ";\n"
        << "    constexpr uint64_t ENT_CSTUDIOHDR         = 0x" << report.table.entCStudioHdr << ";\n"
        << "    constexpr uint64_t CSTUDIO_SHDR_OFF       = 0x" << report.table.cstudioShdrOff << ";\n"
        << std::dec << "} // namespace dumped_offsets\n";
    return true;
}

bool OffsetDumper::exportModelsJson(const OffsetDumpReport& report, const std::string& path) {
    nlohmann::json root = nlohmann::json::array();
    for (const auto& m : report.models) {
        nlohmann::json jm;
        std::ostringstream addr;
        addr << "0x" << std::hex << m.shdrAddress;
        jm["shdrAddress"] = addr.str();
        jm["numBones"] = m.numBones;
        jm["numHitboxes"] = m.numHitboxes;
        jm["resolvedJoints20"] = m.boneMap.bones;

        nlohmann::json jBones = nlohmann::json::array();
        for (const auto& b : m.bones) {
            jBones.push_back({{"index", b.index}, {"name", b.name}});
        }
        jm["bones"] = jBones;

        nlohmann::json jHbs = nlohmann::json::array();
        for (const auto& hb : m.hitboxes) {
            jHbs.push_back({{"bone", hb.bone}, {"group", hb.group}});
        }
        jm["hitboxes"] = jHbs;
        root.push_back(std::move(jm));
    }

    std::ofstream ofs(path);
    if (!ofs.is_open()) return false;
    ofs << std::setw(2) << root << "\n";
    return true;
}

} // namespace star::dumper
