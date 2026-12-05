@echo off
setlocal
for %%I in ("%~dp0\..\..") do set ROOT=%%~fI
powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0Build-NativeExperimentForTests.ps1" -Repo "%ROOT%"
if errorlevel 1 exit /b %ERRORLEVEL%
"%ROOT%\bin\Release\HairSystemExperiment\HairSystemExperiment.exe" --self-test
if errorlevel 1 exit /b %ERRORLEVEL%
python -m unittest discover -s "%ROOT%\tests\final_stage" -p "test_*.py" -v
exit /b %ERRORLEVEL%
