@echo off
setlocal
if "%~1"=="" exit /b 1
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
powershell.exe -NoProfile -NonInteractive -File "%~dp0Invoke-NativeSuitePlan.ps1" -Repo "%ROOT%" -Config "%~f1" -Mode all -Output "%~3"
if errorlevel 1 exit /b %errorlevel%
echo Plan only. For new B0/P measurements use the signed native thesis runner.
exit /b 5
