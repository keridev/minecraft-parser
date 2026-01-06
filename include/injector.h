#pragma once

#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <string>
#include <vector>

#pragma comment(lib, "psapi.lib")

namespace Injector {
    DWORD GetProcessIdByName(const std::wstring& processName);
    DWORD GetProcessIdByWindow(const std::wstring& windowTitle);
    bool InjectDLL(DWORD processId, const std::wstring& dllPath);
    bool IsProcess64Bit(HANDLE hProcess);
    bool EnableDebugPrivilege();
    std::vector<std::pair<DWORD, std::wstring>> ListJavaProcesses();
}
