@echo off
chcp 65001 >nul
cd /d "%~dp0"
set ZIG_GLOBAL_CACHE_DIR=%CD%\cache
set ZIG_LOCAL_CACHE_DIR=%CD%\local
tool\ziglang\zig.exe rc /fo cat.res cat.rc || exit /b 1
tool\ziglang\zig.exe cc desk.cpp cat.res -Os -s -fno-exceptions -fno-rtti -municode -Wl,--subsystem,windows -fno-threadsafe-statics -luser32 -lgdi32 -lshell32 -lsetupapi -lbcrypt -loleacc -lole32 -luuid -lcomdlg32 -lpsapi -lbthprops -lhid -o 猫猫桌面.exe

