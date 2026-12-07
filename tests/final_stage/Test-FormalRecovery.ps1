param([Parameter(Mandatory=$true)][string]$Repo)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $Repo 'tools\final_stage\FormalRecovery.ps1')
if((Get-InterruptedFormalStage -Completed @('Prepare','Asset','Pilot')) -ne 'Quality'){throw 'Incorrect stage resume'}
if((Get-FormalCompletedRunCount -Completed @('Prepare','Asset','Pilot','Quality')) -ne 46){throw 'Incorrect counted prefix'}
$rejected=$false;try{Get-InterruptedFormalStage -Completed @('Prepare','Asset','Performance')|Out-Null}catch{$rejected=$true}
if(-not $rejected){throw 'Noncanonical stage prefix accepted'}
$root=Join-Path ([IO.Path]::GetTempPath()) ('formal_recovery_'+[guid]::NewGuid().ToString('N'))
$session=Join-Path $root 'sessions\fixture'
$matrix=Join-Path $session 'quality\B0_vs_P'
try{
    New-Item -ItemType Directory -Path $matrix -Force|Out-Null
    $manifest=Join-Path $session 'formal_session.json'
    $hash='a'*64
    $state=@{status='ASSET_FROZEN';completedStages=@('Prepare','Asset','Pilot');executableTopology='single-image-v1';viewerSha256=$hash;nativeFormalToolSha256=$hash}
    [IO.File]::WriteAllText($manifest,($state|ConvertTo-Json -Depth 4))
    [IO.File]::WriteAllText((Join-Path $matrix 'partial.txt'),'interrupted fixture')
    $state.nativeFormalToolSha256='b'*64
    [IO.File]::WriteAllText($manifest,($state|ConvertTo-Json -Depth 4))
    $rejected=$false;try{Move-InterruptedFormalStage -SessionDirectory $session -OutputRoot $root -SessionId fixture -Stage Quality|Out-Null}catch{$rejected=$true}
    if(-not $rejected -or -not (Test-Path -LiteralPath $matrix)){throw 'Mismatched image recovery accepted'}
    $state.nativeFormalToolSha256=$hash
    [IO.File]::WriteAllText($manifest,($state|ConvertTo-Json -Depth 4))
    [IO.File]::WriteAllText((Join-Path $matrix 'run_result.json'),'{"status":"FAIL"}')
    $rejected=$false;try{Move-InterruptedFormalStage -SessionDirectory $session -OutputRoot $root -SessionId fixture -Stage Quality|Out-Null}catch{$rejected=$true}
    if(-not $rejected -or -not (Test-Path -LiteralPath $matrix)){throw 'Failed evidence was discarded'}
    Remove-Item -LiteralPath (Join-Path $matrix 'run_result.json')
    $archive=Move-InterruptedFormalStage -SessionDirectory $session -OutputRoot $root -SessionId fixture -Stage Quality
    if((Test-Path -LiteralPath $matrix) -or -not (Test-Path -LiteralPath (Join-Path $archive 'matrix\partial.txt')) -or -not (Test-Path -LiteralPath (Join-Path $archive 'recovery.json'))){throw 'Interrupted evidence was not preserved'}
    $state.completedStages=@('Prepare','Asset','Pilot','Quality','Performance','Determinism','Soak')
    [IO.File]::WriteAllText($manifest,($state|ConvertTo-Json -Depth 4))
    New-Item -ItemType Directory -Path (Join-Path $session 'report') -Force|Out-Null
    [IO.File]::WriteAllText((Join-Path $session 'report\partial.txt'),'partial report')
    [IO.File]::WriteAllText((Join-Path $session 'measurement.txt'),'preserve measurement')
    Reset-InterruptedFormalPostprocessing -SessionDirectory $session -OutputRoot $root -SessionId fixture
    if((Test-Path -LiteralPath (Join-Path $session 'report')) -or -not(Test-Path -LiteralPath (Join-Path $session 'measurement.txt'))){throw 'Postprocessing recovery touched measurements or failed to preserve report'}
    $recovered=Get-Content -LiteralPath $manifest -Raw -Encoding UTF8|ConvertFrom-Json
    if($recovered.status -ne 'ASSET_FROZEN' -or @($recovered.completedStages).Count -ne 7){throw 'Recovered manifest invalid'}
    $backup=@(Get-ChildItem -LiteralPath (Join-Path $root 'postprocessing_attempts') -Recurse -File -Filter 'replaced_formal_session.json')
    if($backup.Count -ne 1){throw 'Atomic manifest backup missing'}
    Write-Host 'FORMAL_RECOVERY_CONTRACTS_PASS'
}finally{Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue}
exit 0
