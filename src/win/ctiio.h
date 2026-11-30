#pragma once
#include <windows.h>

#include <array>
#include <cstdint>

#include "core/ene_dram.h"

namespace rl {

// Thin wrapper for the CTIIO SMBus IOCTL interface already installed on the target PC.
class CtiIo {
public:
    CtiIo() = default;
    ~CtiIo();
    CtiIo(const CtiIo&) = delete;
    CtiIo& operator=(const CtiIo&) = delete;

    bool open();
    void close();
    bool isOpen() const { return h_ != INVALID_HANDLE_VALUE; }
    bool readByte(uint8_t ctl, uint8_t addr, uint8_t command, uint8_t& value);
    bool writeByte(uint8_t ctl, uint8_t addr, uint8_t command, uint8_t value);
    bool writeWord(uint8_t ctl, uint8_t addr, uint8_t command, uint16_t value);
    bool writeBlock(uint8_t ctl, uint8_t addr, uint8_t command, const uint8_t* data, uint8_t count);
    bool eneRead(ene::DeviceId dev, uint16_t reg, uint8_t& value);
    bool eneWrite(ene::DeviceId dev, uint16_t reg, uint8_t value);
    bool eneWriteBlock(ene::DeviceId dev, uint16_t reg, const uint8_t* data, uint8_t count);
    unsigned long lastError() const { return lastError_; }

private:
    bool ioctl(uint32_t code, const std::array<uint8_t, 12>& input, std::array<uint8_t, 8>* output);
    static std::array<uint8_t, 12> packet(uint8_t ctl, uint8_t addr, uint8_t command, uint64_t value);

    HANDLE h_ = INVALID_HANDLE_VALUE;
    unsigned long lastError_ = 0;
};

}  // namespace rl
