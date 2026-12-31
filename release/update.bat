@echo off
setlocal
cd /d "%~dp0"
set "LOG=%~dp0update_log.txt"
set "CMAKE=C:\Program Files\Microsoft Visual Studio\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

rem ????? ??????? ?? ??? ow2_offsets.exe (???????) ??? ???? ????
ping -n 3 127.0.0.1 >nul

echo ==== ow2 aimassist auto-update %date% %time% ==== > "%LOG%"
echo [1/4] scan signatures and patch offsets.hpp >> "%LOG%"
ow2_offsets.exe --autoupdate >> "%LOG%" 2>&1
if errorlevel 1 goto :err

echo. >> "%LOG%"
echo [2/4] rebuild ow2_offsets + ow2_aimassist >> "%LOG%"
if not exist "%CMAKE%" ( echo cmake not found: %CMAKE% >> "%LOG%" & goto :err )
"%CMAKE%" --build "..\..\build" --config Release --target ow2_offsets --clean-first >> "%LOG%" 2>&1
if errorlevel 1 goto :err
"%CMAKE%" --build "..\..\build" --config Release --target ow2_aimassist >> "%LOG%" 2>&1
if errorlevel 1 goto :err

echo. >> "%LOG%"
echo [3/4] verify >> "%LOG%"
ow2_offsets.exe --verify >> "%LOG%" 2>&1
echo. >> "%LOG%"
echo [4/4] find-offsets >> "%LOG%"
ow2_offsets.exe --find-offsets >> "%LOG%" 2>&1

echo. >> "%LOG%"
echo ==== DONE - check report above (look for RESULT: ... 0 FAIL) ==== >> "%LOG%"
type "%LOG%"
pause
exit /b 0

:err
echo. >> "%LOG%"
echo *** FAILED - see log above. offsets.hpp backup: offsets.hpp.bak *** >> "%LOG%"
type "%LOG%"
pause
exit /b 1


