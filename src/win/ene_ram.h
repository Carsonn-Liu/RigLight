#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/ene_dram.h"
#include "core/light_state.h"
#include "win/ctiio.h"

namespace rl {

// ADATA/ENE DDR5 memory. Hardware holds static/off/breathing/rainbow after one write, so apply()
// only queues the newest state; the worker serializes the slow SMBus writes away from the UI.
class EneRam {
public:
    EneRam() = default;
    ~EneRam();
    EneRam(const EneRam&) = delete;
    EneRam& operator=(const EneRam&) = delete;

    void start();
    void apply(const LightState& s);
    void setColorCalibration(int greenGainPct, int cyanGreenGainPct) {
        greenGainPct_.store(greenGainPct);
        cyanGreenGainPct_.store(cyanGreenGainPct);
    }
    void shutdown();
    bool available() const { return available_.load(); }
    static std::string probe();

private:
    struct Target {
        ene::DeviceId id;
        ene::Profile profile;
    };

    void workerMain();
    bool writeState(const LightState& s);
    bool writeRelease(const LightState& s);
    static bool writeOps(CtiIo& io, const Target& target, const std::vector<ene::WriteOp>& ops);
    static bool isEne(CtiIo& io, ene::DeviceId id);
    static bool readProfile(CtiIo& io, ene::DeviceId id, ene::Profile& profile);
    static std::vector<Target> scan(CtiIo& io);

    std::mutex mu_;
    std::condition_variable cv_;
    std::optional<LightState> pending_;
    std::optional<LightState> lastState_;
    bool quit_ = false;
    bool releaseWritten_ = false;
    std::thread worker_;
    std::atomic<bool> available_{false};
    std::atomic<int> greenGainPct_{100};
    std::atomic<int> cyanGreenGainPct_{100};
    bool scanned_ = false;  // worker thread only
    std::vector<Target> targets_;
};

}  // namespace rl
