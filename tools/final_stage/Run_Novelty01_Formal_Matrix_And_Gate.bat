@echo off
setlocal EnableExtensions
if "%~1"=="" (
  echo Usage: %~nx0 ^<existing legacy evidence root^>
  echo New thesis measurements: Run_Thesis_B0_P_Formal_7032_FIXED.ps1 with explicit commit.
  exit /b 2
)
powershell.exe -NoProfile -NonInteractive -File "%~dp0Run-LegacyNoveltyNative.ps1" -EvidenceRoot "%~f1"
exit /b %errorlevel%
