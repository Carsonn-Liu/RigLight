#include "win/light_controller.h"

#include <chrono>

#include "core/effects.h"
#include "win/log.h"

namespace rl {

LightController::LightController(HWND hwnd) : ram_(hwnd) {}

LightController::~LightController() { shutdown(); }

void LightController::restartClock(const LightState& s) {
    {
        std::lock_guard lk(animMu_);
        clock_.restart(s, GetTickCount64());
    }
    cv_.notify_all();
}

LightState LightController::board(const LightState& s) const { return withBrightnessGain(s, boardGain_.load()); }

void LightController::setBoardGain(int pct) {
    if (boardGain_.exchange(pct) == pct || !anim_.joinable()) return;
    const LightState s = currentState();
    std::lock_guard lk(devMu_);
    mb_.apply(board(s));
    gpu_.apply(board(s));
}

LightState LightController::currentState() {
    std::lock_guard lk(animMu_);
    return clock_.state();
}

void LightController::start(const LightState& s) {
    restartClock(s);
    {
        std::lock_guard lk(devMu_);
        mb_.apply(board(s));  // reinit happens inside on first use
        ene_.start();
        ene_.apply(s);
        gpu_.apply(board(s));
    }
    anim_ = std::thread([this] { animLoop(); });
}

void LightController::apply(const LightState& s) {
    restartClock(s);  // first: any in-flight frame of the old state is now stale
    std::lock_guard lk(devMu_);
    mb_.apply(board(s));
    ene_.apply(s);
    gpu_.apply(board(s));
}

void LightController::setRamLeadMs(int ms) {
    std::lock_guard lk(animMu_);
    leadMs_ = ms;
}

void LightController::setMemColorCalibration(int greenGainPct, int cyanGreenGainPct) {
    std::lock_guard lk(devMu_);
    ene_.setColorCalibration(greenGainPct, cyanGreenGainPct);
    // Before start() the clock still holds the default state; queueing it would flash it.
    if (anim_.joinable()) ene_.apply(currentState());
}

void LightController::animLoop() {
    std::unique_lock lk(animMu_);
    while (!quit_) {
        if (!isAnimated(clock_.state())) {
            cv_.wait(lk);
            continue;
        }
        const AnimClock::Frame f = clock_.snapshot(GetTickCount64());
        const uint32_t lead = (uint32_t)leadMs_;
        lk.unlock();  // device writes happen without animMu_ so apply() never waits on them
        {
            std::lock_guard dlk(devMu_);
            bool current;
            {
                std::lock_guard alk(animMu_);
                current = clock_.isCurrent(f.generation) && !quit_;
            }
            if (current) {
                mb_.writeFrame(ramColorAt(withBrightnessGain(f.state, boardGain_.load()), f.tMs));
                ram_.writeFrame(f.state, f.tMs + lead);
            }
        }
        lk.lock();
        cv_.wait_for(lk, std::chrono::milliseconds(timing::kFrameMs));
    }
}

void LightController::onResume() {
    const LightState s = currentState();
    restartClock(s);
    std::lock_guard lk(devMu_);
    mb_.reinit();  // the controller may have reset to its firmware default
    mb_.apply(board(s));
    ene_.apply(s);
    gpu_.apply(board(s));
    ram_.onResume();
}

void LightController::onDeviceArrival(const wchar_t* path) {
    if (!Fusion2Device::matchesPath(path)) return;  // other HID devices must not blink the lights
    const LightState s = currentState();
    std::lock_guard lk(devMu_);
    mb_.reinit();
    mb_.apply(board(s));
}

void LightController::onDeviceRemoval(const wchar_t* path) {
    if (!Fusion2Device::matchesPath(path)) return;
    std::lock_guard lk(devMu_);
    mb_.close();
}

void LightController::onRetryTimer() {
    const LightState s = currentState();
    std::lock_guard lk(devMu_);
    if (!mb_.available() && mb_.supportedBoard()) mb_.apply(board(s));
    if (!gpu_.available()) gpu_.apply(board(s));
    if (ram_.needsRetry()) ram_.onRetryTimer();
}

void LightController::shutdown(bool systemPowerOff) {
    if (shutdownDone_) return;
    shutdownDone_ = true;
    const LightState handoff = currentState();
    {
        std::lock_guard lk(animMu_);
        quit_ = true;
    }
    cv_.notify_all();
    if (anim_.joinable()) anim_.join();  // joined before the RAM releases control
    std::lock_guard lk(devMu_);
    if (systemPowerOff) {
        const bool ok = mb_.powerOff(board(handoff));
        logLine(std::string("shutdown: session ending, ARGB headers off ") + (ok ? "ok" : "FAILED"));
    } else {
        mb_.releaseControl(board(handoff));
    }
    ram_.shutdown();
    ene_.shutdown();
}

bool LightController::gpuAvailable() const {
    std::lock_guard lk(devMu_);
    return gpu_.available();
}

bool LightController::motherboardAvailable() const {
    std::lock_guard lk(devMu_);
    return mb_.available();
}

}  // namespace rl
