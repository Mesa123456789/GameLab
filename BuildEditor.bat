@echo off
setlocal

set "PROJECT_FILE=%~dp0ScrubbyBooGame.uproject"
set "UBT_EXE=C:\Program Files\Epic Games\UE_5.6\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe"

if not exist "%UBT_EXE%" (
    echo [ERROR] UnrealBuildTool not found at:
    echo   "%UBT_EXE%"
    pause
    exit /b 1
)

:CHECK_EDITOR
tasklist /FI "IMAGENAME eq UnrealEditor.exe" 2>NUL | find /I "UnrealEditor.exe" >NUL
if %ERRORLEVEL%==0 (
    echo.
    echo [WARNING] UnrealEditor.exe is currently running!
    echo Please save your work and CLOSE Unreal Editor so Live Coding does not block the build.
    echo.
    choice /C RC /M "Press [R] to re-check after closing Editor, or [C] to cancel"
    if errorlevel 2 exit /b 1
    goto CHECK_EDITOR
)

echo.
echo [1/2] Regenerating Visual Studio project files...
"%UBT_EXE%" -ProjectFiles -Project="%PROJECT_FILE%" -Game -Engine
if errorlevel 1 (
    echo.
    echo [FAILED] Project file generation failed.
    pause
    exit /b 1
)

echo.
echo [2/2] Building ScrubbyBooGameEditor (Win64 Development)...
"%UBT_EXE%" ScrubbyBooGameEditor Win64 Development -Project="%PROJECT_FILE%" -WaitMutex -FromMsBuild -NoUBA -NoUBALocal
if errorlevel 1 (
    echo.
    echo [FAILED] Build failed! Check the errors above.
    pause
    exit /b 1
)

echo.
echo [SUCCESS] ScrubbyBooGameEditor built cleanly! You can now reopen Unreal Editor.
echo.
pause
exit /b 0
