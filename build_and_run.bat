@echo off
echo ============================================
echo  Genesis Redux - JUCE Build Script
echo ============================================
echo.

:: Check for CMake
where cmake >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo ERROR: CMake not found!
    echo.
    echo Please install CMake from: https://cmake.org/download/
    echo Make sure to check "Add CMake to system PATH" during installation.
    echo.
    pause
    exit /b 1
)

echo CMake found. Proceeding with build...
echo.

:: Create build directory
if not exist build mkdir build
cd build

:: Configure with CMake
echo [1/3] Configuring project...
echo This downloads JUCE on first run - may take a few minutes...
echo.
cmake .. -G "Visual Studio 17 2022" -A x64
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo Trying Visual Studio 2019 instead...
    cmake .. -G "Visual Studio 16 2019" -A x64
)
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo CMake configuration failed!
    echo.
    echo Make sure Visual Studio 2022 or 2019 is installed with C++ workload.
    echo.
    pause
    exit /b 1
)

:: Build
echo.
echo [2/3] Building Release configuration...
echo.
cmake --build . --config Release
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo Build failed! See errors above.
    echo.
    pause
    exit /b 1
)

:: Done
echo.
echo ============================================
echo  BUILD SUCCESSFUL!
echo ============================================
echo.

:: Find and run executable
if exist "GenesisRedux_artefacts\Release\Genesis Redux.exe" (
    echo [3/3] Launching Genesis Redux...
    start "" "GenesisRedux_artefacts\Release\Genesis Redux.exe"
) else if exist "GenesisRedux_artefacts\Release\GenesisRedux.exe" (
    echo [3/3] Launching Genesis Redux...
    start "" "GenesisRedux_artefacts\Release\GenesisRedux.exe"
) else (
    echo Executable built. Check the build folder for output.
)

cd ..
echo.
pause
