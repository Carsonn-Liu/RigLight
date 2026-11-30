#include "win/ene_ram.h"

#include <cstdio>

#include "win/log.h"

namespace rl {

EneRam::~EneRam() { shutdown(); }

void EneRam::start() {
    if (worker_.joinable()) return;
    worker_ = std::thread([this] { workerMain(); });
}

void EneRam::apply(const LightState& s) {
    {
        std::lock_guard lk(mu_);
        pending_ = s;
        lastState_ = s;
    }
    cv_.notify_all();
}

void EneRam::shutdown() {
    std::optional<LightState> release;
    {
        std::lock_guard lk(mu_);
        quit_ = true;
        if (!releaseWritten_ && lastState_) {
            release = *lastState_;
            releaseWritten_ = true;
        }
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
    if (release) writeRelease(*release);
}

bool EneRam::isEne(CtiIo& io, ene::DeviceId id) {
    for (uint8_t cmd = 0xA0; cmd <= 0xAF; ++cmd) {
        uint8_t v = 0;
        if (!io.readByte(id.controller, id.address, cmd, v) || v != cmd - 0xA0) return false;
    }
    return true;
}

bool EneRam::readProfile(CtiIo& io, ene::DeviceId id, ene::Profile& profile) {
    profile.firmware.clear();
    for (int i = 0; i < 16; ++i) {
        uint8_t ch = 0;
        if (!io.eneRead(id, ene::kRegDeviceName + i, ch)) return false;
        if (ch) profile.firmware += (char)ch;
    }
    uint8_t c2 = 0, c3 = 0;
    if (!io.eneRead(id, ene::kRegConfigTable + 2, c2)) return false;
    if (!io.eneRead(id, ene::kRegConfigTable + 3, c3)) return false;
    profile.ledCount = c2 > c3 ? c2 : c3;
    if (profile.ledCount > 30) profile.ledCount = 30;
    return profile.supported();
}

std::vector<EneRam::Target> EneRam::scan(CtiIo& io) {
    // Target-machine scan: the two validated ADATA DIMM controller addresses. Do not probe the
    // broader DDR5 SPD/PMIC address space; lighting writes are never sent before these reads pass.
    static constexpr uint8_t addresses[] = {0x71, 0x73};
    std::vector<Target> out;
    for (uint8_t addr : addresses) {
        ene::DeviceId id{0, addr};
        if (!isEne(io, id)) continue;
        ene::Profile p;
        if (readProfile(io, id, p)) out.push_back({id, p});
    }
    return out;
}

bool EneRam::writeOps(CtiIo& io, const Target& t, const std::vector<ene::WriteOp>& ops) {
    if (!ene::writesOnlyLightingRegisters(ops, t.profile.ledCount)) {
        logLine("ene: refusing script outside lighting registers");
        return false;
    }
    const uint16_t directEnd = ene::kRegColorsDirectV2 + t.profile.ledCount * 3 - 1;
    const uint16_t effectEnd = ene::kRegColorsEffectV2 + t.profile.ledCount * 3 - 1;
    auto isColorReg = [&](uint16_t reg) {
        return (reg >= ene::kRegColorsDirectV2 && reg <= directEnd) ||
               (reg >= ene::kRegColorsEffectV2 && reg <= effectEnd);
    };
    bool ok = true;
    for (size_t i = 0; i < ops.size();) {
        const ene::WriteOp& op = ops[i];
        bool writeOk = false;
        if (isColorReg(op.reg)) {
            // ENE color buffers require SMBus block writes. Three bytes is exactly one LED
            // in the controller's R,B,G wire order; single-byte color writes are unreliable.
            uint8_t data[3]{};
            uint8_t count = 0;
            while (count < 3 && i + count < ops.size() &&
                   isColorReg(ops[i + count].reg) && ops[i + count].reg == op.reg + count) {
                data[count] = ops[i + count].value;
                ++count;
            }
            writeOk = io.eneWriteBlock(t.id, op.reg, data, count);
            i += count;
        } else {
            writeOk = io.eneWrite(t.id, op.reg, op.value);
            ++i;
        }
        if (!writeOk) {
            char buf[128];
            std::snprintf(buf, sizeof buf, "ene: write reg 0x%04X failed on addr 0x%02X, win32 %lu",
                          op.reg, t.id.address, io.lastError());
            logLine(buf);
            ok = false;
            break;
        }
    }
    return ok;
}

bool EneRam::writeState(const LightState& s) {
    CtiIo io;
    if (!io.open()) {
        logLine("ene: CTIIO open failed, win32 " + std::to_string(io.lastError()) +
                " (memory control needs administrator)");
        return false;
    }
    if (!scanned_) {
        targets_ = scan(io);
        scanned_ = !targets_.empty();  // empty means unavailable now, not permanently absent
        for (const Target& t : targets_) {
            char line[160];
            std::snprintf(line, sizeof line, "ene: found ctl=%u addr=0x%02X firmware=%s leds=%d",
                          t.id.controller, t.id.address, t.profile.firmware.c_str(), t.profile.ledCount);
            logLine(line);
        }
    }
    if (targets_.empty()) {
        logLine("ene: no validated AUDA0-E6K5 controllers found at 0x71/0x73");
        return false;
    }
    bool ok = true;
    for (const Target& t : targets_)
        ok = writeOps(io, t, ene::scriptFor(t.profile, s, greenGainPct_.load(), cyanGreenGainPct_.load())) && ok;
    return ok;
}

bool EneRam::writeRelease(const LightState& s) {
    CtiIo io;
    if (!io.open()) {
        logLine("ene: CTIIO open failed during release, win32 " + std::to_string(io.lastError()));
        return false;
    }
    if (!scanned_) {
        targets_ = scan(io);
        scanned_ = !targets_.empty();
    }
    if (targets_.empty()) return false;
    bool ok = true;
    for (const Target& t : targets_)
        ok = writeOps(io, t, ene::releaseScript(t.profile, s, greenGainPct_.load(), cyanGreenGainPct_.load())) && ok;
    return ok;
}

void EneRam::workerMain() {
    for (;;) {
        LightState s;
        {
            std::unique_lock lk(mu_);
            cv_.wait(lk, [this] { return quit_ || pending_.has_value(); });
            if (quit_) return;
            s = *pending_;
            pending_.reset();
        }
        available_ = writeState(s);
    }
}

std::string EneRam::probe() {
    std::string out = "== DDR5 memory (ADATA/ENE over CTIIO) ==\n";
    CtiIo io;
    if (!io.open()) {
        out += "CTIIO open FAILED, win32 " + std::to_string(io.lastError()) +
               " (run elevated; close other RGB software)\n";
        return out;
    }
    const auto targets = scan(io);
    out += "validated targets found: " + std::to_string(targets.size()) + "\n";
    char line[256];
    for (const Target& t : targets) {
        std::snprintf(line, sizeof line, "  ctl=%u addr=0x%02X firmware=\"%s\" leds=%d\n",
                      t.id.controller, t.id.address, t.profile.firmware.c_str(), t.profile.ledCount);
        out += line;
        auto dumpBytes = [&](const char* label, uint16_t base, int count) {
            out += label;
            for (int i = 0; i < count; ++i) {
                uint8_t value = 0;
                char byteText[16];
                if (io.eneRead(t.id, (uint16_t)(base + i), value)) std::snprintf(byteText, sizeof byteText, " %02X", value);
                else std::snprintf(byteText, sizeof byteText, " ??");
                out += byteText;
            }
            out += "\n";
        };
        dumpBytes("  direct color first LEDs:", ene::kRegColorsDirectV2, 12);
        dumpBytes("  effect color first LEDs:", ene::kRegColorsEffectV2, 12);
        uint8_t direct = 0, mode = 0, speed = 0, direction = 0;
        io.eneRead(t.id, ene::kRegDirect, direct);
        io.eneRead(t.id, ene::kRegMode, mode);
        io.eneRead(t.id, ene::kRegSpeed, speed);
        io.eneRead(t.id, ene::kRegDirection, direction);
        std::snprintf(line, sizeof line, "  control direct=%02X mode=%02X speed=%02X direction=%02X\n",
                      direct, mode, speed, direction);
        out += line;
        auto dumpNonZero = [&](const char* label, uint16_t base, int count) {
            out += label;
            bool any = false;
            for (int i = 0; i < count; ++i) {
                uint8_t value = 0;
                if (!io.eneRead(t.id, (uint16_t)(base + i), value)) continue;
                if (!value) continue;
                char item[24];
                std::snprintf(item, sizeof item, " %02X:%02X", i, value);
                out += item;
                any = true;
            }
            if (!any) out += " (all zero/unreadable)";
            out += "\n";
        };
        dumpNonZero("  regs 8000-80FF nonzero[idx]:", 0x8000, 0x100);
        dumpNonZero("  regs 8100-81FF nonzero[idx]:", 0x8100, 0x100);
        dumpNonZero("  config 1C00-1C3F nonzero[idx]:", ene::kRegConfigTable, 0x40);
    }
    return out;
}

}  // namespace rl
