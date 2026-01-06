#include "injector.h"
#include <iostream>
#include <string>
#include <filesystem>
#include <sstream>

namespace Color {
    const char* Reset = "\033[0m";
    const char* Red = "\033[91m";
    const char* Green = "\033[92m";
    const char* Yellow = "\033[93m";
    const char* Blue = "\033[94m";
    const char* Cyan = "\033[96m";
    const char* Bold = "\033[1m";
}

void EnableVirtualTerminal() {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(hOut, dwMode);
}

void PrintBanner() {
    std::cout << Color::Cyan << R"(
  __  __  ____   ____
 |  \/  |/ ___| |  _ \ __ _ _ __ ___  ___ _ __ 
 | |\/| | |     | |_) / _` | '__/ __|/ _ \ '__|
 | |  | | |___  |  __/ (_| | |  \__ \  __/ |   
 |_|  |_|\____| |_|   \__,_|_|  |___/\___|_|   
)" << Color::Reset;
    std::cout << Color::Bold << "    MC Parser v1.2" << Color::Reset << std::endl;
    std::cout << "    Target: Minecraft 1.8.9 / obfuscated clients" << std::endl;
    std::cout << std::endl;
}

void PrintUsage(const char* exeName) {
    std::cout << Color::Bold << "Usage: " << Color::Reset << exeName << " [options]" << std::endl;
    std::cout << "       (No arguments to enter interactive mode)" << std::endl;
    std::cout << std::endl;
    std::cout << Color::Bold << "Options:" << Color::Reset << std::endl;
    std::cout << "  -l, --list          List all Java processes" << std::endl;
    std::cout << "  -m, --minecraft     " << Color::Green << "Auto-detect" << Color::Reset << " and inject into Minecraft" << std::endl;
    std::cout << "  -p, --pid <PID>     Target process ID" << std::endl;
    std::cout << "  -n, --name <name>   Target process name (e.g., javaw.exe)" << std::endl;
    std::cout << "  -d, --dll <path>    Path to DLL to inject (default: mapper.dll)" << std::endl;
    std::cout << "  -h, --help          Show this help message" << std::endl;
}

bool IsMinecraftProcess(DWORD pid) {
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (hProcess == NULL) return false;
    
    HMODULE hMods[1024];
    DWORD cbNeeded;
    bool hasJvm = false;
    bool hasLwjgl = false;
    
    if (EnumProcessModules(hProcess, hMods, sizeof(hMods), &cbNeeded)) {
        for (unsigned int i = 0; i < (cbNeeded / sizeof(HMODULE)); i++) {
            wchar_t szModName[MAX_PATH];
            if (GetModuleBaseNameW(hProcess, hMods[i], szModName, sizeof(szModName) / sizeof(wchar_t))) {
                std::wstring modName(szModName);
                if (modName.find(L"jvm.dll") != std::wstring::npos) hasJvm = true;
                if (modName.find(L"lwjgl") != std::wstring::npos) hasLwjgl = true;
            }
        }
    }
    
    CloseHandle(hProcess);
    return hasJvm && hasLwjgl;
}

DWORD FindMinecraftProcess() {
    auto javaProcesses = Injector::ListJavaProcesses();
    
    for (const auto& [pid, name] : javaProcesses) {
        if (IsMinecraftProcess(pid)) {
            return pid;
        }
    }
    
    for (const auto& [pid, name] : javaProcesses) {
        if (name.find(L"javaw") != std::wstring::npos) {
            return pid;
        }
    }
    
    return 0;
}

std::wstring GetDefaultDllPath() {
    wchar_t buffer[MAX_PATH];
    GetModuleFileNameW(NULL, buffer, MAX_PATH);
    std::filesystem::path exePath(buffer);
    return exePath.parent_path() / L"mapper.dll";
}

std::wstring ResolveDllPath(std::wstring path) {
    if (path.empty()) {
        path = GetDefaultDllPath();
        std::wcout << L"[*] Using default DLL: " << path << std::endl;
    }
    if (!std::filesystem::path(path).is_absolute()) {
        wchar_t buffer[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, buffer);
        path = std::wstring(buffer) + L"\\" + path;
    }
    return path;
}

bool PerformInjection(DWORD pid, std::wstring dllPath) {
    if (pid == 0) {
        std::cout << Color::Red << "[!] Invalid PID." << Color::Reset << std::endl;
        return false;
    }
    
    dllPath = ResolveDllPath(dllPath);

    std::cout << "\n[*] Starting injection..." << std::endl;
    
    if (Injector::InjectDLL(pid, dllPath)) {
        std::cout << std::endl;
        std::cout << Color::Green << Color::Bold << "[+] SUCCESS! DLL injected into target process." << Color::Reset << std::endl;
        std::cout << Color::Cyan << "[*] Check the mapper console window for output." << Color::Reset << std::endl;
        std::cout << "[*] Output files will be in: " << std::filesystem::current_path() << std::endl; // Use current path
        return true;
    } else {
        std::cout << std::endl;
        std::cout << Color::Red << Color::Bold << "[!] FAILED to inject DLL." << Color::Reset << std::endl;
        std::cout << "[?] Make sure you're running as Administrator." << std::endl;
        return false;
    }
}

void ListProcesses() {
    std::cout << "\n[*] Scanning for Java processes..." << std::endl;
    auto processes = Injector::ListJavaProcesses();
    
    if (processes.empty()) {
        std::cout << Color::Yellow << "[!] No Java processes found" << Color::Reset << std::endl;
        return;
    }

    std::cout << std::endl;
    std::cout << Color::Bold << "  PID\t\tProcess Name\t\tMinecraft?" << Color::Reset << std::endl;
    std::cout << "  ----\t\t------------\t\t----------" << std::endl;
    for (const auto& [pid, name] : processes) {
        bool isMinecraft = IsMinecraftProcess(pid);
        std::wcout << L"  " << pid << L"\t\t" << name;
        if (isMinecraft) {
            std::cout << "\t\t" << Color::Green << "Yes" << Color::Reset;
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;
}

void InteractiveLoop() {
    std::cout << "[*] Interactive Mode Started. Type 'help' for commands." << std::endl;
    std::string line;
    while (true) {
        std::cout << Color::Bold << "MC Parser> " << Color::Reset;
        if (!std::getline(std::cin, line)) break;
        
        std::stringstream ss(line);
        std::string cmd;
        ss >> cmd;
        
        if (cmd == "exit" || cmd == "quit") {
            break;
        }
        else if (cmd == "help") {
            std::cout << "Available commands:" << std::endl;
            std::cout << "  list              - List Java processes" << std::endl;
            std::cout << "  auto              - Auto-inject into Minecraft" << std::endl;
            std::cout << "  inject <pid> [dll]- Inject into PID (optional DLL path)" << std::endl;
            std::cout << "  cls               - Clear screen" << std::endl;
            std::cout << "  exit              - Exit program" << std::endl;
        }
        else if (cmd == "list") {
            ListProcesses();
        }
        else if (cmd == "auto") {
            std::cout << "[*] Auto-detecting Minecraft process..." << std::endl;
            DWORD pid = FindMinecraftProcess();
            if (pid == 0) {
                 std::cout << Color::Red << "[!] No Minecraft process found." << Color::Reset << std::endl;
            } else {
                 std::cout << Color::Green << "[+] Found Minecraft process with PID: " << pid << Color::Reset << std::endl;
                 PerformInjection(pid, L"");
            }
        }
        else if (cmd == "inject") {
            DWORD pid = 0;
            if (!(ss >> pid)) {
                std::cout << "Usage: inject <pid> [dll_path]" << std::endl;
                continue;
            }
            std::string dllStr;
            std::wstring dllPath;
            if (ss >> dllStr) {
                 dllPath = std::wstring(dllStr.begin(), dllStr.end());
            }
            PerformInjection(pid, dllPath);
        }
        else if (cmd == "cls") {
            system("cls");
        }
        else if (!cmd.empty()) {
            std::cout << "Unknown command: " << cmd << std::endl;
        }
    }
}

int wmain(int argc, wchar_t* argv[]) {
    EnableVirtualTerminal();
    PrintBanner();

    if (argc < 2) {
        InteractiveLoop();
        return 0;
    }

    std::wstring dllPath;
    DWORD targetPid = 0;
    std::wstring targetName;
    bool listProcesses = false;
    bool autoMinecraft = false;

    for (int i = 1; i < argc; i++) {
        std::wstring arg(argv[i]);
        
        if (arg == L"-l" || arg == L"--list") {
            listProcesses = true;
        }
        else if (arg == L"-m" || arg == L"--minecraft") {
            autoMinecraft = true;
        }
        else if ((arg == L"-p" || arg == L"--pid") && i + 1 < argc) {
            targetPid = _wtoi(argv[++i]);
        }
        else if ((arg == L"-n" || arg == L"--name") && i + 1 < argc) {
            targetName = argv[++i];
        }
        else if ((arg == L"-d" || arg == L"--dll") && i + 1 < argc) {
            dllPath = argv[++i];
        }
        else if (arg == L"-h" || arg == L"--help") {
            PrintUsage("mc_injector.exe");
            return 0;
        }
    }

    if (!Injector::EnableDebugPrivilege()) {
        std::cout << Color::Yellow << "[!] Warning: Could not enable debug privilege. Run as Administrator for best results." << Color::Reset << std::endl;
    }

    if (listProcesses) {
        ListProcesses();
        return 0;
    }

    if (autoMinecraft) {
        std::cout << "[*] Auto-detecting Minecraft process..." << std::endl;
        targetPid = FindMinecraftProcess();
        if (targetPid == 0) {
            std::cout << Color::Red << "[!] No Minecraft process found. Make sure the game is running!" << Color::Reset << std::endl;
            return 1;
        }
        std::cout << Color::Green << "[+] Found Minecraft process with PID: " << targetPid << Color::Reset << std::endl;
    }

    if (targetPid == 0 && !targetName.empty()) {
        targetPid = Injector::GetProcessIdByName(targetName);
        if (targetPid == 0) {
            std::wcerr << Color::Red << L"[!] Process not found: " << targetName << Color::Reset << std::endl;
            return 1;
        }
        std::wcout << Color::Green << L"[+] Found process " << targetName << L" with PID: " << targetPid << Color::Reset << std::endl;
    }

    if (targetPid == 0) {
        std::cout << Color::Red << "[!] No target PID specified. Use -p, -n, or -m option." << Color::Reset << std::endl;
        return 1;
    }

    if (!PerformInjection(targetPid, dllPath)) {
        return 1;
    }
    
    return 0;
}

