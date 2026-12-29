@echo off
setlocal
set "ZIG=%~dp0..\..\..\.venv\Lib\site-packages\ziglang\zig.exe"
"%ZIG%" cc -target x86_64-windows-gnu -Wl,--export-all-symbols %* -Wno-error=misleading-indentation
exit /b %errorlevel%
