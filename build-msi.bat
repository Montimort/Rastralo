@echo off
rem Makes the setup for Windows in build-release. It needs CMake, Git, Ninja and Clang, along with
rem the Build Tools for Visual Studio. Arguments go to CMake.
setlocal
cd /d "%~dp0"

rem With the static runtime library, the program needs nothing else on the computer.
cmake -S source -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ^
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded ^
  -DRASTRALO_BUILD_TESTS=OFF -DRASTRALO_SETUP=ON %* || exit /b 1
rem Not "cpack", as Chocolatey has a command of the same name.
cmake --build build-release --target package || exit /b 1

echo.
echo The setup is in "%CD%\build-release":
dir /b build-release\*.msi
