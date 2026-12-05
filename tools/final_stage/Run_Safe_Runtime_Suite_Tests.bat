@echo off
setlocal
for %%I in ("%~dp0\..\..") do set ROOT=%%~fI
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0Build-NativeExperimentForTests.ps1" -Repo "%ROOT%"
if errorlevel 1 exit /b %ERRORLEVEL%
"%ROOT%\bin\Release\HairSystemExperiment\HairSystemExperiment.exe" --self-test
if errorlevel 1 exit /b %ERRORLEVEL%
powershell.exe -NoProfile -NonInteractive -File "%~dp0Test-NativeOnlyContracts.ps1" -Repo "%ROOT%"
exit /b %ERRORLEVEL%
