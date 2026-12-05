# Explicit route from old orchestrators to the migration branch.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,
      [Parameter(Mandatory=$true)][string]$OutputRoot,
      [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-f]{40}$')][string]$ExpectedCommit,
      [ValidateSet('Validate','PrepareOnly','RunAll','Matrix')][string]$Stage,
      [string]$SessionId,[string]$SigningThumbprint)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$forward=@{Repo=$Repo;OutputRoot=$OutputRoot;ExpectedCommit=$ExpectedCommit;Stage=$Stage}
if($SessionId){$forward.SessionId=$SessionId}
if($SigningThumbprint){$forward.SigningThumbprint=$SigningThumbprint}
Write-Host 'Native migration mode; no checkout, pull or interpreter invocation. Development evidence only.'
& (Join-Path $PSScriptRoot 'Run_Thesis_B0_P_Native.ps1') @forward
if($Stage -eq 'Matrix'){
    $forward.Stage='Archive'
    & (Join-Path $PSScriptRoot 'Run_Thesis_B0_P_Native.ps1') @forward
}
