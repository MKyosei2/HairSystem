# Explicit opt-in ordinary process test of already authorized release artifacts.
# No build, signing, policy changes, or automatic retries.
[CmdletBinding()]
param(
    [string]$Repo=(Join-Path $PSScriptRoot '..\..'),
    [Parameter(Mandatory=$true)][string]$ExpectedCommit,
    [Parameter(Mandatory=$true)][string]$ApprovedManifest,
    [Parameter(Mandatory=$true)][string]$ApprovedManifestSha256,
    [Parameter(Mandatory=$true)][string]$SigningThumbprint,
    [string]$OutputRoot=(Join-Path $env:LOCALAPPDATA 'HairSystemApprovedAdmission')
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath.TrimEnd('\')
. (Join-Path $PSScriptRoot 'FormalApprovedArtifacts.ps1')
. (Join-Path $PSScriptRoot 'Invoke-HairSystemNativeProcess.ps1')
function GitText([string[]]$Arguments){
    $lines=@(& git.exe -C $Repo @Arguments)
    if($LASTEXITCODE -ne 0){throw 'Git identity query failed.'}
    return ($lines -join [Environment]::NewLine).Trim()
}
function Assert-Source {
    if((GitText @('rev-parse','HEAD')) -ine $ExpectedCommit -or (GitText @('rev-parse','origin/main')) -ine $ExpectedCommit -or (GitText @('branch','--show-current')) -cne 'main' -or (GitText @('status','--porcelain=v1','--untracked-files=all'))){throw 'Clean pinned main required.'}
}
Assert-Source
$tree=GitText @('rev-parse','HEAD^{tree}')
if(@(Get-Process -Name HairSystem,HairSystemExperiment -ErrorAction SilentlyContinue).Count){throw 'Close running HairSystem processes first.'}
$root=[IO.Path]::GetFullPath((Join-Path $OutputRoot ((Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N').Substring(0,8))))
if($root.StartsWith($Repo+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Use evidence outside the repository.'}
[void][IO.Directory]::CreateDirectory($root)
$result=[ordered]@{schema='hairsystem-approved-admission-v1';status='NOT_COMPLETED';commit=$ExpectedCommit;sourceTree=$tree;manifestSha256=$ApprovedManifestSha256;signerThumbprint=$SigningThumbprint;viewerSha256=$null;nativeSha256=$null;nativeProbe=$false;viewerProbe=$false;formalEvidence=$false;readyForFormal=$false;formalMeasurements=0;error=$null}
function Check-Release {
    Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath $ApprovedManifest -ManifestSha256 $ApprovedManifestSha256 -Commit $ExpectedCommit -Tree $tree -Revision '70.32' -Signer $SigningThumbprint
}
try{
    $approved=Check-Release
    $result.viewerSha256=$approved.viewerSha256
    $result.nativeSha256=$approved.nativeSha256
    $native=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
    $viewer=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    [void](Invoke-HairSystemNativeProcess -FilePath $native -Arguments @('--self-test') -Label 'Approved native admission' -EvidenceRoot $root -WorkingDirectory (Split-Path -Parent $native) -TimeoutSeconds 300)
    $result.nativeProbe=$true
    $null=Check-Release
    [void](Invoke-HairSystemNativeProcess -FilePath $viewer -Arguments @('--native-self-test') -Label 'Approved viewer admission' -EvidenceRoot $root -WorkingDirectory (Split-Path -Parent $viewer) -TimeoutSeconds 120)
    $result.viewerProbe=$true
    $null=Check-Release
    Assert-Source
    $result.status='APPROVED_IMAGES_SELF_TESTS_PASSED'
}catch{
    $result.error=$_.Exception.Message
    $result.status='ADMISSION_FAILED'
    throw
}finally{
    [IO.File]::WriteAllText((Join-Path $root 'admission_result.json'),(ConvertTo-Json -InputObject $result -Depth 10),(New-Object Text.UTF8Encoding($false)))
    Write-Host "STATUS: $($result.status)"
    Write-Host "EVIDENCE: $root"
    Write-Host 'Not formal readiness; official qualification and final gate remain required.'
}
