#include "injector.h"
#include <iostream>

namespace Injector {

    bool EnableDebugPrivilege() {
        HANDLE hToken;
        TOKEN_PRIVILEGES tp;
        LUID luid;

        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
            std::cerr << "[!] Failed to open process token. Error: " << GetLastError() << std::endl;
            return false;
        }

        if (!LookupPrivilegeValue(NULL, SE_DEBUG_NAME, &luid)) {
            std::cerr << "[!] Failed to lookup privilege value. Error: " << GetLastError() << std::endl;
            CloseHandle(hToken);
            return false;
        }

        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

        if (!AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(TOKEN_PRIVILEGES), NULL, NULL)) {
            std::cerr << "[!] Failed to adjust token privileges. Error: " << GetLastError() << std::endl;
            CloseHandle(hToken);
            return false;
        }

        if (GetLastError() == ERROR_NOT_ALL_ASSIGNED) {
            std::cerr << "[!] Debug privilege not assigned. Run as Administrator!" << std::endl;
            CloseHandle(hToken);
            return false;
        }

        CloseHandle(hToken);
        std::cout << "[+] Debug privilege enabled successfully" << std::endl;
        return true;
    }

    DWORD GetProcessIdByName(const std::wstring& processName) {
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE) {
            return 0;
        }

        PROCESSENTRY32W pe32;
        pe32.dwSize = sizeof(PROCESSENTRY32W);

        if (!Process32FirstW(hSnapshot, &pe32)) {
            CloseHandle(hSnapshot);
            return 0;
        }

        do {
            if (_wcsicmp(pe32.szExeFile, processName.c_str()) == 0) {
                CloseHandle(hSnapshot);
                return pe32.th32ProcessID;
            }
        } while (Process32NextW(hSnapshot, &pe32));

        CloseHandle(hSnapshot);
        return 0;
    }

    DWORD GetProcessIdByWindow(const std::wstring& windowTitle) {
        HWND hwnd = FindWindowW(NULL, windowTitle.c_str());
        if (hwnd == NULL) {
            return 0;
        }

        DWORD processId;
        GetWindowThreadProcessId(hwnd, &processId);
        return processId;
    }

    std::vector<std::pair<DWORD, std::wstring>> ListJavaProcesses() {
        std::vector<std::pair<DWORD, std::wstring>> javaProcesses;
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        
        if (hSnapshot == INVALID_HANDLE_VALUE) {
            return javaProcesses;
        }

        PROCESSENTRY32W pe32;
        pe32.dwSize = sizeof(PROCESSENTRY32W);

        if (!Process32FirstW(hSnapshot, &pe32)) {
            CloseHandle(hSnapshot);
            return javaProcesses;
        }

        do {
            std::wstring exeName(pe32.szExeFile);
            if (exeName.find(L"java") != std::wstring::npos || 
                exeName.find(L"Java") != std::wstring::npos) {
                javaProcesses.push_back({pe32.th32ProcessID, exeName});
            }
        } while (Process32NextW(hSnapshot, &pe32));

        CloseHandle(hSnapshot);
        return javaProcesses;
    }

    bool IsProcess64Bit(HANDLE hProcess) {
        BOOL isWow64 = FALSE;
        
        typedef BOOL(WINAPI* LPFN_ISWOW64PROCESS)(HANDLE, PBOOL);
        LPFN_ISWOW64PROCESS fnIsWow64Process = (LPFN_ISWOW64PROCESS)GetProcAddress(
            GetModuleHandleW(L"kernel32"), "IsWow64Process");

        if (fnIsWow64Process != NULL) {
            if (!fnIsWow64Process(hProcess, &isWow64)) {
                return false;
            }
        }

        return !isWow64;
    }

    bool InjectDLL(DWORD processId, const std::wstring& dllPath) {
        std::wcout << L"[*] Attempting to inject into PID: " << processId << std::endl;
        std::wcout << L"[*] DLL Path: " << dllPath << std::endl;

        HANDLE hProcess = OpenProcess(
            PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | 
            PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
            FALSE, processId);

        if (hProcess == NULL) {
            std::cerr << "[!] Failed to open process. Error: " << GetLastError() << std::endl;
            return false;
        }

        std::cout << "[+] Process opened successfully" << std::endl;

        bool targetIs64Bit = IsProcess64Bit(hProcess);
        #ifdef _WIN64
        bool injectorIs64Bit = true;
        #else
        bool injectorIs64Bit = false;
        #endif

        if (targetIs64Bit != injectorIs64Bit) {
            std::cerr << "[!] Architecture mismatch! Target is " 
                      << (targetIs64Bit ? "64-bit" : "32-bit") 
                      << ", injector is " 
                      << (injectorIs64Bit ? "64-bit" : "32-bit") << std::endl;
            CloseHandle(hProcess);
            return false;
        }

        DWORD fileAttr = GetFileAttributesW(dllPath.c_str());
        if (fileAttr == INVALID_FILE_ATTRIBUTES) {
            std::wcerr << L"[!] DLL file not found: " << dllPath << std::endl;
            CloseHandle(hProcess);
            return false;
        }

        size_t dllPathSize = (dllPath.length() + 1) * sizeof(wchar_t);

        LPVOID pRemoteMemory = VirtualAllocEx(hProcess, NULL, dllPathSize, 
            MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

        if (pRemoteMemory == NULL) {
            std::cerr << "[!] Failed to allocate memory in target process. Error: " << GetLastError() << std::endl;
            CloseHandle(hProcess);
            return false;
        }

        std::cout << "[+] Memory allocated at: 0x" << std::hex << pRemoteMemory << std::dec << std::endl;

        if (!WriteProcessMemory(hProcess, pRemoteMemory, dllPath.c_str(), dllPathSize, NULL)) {
            std::cerr << "[!] Failed to write to process memory. Error: " << GetLastError() << std::endl;
            VirtualFreeEx(hProcess, pRemoteMemory, 0, MEM_RELEASE);
            CloseHandle(hProcess);
            return false;
        }

        std::cout << "[+] DLL path written to target process" << std::endl;

        HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
        FARPROC pLoadLibraryW = GetProcAddress(hKernel32, "LoadLibraryW");

        if (pLoadLibraryW == NULL) {
            std::cerr << "[!] Failed to get LoadLibraryW address. Error: " << GetLastError() << std::endl;
            VirtualFreeEx(hProcess, pRemoteMemory, 0, MEM_RELEASE);
            CloseHandle(hProcess);
            return false;
        }

        std::cout << "[+] LoadLibraryW address: 0x" << std::hex << pLoadLibraryW << std::dec << std::endl;

        HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, 
            (LPTHREAD_START_ROUTINE)pLoadLibraryW, pRemoteMemory, 0, NULL);

        if (hThread == NULL) {
            std::cerr << "[!] Failed to create remote thread. Error: " << GetLastError() << std::endl;
            VirtualFreeEx(hProcess, pRemoteMemory, 0, MEM_RELEASE);
            CloseHandle(hProcess);
            return false;
        }

        std::cout << "[+] Remote thread created successfully" << std::endl;

        WaitForSingleObject(hThread, INFINITE);

        DWORD exitCode;
        GetExitCodeThread(hThread, &exitCode);

        if (exitCode == 0) {
            std::cerr << "[!] DLL injection failed - LoadLibraryW returned NULL" << std::endl;
            CloseHandle(hThread);
            VirtualFreeEx(hProcess, pRemoteMemory, 0, MEM_RELEASE);
            CloseHandle(hProcess);
            return false;
        }

        std::cout << "[+] DLL loaded at module base: 0x" << std::hex << exitCode << std::dec << std::endl;

        CloseHandle(hThread);
        VirtualFreeEx(hProcess, pRemoteMemory, 0, MEM_RELEASE);
        CloseHandle(hProcess);

        std::cout << "[+] Injection successful!" << std::endl;
        return true;
    }
}