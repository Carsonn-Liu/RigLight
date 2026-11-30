#include <windows.h>
#include <shellapi.h>

#include <string>

#include "core/settings.h"
#include "win/app.h"
#include "win/autostart.h"
#include "win/files.h"
#include "win/ene_ram.h"
#include "win/fusion2_device.h"
#include "win/gigabyte_gpu.h"
#include "win/log.h"
#include "win/messages.h"
#include "win/sdk_loader.h"
#include "win/text.h"

using namespace rl;

static int runProbe(const std::wstring& outPath) {
    const std::string text = Fusion2Device::probe() + "\n" + EneRam::probe() + "\n" +
                             GigabyteGpuDevice::probe() + "\n" + corsairProbe();
    return writeTextFileAtomic(outPath, text) ? 0 : 1;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring probePath, setSpec;
    bool probe = false, haveSet = false, install = false, snapshot = false, snapPicker = false, snapLight = false;
    std::wstring snapPath;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--install") {
            install = true;
        } else if (a == L"--snapshot" && i + 1 < argc) {  // dev aid: render the panel to a PNG
            snapshot = true;
            snapPath = argv[++i];
        } else if (snapshot && a == L"picker") {
            snapPicker = true;
        } else if (snapshot && a == L"light") {
            snapLight = true;
        } else if (a == L"--probe") {
            probe = true;
            if (i + 1 < argc) probePath = argv[++i];
        } else if (a == L"--set" && i + 1 < argc) {
            haveSet = true;
            setSpec = argv[++i];
        }
    }
    LocalFree(argv);
    if (install) return setAutostart(true) ? 0 : 1;
    if (snapshot) {
        const std::string text = readTextFile(settingsPath()).value_or("");
        PanelModel m;
        m.state = parseSettings(text);
        m.boardGain = parseBoardGain(text);
        m.favorites = parseFavorites(text);
        m.devices = DeviceStatus{true, true, true, false};
        return Panel::snapshot(snapPath, m, snapPicker, snapLight) ? 0 : 1;
    }
    if (probe) return runProbe(probePath.empty() ? exeDir() + L"riglight-probe.txt" : probePath);

    const std::wstring path = settingsPath();
    ReadStatus status = ReadStatus::Ok;
    auto text = readTextFile(path, &status);
    for (int i = 0; i < 10 && status == ReadStatus::Error; ++i) {  // sync/AV locks are brief
        Sleep(200);
        text = readTextFile(path, &status);
    }
    const bool firstRun = status == ReadStatus::NotFound;
    const bool readable = status != ReadStatus::Error;  // locked/unreadable: never overwrite it
    LightState state = text ? parseSettings(*text) : LightState{};
    if (haveSet) {
        const auto s = parseStateSpec(narrow(setSpec), state);
        if (!s) return 2;
        state = *s;
    }
    if (readable && (haveSet || firstRun))
        writeTextFileAtomic(path, serializeSettings(state, parseRamLeadMs(text.value_or("")),
                                                    parseMemGreenGain(text.value_or("")),
                                                    parseMemCyanGreenGain(text.value_or("")),
                                                    parseBoardGain(text.value_or("")),
                                                    parseFavorites(text.value_or(""))));

    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\RigLight.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND w = FindWindowW(kHiddenClass, nullptr))
            PostMessageW(w, haveSet ? WM_APP_RELOAD : WM_APP_SHOW_PANEL, 0, 0);
        CloseHandle(mutex);
        return 0;
    }
    if (firstRun) setAutostart(true);
    logReset();
    App app(inst);
    const int rc = app.run(state);
    CloseHandle(mutex);
    return rc;
}
