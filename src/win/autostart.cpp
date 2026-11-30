#include "win/autostart.h"

#include <windows.h>

#include <string>
#include <vector>

namespace rl {

static const wchar_t* kTaskName = L"RigLight";

static bool runSchtasks(const std::wstring& args) {
    std::wstring command = L"schtasks.exe " + args;
    std::vector<wchar_t> mutableCommand(command.begin(), command.end());
    mutableCommand.push_back(0);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    const BOOL created = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, FALSE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (!created) return false;
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exitCode == 0;
}

static std::wstring taskAccount() {
    wchar_t user[256];
    wchar_t computer[256];
    DWORD userLen = 256, computerLen = 256;
    if (!GetUserNameW(user, &userLen)) return L"";
    if (!GetComputerNameW(computer, &computerLen)) return user;
    return std::wstring(computer) + L"\\" + user;
}

bool autostartEnabled() {
    return runSchtasks(std::wstring(L"/query /tn ") + kTaskName);
}

bool setAutostart(bool on) {
    if (!on) return runSchtasks(std::wstring(L"/delete /tn ") + kTaskName + L" /f");

    wchar_t exe[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (n == 0 || n == MAX_PATH) return false;

    // Encode the task action as one schtasks argument whose content is itself a quoted path.
    const std::wstring action = LR"xx(\")xx" + std::wstring(exe, n) + LR"xx(\")xx";
    const std::wstring account = taskAccount();
    std::wstring args = std::wstring(L"/create /tn ") + kTaskName + L" /tr \"" + action +
                        L"\" /sc onlogon /rl HIGHEST /it /f";
    if (!account.empty()) args += L" /ru \"" + account + L"\"";
    return runSchtasks(args);
}

}  // namespace rl
