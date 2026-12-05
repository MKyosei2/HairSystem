@echo off
setlocal
set ROOT=%~dp0..\..
set OUT=%ROOT%\results\exp_650
set VIEWER=%ROOT%\bin\Debug\HairSystem\HairSystem.exe
if not "%~1"=="" set VIEWER=%~1

set "NATIVE=%ROOT%\bin\Release\HairSystemExperiment\HairSystemExperiment.exe"
if not exist "%NATIVE%" (
  echo Build HairSystemExperiment.vcxproj Release x64 first.
  exit /b 7
)
"%NATIVE%" --generate-650 "%OUT%\experiments_650.jsonl" "%OUT%\runtime_suite_650.json" "../../bin/Debug/HairSystem/HairSystem.exe"
if errorlevel 1 exit /b %errorlevel%

python "%~dp0hairgpu_runtime_suite.py" ^
  --config "%OUT%\runtime_suite_650.json" ^
  --viewer-exe "%VIEWER%" ^
  --resume ^
  --fail-policy continue
exit /b %errorlevel%
