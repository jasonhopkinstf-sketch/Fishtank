@echo off
rem Remakes the materials and the sea's meshes (game\Content\Fishtank\Generated) from code and
rem game\Content\Layout\sea.json, after a change to the layout. build.cmd already does this.
rem Close the Unreal editor first. The game must have been compiled (build.cmd).
setlocal
cd /d "%~dp0.."
set "UE=%~1"
call "%~dp0find-unreal.cmd"
if defined UE goto :check
echo Could not find Unreal Engine. Install it with the Epic Games Launcher first.
goto :stop

:check
if exist "%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" goto :run
echo Found "%UE%" but it does not look like an Unreal Engine install.
goto :stop

:run
echo Making the materials and the sea (a few minutes)...
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%cd%\Fishtank.uproject" -run=FishtankAssets -unattended -nopause -nosplash -stdout -FullStdOutLogOutput > assets-log.txt 2>&1
if errorlevel 1 goto :failed
echo Done.
goto :stop

:failed
echo.
echo Making the sea did not succeed. The details are in game\assets-log.txt.

:stop
echo.
pause
