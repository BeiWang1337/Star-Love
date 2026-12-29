/**
 * @file dumper_cli.cpp
 * @brief 独立命令行偏移与 PE 镜像转储工具（基于 Star-HV ABI v19）
 *
 * 用法：
 *   StarDumper.exe                    # 扫描 r5apex_dx12.exe 偏移并输出 offsets.json / dumped_offsets.hpp / studio_bones.json
 *   StarDumper.exe --track            # 强制先开启硬件 CR3 追踪窗口捕获影子根
 *   StarDumper.exe --pe-dump out.bin  # 同时将内存镜像按平铺节区转储至 out.bin
 */

#include "core/cr3_resolver.hpp"
#include "core/hv_session.hpp"
#include "core/memory.hpp"
#include "core/process_watcher.hpp"
#include "dumper/offset_dumper.hpp"
#include "dumper/pe_dumper.hpp"
#include "game/offsets.hpp"

#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <string>

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    bool forceTrack = false;
    std::string peDumpOut;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--track") == 0) {
            forceTrack = true;
        } else if (std::strcmp(argv[i], "--pe-dump") == 0 && i + 1 < argc) {
            peDumpOut = argv[++i];
        }
    }

    star::core::HvSession hv;
    if (!hv.probe()) {
        std::fprintf(stderr, "[-] %s\n", hv.statusSummary().c_str());
        return 1;
    }

    star::core::Cr3Resolver cr3;
    star::core::MemoryAccessor mem(cr3);
    star::core::ProcessWatcher watcher("r5apex_dx12.exe");

    if (!watcher.attach(cr3, mem)) {
        std::fprintf(stderr, "[-] 未找到或无法附着 r5apex_dx12.exe。\n");
        return 1;
    }

    if (forceTrack) {
        std::printf("[*] 正在开启 Star-HV 硬件 CR3 捕获窗口...\n");
        cr3.captureShadowCr3(16, 300);
    }

    auto info = cr3.info();
    auto diag = cr3.diagnostics();
    const auto& pe = watcher.peInfo();

    std::printf("[+] Star-HV ABI v%u | PID=%llu | ActiveCR3=0x%llX (%s) | Base=0x%llX | Size=0x%X | TS=0x%08X\n",
                star::core::HvSession::abiVersion(),
                static_cast<unsigned long long>(info.pid),
                static_cast<unsigned long long>(diag.activeCr3),
                diag.usingShadowCr3 ? "ShadowCR3" : "StaticDTB",
                static_cast<unsigned long long>(info.baseAddress),
                pe.sizeOfImage,
                pe.timeDateStamp);

    auto report = star::dumper::OffsetDumper::run(mem, pe, true);
    std::printf("[+] %s\n\n", report.summaryMessage.c_str());

    for (const auto& e : report.entries) {
        std::printf("  %-22s = 0x%-10llX [%s] %s\n",
                    e.name.c_str(),
                    static_cast<unsigned long long>(e.value),
                    e.verified ? "VERIFIED" : "FALLBACK",
                    e.source.c_str());
    }

    star::game::OffsetStore::instance().set(report.table);
    star::game::OffsetStore::instance().saveToJson("offsets.json");
    star::dumper::OffsetDumper::exportCppHeader(report, "dumped_offsets.hpp");
    star::dumper::OffsetDumper::exportModelsJson(report, "studio_bones.json");
    std::printf("\n[+] 已生成: offsets.json, dumped_offsets.hpp, studio_bones.json (含 %zu 个模型)\n",
                report.models.size());

    if (!peDumpOut.empty()) {
        std::printf("[*] 正在平铺转储 PE 镜像至 %s ...\n", peDumpOut.c_str());
        auto peRes = star::dumper::PeDumper::dumpModuleToDisk(mem, pe, peDumpOut);
        std::printf("[%c] %s (copied=%llu bytes, %.1f ms)\n",
                    peRes.success ? '+' : '-',
                    peRes.message.c_str(),
                    static_cast<unsigned long long>(peRes.bytesCopiedFromMem),
                    peRes.elapsedMs);
    }

    return report.success ? 0 : 1;
}
