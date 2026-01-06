@echo off
echo ========================================
echo   Minecraft Injector Build Script
echo ========================================
echo.

:: Check for Visual Studio
where cl >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo [!] Visual Studio compiler not found in PATH
    echo [!] Please run from a Visual Studio Developer Command Prompt
    echo.
    echo Try one of these:
    echo   - "x64 Native Tools Command Prompt for VS 2022"
    echo   - "Developer Command Prompt for VS 2022"
    echo.
    pause
    exit /b 1
)

:: Check for CMake
where cmake >nul 2>&1
if %ERRORLEVEL% NEQ 0 (
    echo [!] CMake not found in PATH
    echo [!] Please install CMake: https://cmake.org/download/
    pause
    exit /b 1
)

:: Check for JDK
if not defined JAVA_HOME (
    echo [!] JAVA_HOME not set. Searching for JDK...
    
    :: Try common locations
    if exist "C:\Program Files\Java\jdk1.8.0_*" (
        for /d %%i in ("C:\Program Files\Java\jdk1.8.0_*") do set JAVA_HOME=%%i
    ) else if exist "C:\Program Files\Zulu\zulu-8" (
        set JAVA_HOME=C:\Program Files\Zulu\zulu-8
    ) else if exist "C:\Program Files\Eclipse Adoptium\jdk-8*" (
        for /d %%i in ("C:\Program Files\Eclipse Adoptium\jdk-8*") do set JAVA_HOME=%%i
    )
    
    if not defined JAVA_HOME (
        echo [!] Could not find JDK. Please set JAVA_HOME environment variable.
        echo [!] You need a JDK (not JRE) with include/jni.h
        pause
        exit /b 1
    )
)

echo [+] Using JAVA_HOME: %JAVA_HOME%

:: Create build directory
if not exist build mkdir build
cd build

echo.
echo [*] Configuring with CMake...
cmake -G "Visual Studio 17 2022" -A x64 -DJAVA_HOME="%JAVA_HOME%" ..

if %ERRORLEVEL% NEQ 0 (
    echo [!] CMake configuration failed
    pause
    exit /b 1
)

echo.
echo [*] Building...
cmake --build . --config Release

if %ERRORLEVEL% NEQ 0 (
    echo [!] Build failed
    pause
    exit /b 1
)

echo.
echo ========================================
echo   Build Successful!
echo ========================================
echo.
echo Output files:
echo   - bin\mc_injector.exe
echo   - bin\mapper.dll
echo.
echo Usage:
echo   1. Run mc_injector.exe -l to list Java processes
echo   2. Run mc_injector.exe -p ^<PID^> -d mapper.dll
echo.
pause
