@echo off
setlocal
if "%~5"=="" (
  echo Usage: Run_Core_Eval.bat ^<hairgpu_cli.exe^> ^<input.hairbin^> ^<teacher_dir^> ^<bundle_dir^> ^<output_dir^>
  exit /b 1
)
set "NATIVE=%~dp0..\..\bin\Release\HairSystemExperiment\HairSystemExperiment.exe"
if not exist "%NATIVE%" (
  echo Build HairSystemExperiment.vcxproj Release x64 first.
  exit /b 7
)
"%NATIVE%" --core-eval "%~f1" "%~f2" "%~f3" "%~f4" "%~f5"
exit /b %errorlevel%
