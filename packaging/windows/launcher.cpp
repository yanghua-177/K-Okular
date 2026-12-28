// SPDX-License-Identifier: GPL-2.0-or-later
#include <windows.h>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int)
{
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) {
        return 1;
    }
    path.resize(length);
    path.resize(path.find_last_of(L'\\') + 1);
    path += L"bin\\okular.exe";

    // Keep the caller's working directory for relative PDF paths.
    std::wstring command = L"\"" + path + L"\" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child)) {
        MessageBoxW(nullptr, L"Cannot start bin\\okular.exe. Please extract the complete ZIP archive.", L"K-Okular", MB_ICONERROR);
        return 1;
    }
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return 0;
}
