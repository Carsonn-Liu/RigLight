#include "win/ctiio.h"

namespace rl {

static constexpr uint32_t kIoctlReadSmbByte = 0x80502148;
static constexpr uint32_t kIoctlWriteSmbByte = 0x8050214C;
static constexpr uint32_t kIoctlWriteSmbWord = 0x80502154;
static constexpr uint32_t kIoctlWriteSmbBlock = 0x8050215C;

CtiIo::~CtiIo() { close(); }

bool CtiIo::open() {
    close();
    h_ = CreateFileW(L"\\\\.\\CTIIO", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                     FILE_ATTRIBUTE_NORMAL, nullptr);
    lastError_ = GetLastError();
    return h_ != INVALID_HANDLE_VALUE;
}

void CtiIo::close() {
    if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
    h_ = INVALID_HANDLE_VALUE;
}

std::array<uint8_t, 12> CtiIo::packet(uint8_t ctl, uint8_t addr, uint8_t command, uint64_t value) {
    std::array<uint8_t, 12> p{};
    p[0] = ctl;
    p[1] = addr;
    p[2] = command;
    for (int i = 0; i < 8; ++i) p[3 + i] = (uint8_t)((value >> (8 * i)) & 0xFF);
    return p;
}

bool CtiIo::ioctl(uint32_t code, const std::array<uint8_t, 12>& input, std::array<uint8_t, 8>* output) {
    DWORD returned = 0;
    const BOOL ok = DeviceIoControl(h_, code, const_cast<uint8_t*>(input.data()), (DWORD)input.size(),
                                    output ? output->data() : nullptr, output ? (DWORD)output->size() : 0,
                                    &returned, nullptr);
    lastError_ = GetLastError();
    return ok != 0;
}

bool CtiIo::readByte(uint8_t ctl, uint8_t addr, uint8_t command, uint8_t& value) {
    std::array<uint8_t, 8> out{};
    if (!ioctl(kIoctlReadSmbByte, packet(ctl, addr, command, 0), &out)) return false;
    value = out[0];
    return true;
}

bool CtiIo::writeByte(uint8_t ctl, uint8_t addr, uint8_t command, uint8_t value) {
    return ioctl(kIoctlWriteSmbByte, packet(ctl, addr, command, value), nullptr);
}

bool CtiIo::writeWord(uint8_t ctl, uint8_t addr, uint8_t command, uint16_t value) {
    return ioctl(kIoctlWriteSmbWord, packet(ctl, addr, command, value), nullptr);
}

bool CtiIo::writeBlock(uint8_t ctl, uint8_t addr, uint8_t command, const uint8_t* data, uint8_t count) {
    if (!data || count == 0 || count > 8) return false;
    std::array<uint8_t, 12> p{};
    p[0] = ctl;
    p[1] = addr;
    p[2] = command;
    // CTIIO block layout: ctl, addr, cmd, a user-memory pointer in the qword slot, count.
    // The official ENE wrapper passes its fourth argument through in this qword slot rather
    // than packing the block bytes inline.
    const uintptr_t ptr = reinterpret_cast<uintptr_t>(data);
    for (int i = 0; i < 8; ++i) p[3 + i] = (uint8_t)((ptr >> (8 * i)) & 0xFF);
    p[11] = count;
    return ioctl(kIoctlWriteSmbBlock, p, nullptr);
}

bool CtiIo::eneRead(ene::DeviceId dev, uint16_t reg, uint8_t& value) {
    // CTIIO serializes the register in the order ENE expects; no byte swap.
    if (!writeWord(dev.controller, dev.address, 0x00, reg)) return false;
    return readByte(dev.controller, dev.address, 0x81, value);
}

bool CtiIo::eneWrite(ene::DeviceId dev, uint16_t reg, uint8_t value) {
    if (!writeWord(dev.controller, dev.address, 0x00, reg)) return false;
    return writeByte(dev.controller, dev.address, 0x01, value);
}

bool CtiIo::eneWriteBlock(ene::DeviceId dev, uint16_t reg, const uint8_t* data, uint8_t count) {
    if (!writeWord(dev.controller, dev.address, 0x00, reg)) return false;
    return writeBlock(dev.controller, dev.address, 0x03, data, count);
}

}  // namespace rl
