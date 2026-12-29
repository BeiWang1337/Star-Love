#include "dumper/pattern_scanner.hpp"
#include "api.h"
#include <cstdio>
#include <cstring>

namespace star::dumper {

namespace {
bool parsePattern(const std::string& pattern, std::vector<int>& outBytes) {
    outBytes.clear();
    const char* p = pattern.c_str();
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p == '?') {
            outBytes.push_back(-1);
            ++p;
            if (*p == '?') ++p;
        } else {
            unsigned int byteVal = 0;
            if (std::sscanf(p, "%2x", &byteVal) != 1) return false;
            outBytes.push_back(static_cast<int>(byteVal & 0xFFu));
            if (p[0] && p[1]) p += 2;
            else break;
        }
    }
    return !outBytes.empty();
}
} // namespace

std::vector<size_t> PatternScanner::findAllInBuffer(const std::vector<uint8_t>& buf,
                                                    const std::string& pattern) {
    std::vector<size_t> hits;
    std::vector<int> pat;
    if (!parsePattern(pattern, pat) || pat.size() > buf.size()) return hits;

    const size_t limit = buf.size() - pat.size();
    const int first = pat[0];
    for (size_t i = 0; i <= limit; ++i) {
        if (first != -1 && buf[i] != static_cast<uint8_t>(first)) continue;
        bool matched = true;
        for (size_t j = 1; j < pat.size(); ++j) {
            if (pat[j] != -1 && buf[i + j] != static_cast<uint8_t>(pat[j])) {
                matched = false;
                break;
            }
        }
        if (matched) hits.push_back(i);
    }
    return hits;
}

uint64_t PatternScanner::resolveRipRva(const std::vector<uint8_t>& buf,
                                       uint32_t sectionVa,
                                       size_t matchOffset,
                                       int dispOffset,
                                       int instrLength,
                                       int64_t extraAdjust) {
    if (matchOffset + static_cast<size_t>(dispOffset) + 4 > buf.size()) return 0;
    int32_t disp = 0;
    std::memcpy(&disp, buf.data() + matchOffset + dispOffset, 4);
    int64_t rva = static_cast<int64_t>(sectionVa) +
                  static_cast<int64_t>(matchOffset) +
                  static_cast<int64_t>(instrLength) +
                  static_cast<int64_t>(disp) +
                  extraAdjust;
    return (rva > 0) ? static_cast<uint64_t>(rva) : 0ULL;
}

uint64_t PatternScanner::findCStringRva(const std::vector<uint8_t>& buf,
                                        uint32_t sectionVa,
                                        const std::string& target) {
    if (target.empty() || buf.size() < target.size() + 1) return 0;
    const size_t n = target.size() + 1;
    const size_t limit = buf.size() - n;
    for (size_t i = 0; i <= limit; ++i) {
        if (i > 0 && buf[i - 1] != 0) continue;
        if (std::memcmp(buf.data() + i, target.c_str(), n) == 0) {
            return static_cast<uint64_t>(sectionVa) + i;
        }
    }
    return 0;
}

bool PatternScanner::readSectionBytes(core::MemoryAccessor& mem,
                                      const core::ModulePeInfo& pe,
                                      const std::string& sectionName,
                                      std::vector<uint8_t>& outBytes,
                                      uint32_t& outSectionVa) {
    for (const auto& sec : pe.sections) {
        if (sec.name == sectionName && sec.virtualSize > 0) {
            outSectionVa = sec.virtualAddress;
            outBytes.assign(sec.virtualSize, 0);
            star_touch_writable(outBytes.data(), outBytes.size());
            size_t got = mem.readExact(pe.baseAddress + sec.virtualAddress,
                                       outBytes.data(), outBytes.size());
            return got > 0;
        }
    }
    return false;
}

} // namespace star::dumper
