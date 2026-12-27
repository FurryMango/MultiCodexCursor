@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist bin mkdir bin
for /d %%i in ("D:\Program Files\CLion *") do if exist "%%~fi\bin\mingw\bin\g++.exe" set "PATH=%%~fi\bin\mingw\bin;%PATH%"
g++ -std=c++17 -Os -static -s -Ithird_party src/main.cpp src/mirror_view.cpp src/mirror_surface.cpp -ldxgi -ld2d1 -ldwrite -o build/candidate.exe -lgdi32 -luser32 -lgdiplus -lcrypt32 -lole32 -loleaut32 -luuid -loleacc -ldwmapi -lruntimeobject -ld3d11 -lshell32 -lpsapi -lversion -ladvapi32 || exit /b 1
if exist bin\cursor.png copy /Y bin\cursor.png build\cursor.png >nul
if exist bin\cursor.ini copy /Y bin\cursor.ini build\cursor.ini >nul
g++ -std=c++17 -Os -static -s -Ithird_party src/panel.cpp -o build/MCCPanel.exe -luser32 -lshell32 -lws2_32 -lpsapi -ladvapi32 || exit /b 1
if /I "%~1"=="test" exit /b 0
copy /Y build\MCCPanel.exe bin\MCCPanel.exe || exit /b 1
copy /Y build\candidate.exe bin\MultiCodexCursor.exe
