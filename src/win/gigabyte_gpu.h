#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "core/light_state.h"

namespace rl {

class GigabyteGpuDevice {
public:
    bool apply(const LightState& s);
    bool available() const { return available_; }
    void shutdown() {}
    static std::string probe();

private:
    bool ensureReady();
    bool writePacket(const std::array<uint8_t, 8>& packet);

    void* gpu_ = nullptr;
    bool tried_ = false;
    bool available_ = false;
};

}  // namespace rl
