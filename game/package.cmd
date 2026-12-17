@echo off
rem Double-click to package Fishtank as a standalone Windows game, and make an installer
rem when Inno Setup is installed. Close the Unreal editor first.
rem If Unreal is installed somewhere unusual, run:  package.cmd "D:\Path\To\UE_5.x"
setlocal
cd /d "%~dp0"

set "UE=%~1"
call "%~dp0Tools\find-unreal.cmd"
if defined UE goto :check
echo Could not find Unreal Engine. Install it with the Epic Games Launcher first.
goto :stop

:check
if exist "%UE%\Engine\Build\BatchFiles\RunUAT.bat" goto :package
echo Found "%UE%" but it does not look like an Unreal Engine install.
goto :stop

:package
echo Using Unreal Engine at: %UE%
echo.
echo Step 1 of 3: compiling the editor build and making the sea...
echo Using Unreal Engine at: %UE%> package-log.txt
call "%UE%\Engine\Build\BatchFiles\Build.bat" FishtankEditor Win64 Development -Project="%~dp0Fishtank.uproject" -WaitMutex >> package-log.txt 2>&1
if errorlevel 1 goto :failed
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0Fishtank.uproject" -run=FishtankAssets -unattended -nopause -nosplash -stdout >> package-log.txt 2>&1
if errorlevel 1 goto :failed

echo Step 2 of 3: packaging. The first time takes 10-20 minutes and this window will look idle.
call "%UE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%~dp0Fishtank.uproject" -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -prereqs -archive -archivedirectory="%~dp0Packaged" -nop4 -utf8output -unattended >> package-log.txt 2>&1
if errorlevel 1 goto :failed
echo.
echo Packaged game: %~dp0Packaged\Windows\Fishtank.exe

rem Step 3: the installer needs Inno Setup (free). It isn't installed by this script.
set "ISCC="
for %%P in ("%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" "%ProgramFiles%\Inno Setup 6\ISCC.exe" "%LocalAppData%\Programs\Inno Setup 6\ISCC.exe") do if exist "%%~P" set "ISCC=%%~P"
if not defined ISCC (
	echo.
	echo Inno Setup was not found, so no installer was made. The game above still runs as it is.
	goto :stop
)
set "VERSION=0.0.0"
for /f "tokens=2 delims==" %%V in ('findstr /b /c:"ProjectVersion=" "%~dp0Config\DefaultGame.ini"') do set "VERSION=%%V"
echo Step 3 of 3: making the installer for version %VERSION%...
"%ISCC%" /Q "/DAppVersion=%VERSION%" "%~dp0installer\Fishtank.iss" >> package-log.txt 2>&1
if errorlevel 1 goto :failed
echo Installer: %~dp0Packaged\Fishtank-Setup-%VERSION%.exe
goto :stop

:failed
echo.
echo The packaging did not succeed. The details are in package-log.txt, which is opening now.
echo Select everything in it, copy it, and send it to Claude.
start "" notepad "%~dp0package-log.txt"

:stop
echo.
pause
