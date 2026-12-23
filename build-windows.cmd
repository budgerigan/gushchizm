@echo off
setlocal
cd /d "%~dp0"
where cmake.exe >nul 2>nul
if errorlevel 1 (
  echo Please install CMake and Visual Studio 2022 Build Tools with Desktop development with C++.
  echo If CMake came with Visual Studio, run this script in Developer PowerShell.
  exit /b 1
)
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON || exit /b 1
cmake --build build-win --config Release --parallel || exit /b 1
ctest --test-dir build-win -C Release --output-on-failure || exit /b 1
copy /Y "build-win\Release\gushchizm.exe" "gushchizm.exe" >nul || exit /b 1
if /I "%~1"=="--install" (
  call ".\install-windows.cmd" /quiet || exit /b 1
  exit /b 0
)
echo Ready. Launch with .\gushchizm.exe --demo or install with install-windows.cmd
