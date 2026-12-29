#include "dumper/pe_dumper.hpp"
#include "api.h"
#include <chrono>
#include <cstring>
#include <fstream>
#include <vector>

namespace star::dumper {

PeDumpResult PeDumper::dumpModuleToDisk(core::MemoryAccessor& mem,
                                        const core::ModulePeInfo& pe,
                                        const std::string& outputPath) {
    auto t0 = std::chrono::steady_clock::now();
    PeDumpResult res{};
    res.outputPath = outputPath;

    if (!pe.valid || pe.baseAddress == 0 || pe.sizeOfImage < 0x1000 || pe.sizeOfImage > 0x40000000u) {
        res.message = "无效的模块信息或镜像大小异常";
        return res;
    }

    std::vector<uint8_t> image(pe.sizeOfImage, 0);
    star_touch_writable(image.data(), image.size());

    size_t copied = mem.readExact(pe.baseAddress, image.data(), image.size());
    res.bytesCopiedFromMem = copied;

    if (copied < 0x1000 || image[0] != 'M' || image[1] != 'Z') {
        res.message = "无法读取有效 PE 头";
        return res;
    }

    // 平铺修正：令 PointerToRawData == VirtualAddress，SizeOfRawData == VirtualSize
    uint32_t lfanew = 0;
    std::memcpy(&lfanew, image.data() + 0x3C, 4);
    if (lfanew + 0x100 <= image.size()) {
        uint16_t numSec = 0, optSize = 0;
        std::memcpy(&numSec, image.data() + lfanew + 6, 2);
        std::memcpy(&optSize, image.data() + lfanew + 20, 2);
        size_t secOff = static_cast<size_t>(lfanew) + 24 + optSize;
        for (uint16_t i = 0; i < numSec && secOff + 40 <= image.size(); ++i, secOff += 40) {
            uint32_t vSize = 0, vAddr = 0;
            std::memcpy(&vSize, image.data() + secOff + 8, 4);
            std::memcpy(&vAddr, image.data() + secOff + 12, 4);
            std::memcpy(image.data() + secOff + 16, &vSize, 4); // SizeOfRawData = VirtualSize
            std::memcpy(image.data() + secOff + 20, &vAddr, 4); // PointerToRawData = VirtualAddress
        }
    }

    std::ofstream ofs(outputPath, std::ios::binary);
    if (!ofs.is_open()) {
        res.message = "无法创建输出文件: " + outputPath;
        return res;
    }
    ofs.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    ofs.close();

    res.success = true;
    res.bytesWritten = image.size();
    res.elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    res.message = "平铺 PE 镜像已导出至 " + outputPath;
    return res;
}

} // namespace star::dumper
