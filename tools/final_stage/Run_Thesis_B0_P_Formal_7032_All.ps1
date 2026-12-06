# Retired 70.31 compatibility entry. The historical implementation is in Git.
param(
    [string]$Repo = (Join-Path $PSScriptRoot '..\..'),
    [string]$OutputRoot = (Join-Path $env:LOCALAPPDATA 'HairSystemFormalResults'),
    [string]$ExpectedCommit = '',
    [string]$SessionId = '',
    [string]$Operator = 'kyose',
    [string]$SigningSubjectLike = 'HairSystem Internal Test Signing',
    [ValidateSet('CurrentUser','LocalMachine')][string]$SigningStoreScope = 'CurrentUser',
    [switch]$ValidateOnly,
    [switch]$NativeDevelopment,
    [string]$SigningThumbprint
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $ValidateOnly -or $NativeDevelopment) {
    throw 'RETIRED_ENTRY_POINT: use Run_Thesis_B0_P_Formal_7032_FIXED.ps1 explicitly. Use -PrepareOnly for preparation; no measurement started.'
}
$runner = Join-Path $PSScriptRoot 'Run_Thesis_B0_P_Formal_7032_FIXED.ps1'
$options = @{
    Repo = $Repo
    OutputRoot = $OutputRoot
    ExpectedCommit = $ExpectedCommit
    SessionId = $SessionId
    Operator = $Operator
    SigningSubjectLike = $SigningSubjectLike
    SigningStoreScope = $SigningStoreScope
    ValidateOnly = $true
}
if ($SigningThumbprint) { $options.SigningThumbprint = $SigningThumbprint }
& $runner @options
if ($LASTEXITCODE -ne 0) { throw "Current runner validation failed: $LASTEXITCODE" }
