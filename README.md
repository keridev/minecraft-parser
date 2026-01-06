
# MC Parser

> **A professional-grade JVM analysis and injection tool tailored for Minecraft.**  
> *Lightweight. Interactive. Robust.*

<div align="center">

[![Language](https://img.shields.io/badge/Language-C++17-00599C?style=for-the-badge&logo=c%2B%2B)](https://en.cppreference.com/)
[![Platform](https://img.shields.io/badge/Platform-Windows_x64-0078D6?style=for-the-badge&logo=windows)](https://www.microsoft.com/)
[![License](https://img.shields.io/badge/License-MIT-green?style=for-the-badge)](./LICENSE)

</div>

---

**MC Parser** is a specialized diagnostic utility designed to bridge the gap between native execution and the Java Virtual Machine. Originally built for **Minecraft 1.8.9**, it bypasses standard attachment restrictions (like `-XX:+DisableAttachMechanism`) to provide deep insight into the runtime environment.

Whether you are debugging, analyzing obfuscation, or mapping internal structures, MC Parser provides a clean, **interactive shell** to get the job done efficiently.

## ✨ Key Features

- **⚡ Interactive Shell**: A built-in REPL for seamless process exploration and command execution.
- **🔓 JVM Attach Bypass**: Low-level native injection that overcomes standard JVM limitations.
- **🔍 Deep Reflection**: Utilizes JVMTI, ClassLoader reflection, and heuristic probing to map classes, fields, and methods.
- **🛠️ Zero Config**: Auto-detects Minecraft processes and handles architecture checks automatically.

## 🚀 Quick Start

1.  **Launch** `mc_injector.exe` as **Administrator**.
2.  The interactive shell will start automatically.
3.  Type `auto` to find and inject into Minecraft.

```powershell
  __  __  ____   ____
 |  \/  |/ ___| |  _ \ __ _ _ __ ___  ___ _ __
 | |\/| | |     | |_) / _` | '__/ __|/ _ \ '__|
 | |  | | |___  |  __/ (_| | |  \__ \  __/ |
 |_|  |_|\____| |_|   \__,_|_|  |___/\___|_|

    MC Parser v1.2
    Target: Minecraft 1.8.9 / obfuscated clients

[*] Interactive Mode Started. Type 'help' for commands.
MC Parser> auto
[*] Auto-detecting Minecraft process...
[+] Found Minecraft process with PID: 12432
[*] Starting injection...
[+] SUCCESS! DLL injected into target process.
[*] Check the mapper console window for output.
```

## 🎮 Commands

The tool operates via a intuitive command-line interface:

| Command | Description |
| :--- | :--- |
| `list` | Lists all active Java processes detected on the system. |
| `auto` | Automatically finds a running Minecraft instance and attempts injection. |
| `inject <PID>` | Manually inject the mapper into a specific Process ID. |
| `help` | Displays the help menu with available commands. |
| `cls` | Clears the terminal screen. |
| `exit` | Closes the application. |

## 🛠️ Build & Installation

### Prerequisites
*   Windows 10/11 (x64)
*   Visual Studio 2019/2022 (C++ Desktop Development)
*   CMake 3.16+

### One-Click Build
Simply run the provided build script in the project root:
```powershell
.\build.bat
```
Artifacts (`mc_injector.exe`, `mapper.dll`) will be available in the `bin/` directory.

## ⚙️ How It Works

**MC Parser** employs a sophisticated two-stage architecture:
1.  **Injector**: Uses `CreateRemoteThread` to load the `mapper.dll` payload into the target address space.
2.  **Mapper DLL**: Accesses the `JNI_GetCreatedJavaVMs` export to attach to the JVM, then iterates available classes using internal vectors and JVMTI capabilities. The results are serialized to `class_mappings.txt`.

---

<p align="center">
  <sub>Designed for educational and research purposes.</sub>
</p>
