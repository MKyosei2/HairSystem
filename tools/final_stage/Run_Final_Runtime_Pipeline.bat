@echo off
setlocal
for %%I in ("%~dp0\..\..") do set "ROOT=%%~fI"
if "%~3"=="" (
  echo Usage: Run_Final_Runtime_Pipeline.bat ^<existing_evidence_dir^> ^<existing_database^> ^<new_excel_path^>
  exit /b 1
)
set "NATIVE=%ROOT%\bin\Release\HairSystemExperiment\HairSystemExperiment.exe"
if not exist "%NATIVE%" exit /b 7
if not exist "%~f2" exit /b 2
"%NATIVE%" --final-workbook "%~f2" "%~f3"
exit /b %errorlevel%
