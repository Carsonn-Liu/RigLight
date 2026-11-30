#pragma once
#include <string>
#include <vector>

#include "core/light_state.h"

namespace rl {

// Fans are on the motherboard's ARGB headers, so they share its controller's availability.
struct DeviceStatus {
    bool board = false, fans = false, ram = false, gpu = false;
};
struct DeviceItem {
    const char* label;
    bool ok;
};

std::string tooltipText(const LightState& s, bool mbOk, bool ramOk);  // UTF-8
std::string footerText(bool mbOk, bool ramOk);                         // UTF-8
std::string panelSubtitle(const LightState& s);                        // UTF-8
std::vector<DeviceItem> deviceItems(const DeviceStatus& d);            // panel chips, in order
}  // namespace rl