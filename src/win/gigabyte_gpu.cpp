#include "win/gigabyte_gpu.h"

#include <windows.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/fusion2_gpu.h"
#include "win/log.h"

namespace rl {

using NvStatus = int;
using NvPhysicalGpuHandle = void*;
using NvQueryInterface = void* (*)(uint32_t);
using NvInitialize = NvStatus (*)();
using NvUnload = NvStatus (*)();
using NvEnumPhysicalGpus = NvStatus (*)(NvPhysicalGpuHandle*, int*);
using NvGpuGetFullName = NvStatus (*)(NvPhysicalGpuHandle, char*);
using NvGpuGetPciIdentifiers = NvStatus (*)(NvPhysicalGpuHandle, uint32_t*, uint32_t*, uint32_t*, uint32_t*);

struct NvI2cInfoV3 {
    uint32_t version;
    uint32_t displayMask;
    uint8_t isDdcPort;
    uint8_t i2cDevAddress;
    uint8_t* i2cRegAddress;
    uint32_t regAddrSize;
    uint8_t* data;
    uint32_t size;
    uint32_t i2cSpeed;
    uint32_t i2cSpeedKhz;
    uint8_t portId;
    uint32_t isPortIdSet;
};
using NvI2cWriteEx = NvStatus (*)(NvPhysicalGpuHandle, NvI2cInfoV3*, uint32_t*);

struct Nvapi {
    HMODULE module = nullptr;
    NvInitialize initialize = nullptr;
    NvUnload unload = nullptr;
    NvEnumPhysicalGpus enumGpus = nullptr;
    NvGpuGetFullName getName = nullptr;
    NvGpuGetPciIdentifiers getPci = nullptr;
    NvI2cWriteEx i2cWrite = nullptr;
    bool ready = false;
};

static void* queryNvapi(NvQueryInterface query, uint32_t id) { return query ? query(id) : nullptr; }

static Nvapi& nvapi() {
    static Nvapi api;
    if (api.ready) return api;
    api.module = LoadLibraryA("nvapi64.dll");
    if (!api.module) api.module = LoadLibraryA("nvapi.dll");
    if (!api.module) return api;
    union {
        FARPROC proc;
        NvQueryInterface query;
    } queryCast{GetProcAddress(api.module, "nvapi_QueryInterface")};
    auto query = queryCast.query;
    api.initialize = reinterpret_cast<NvInitialize>(queryNvapi(query, 0x0150E828));
    api.unload = reinterpret_cast<NvUnload>(queryNvapi(query, 0xD22BDD7E));
    api.enumGpus = reinterpret_cast<NvEnumPhysicalGpus>(queryNvapi(query, 0xE5AC921F));
    api.getName = reinterpret_cast<NvGpuGetFullName>(queryNvapi(query, 0x0CEEE8E9F));
    api.getPci = reinterpret_cast<NvGpuGetPciIdentifiers>(queryNvapi(query, 0x2DDFB66E));
    api.i2cWrite = reinterpret_cast<NvI2cWriteEx>(queryNvapi(query, 0x283AC65A));
    api.ready = api.initialize && api.enumGpus && api.getName && api.getPci && api.i2cWrite &&
                api.initialize() == 0;
    return api;
}

static bool findGigabyteGpu(NvPhysicalGpuHandle& out, std::string* logText = nullptr) {
    Nvapi& api = nvapi();
    if (!api.ready) {
        if (logText) *logText += "nvapi unavailable or initialize failed\n";
        return false;
    }
    NvPhysicalGpuHandle handles[64]{};
    int count = 0;
    if (api.enumGpus(handles, &count) != 0) {
        if (logText) *logText += "NvAPI_EnumPhysicalGPUs failed\n";
        return false;
    }
    for (int i = 0; i < count; ++i) {
        char name[64]{};
        uint32_t device = 0, subsystem = 0, revision = 0, extDevice = 0;
        api.getName(handles[i], name);
        api.getPci(handles[i], &device, &subsystem, &revision, &extDevice);
        char line[256];
        std::snprintf(line, sizeof line, "gpu%d name=%s device=0x%08X subsystem=0x%08X\n", i, name, device, subsystem);
        if (logText) *logText += line;
        const bool exactTarget = device == 0x270510DE && subsystem == 0x413C1458;
        if (exactTarget) {
            out = handles[i];
            return true;
        }
    }
    if (logText) *logText += "no RTX 4070 Ti SUPER target GPU found\n";
    return false;
}

bool GigabyteGpuDevice::ensureReady() {
    if (available_) return true;
    if (tried_) return false;
    tried_ = true;
    std::string text;
    if (!findGigabyteGpu(gpu_, &text)) {
        logLine("gpu: " + text);
        return false;
    }
    available_ = true;
    logLine("gpu: exact Gigabyte RTX 4070 Ti SUPER target found");
    return true;
}

bool GigabyteGpuDevice::writePacket(const std::array<uint8_t, 8>& packet) {
    if (!fusion2gpu::isAllowedVolatile(packet)) {
        logLine("gpu: refusing unknown or persistent I2C packet");
        return false;
    }
    Nvapi& api = nvapi();
    if (!api.ready || !gpu_) return false;
    std::array<uint8_t, 8> mutablePacket = packet;
    NvI2cInfoV3 info{};
    info.version = (3u << 16) | (uint32_t)sizeof(info);
    info.displayMask = 0;
    info.isDdcPort = 0;
    info.i2cDevAddress = fusion2gpu::kI2cAddress << 1;
    info.i2cRegAddress = nullptr;
    info.regAddrSize = 0;
    info.data = mutablePacket.data();
    info.size = (uint32_t)mutablePacket.size();
    info.i2cSpeed = 0xFFFF;
    info.i2cSpeedKhz = 0;
    info.portId = 1;
    info.isPortIdSet = 1;
    uint32_t unknown = 0;
    return api.i2cWrite(gpu_, &info, &unknown) == 0;
}

bool GigabyteGpuDevice::apply(const LightState& s) {
    if (!ensureReady()) return false;
    bool ok = true;
    Sleep(10);
    for (const auto& packet : fusion2gpu::packetsFor(s)) {
        if (!writePacket(packet)) ok = false;
        Sleep(packet[0] == 0x88 ? 10 : 2);
    }
    if (!ok) {
        available_ = false;
        tried_ = false;  // allow the 10 s retry timer to rediscover after driver/device recovery
        logLine("gpu: one or more I2C writes failed");
    }
    return ok;
}

std::string GigabyteGpuDevice::probe() {
    std::string out = "== GPU (Gigabyte Fusion2 over NVAPI I2C) ==\n";
    NvPhysicalGpuHandle gpu = nullptr;
    if (findGigabyteGpu(gpu, &out)) out += "target: present, Fusion2 I2C address 0x71\n";
    return out;
}

}  // namespace rl
