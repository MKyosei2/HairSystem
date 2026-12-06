# Local native admission checks and formal matrix regression.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,[switch]$NoBuild,[switch]$IntegratedViewer,[string]$ExpectedSha256='', [string]$EvidenceRoot=(Join-Path $env:TEMP 'HairSystemNativePreparationContracts'))
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
if($ExpectedSha256 -and (-not $NoBuild -or $ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$')){throw 'Pinned native tests require NoBuild and a full SHA-256.'}
if($IntegratedViewer -and -not $NoBuild){throw 'Build the integrated host explicitly before testing.'}
if(-not $NoBuild){& (Join-Path $PSScriptRoot 'Build-NativeExperimentForTests.ps1') -Repo $Repo}
$prefix=@()
if($IntegratedViewer){$exe=Join-Path $Repo 'bin\Release\HairSystemIntegrated\HairSystem.exe';$prefix=@('--experiment-tool')}
else{$exe=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'}
if(-not [IO.File]::Exists($exe)){throw 'Native experiment executable missing.'}
$testedHash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if($ExpectedSha256 -and $testedHash -ine $ExpectedSha256){throw 'Native image differs from the prepared identity.'}
. (Join-Path $PSScriptRoot 'Invoke-HairSystemNativeProcess.ps1')
[void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments ($prefix + @('--self-test')) -Label 'Native self-test' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 300)
[void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments ($prefix + @('--source-contract-tests',$Repo)) -Label 'Native source contract' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 300)
[void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments ($prefix + @('--native-formal-plan-self-test',$Repo)) -Label 'Native formal matrix plan' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 300)
$admissionReport = Join-Path $EvidenceRoot ('execution_admission_'+[guid]::NewGuid().ToString('N')+'.json')
[void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments ($prefix + @('--execution-admission-self-test',$admissionReport)) -Label 'Native execution admission regression' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 120)
$admission = Get-Content -LiteralPath $admissionReport -Raw -Encoding UTF8 | ConvertFrom-Json
if($admission.status -ne 'PASS' -or $admission.total -ne 30 -or $admission.passed -ne 30 -or $admission.failed -ne 0 -or $admission.formalEvidence -ne $false -or $admission.machinePolicyApprovalCertified -ne $false){throw 'Native execution admission regression result mismatch.'}
if(@($admission.tests | Where-Object {$_.mode -eq 'LOCAL_INTEGRATION'}).Count -ne 12 -or @($admission.tests | Where-Object {$_.mode -eq 'SIMULATED_UNIT'}).Count -ne 18){throw 'Native execution admission fixture coverage mismatch.'}
# CI can use an unsigned local build. Formal preparation separately pins the
# expected signer before entering this script; signed images get native trust verification.
$signature = Get-AuthenticodeSignature -LiteralPath $exe
if($signature.Status -eq 'Valid' -and $null -ne $signature.SignerCertificate){
    [void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments ($prefix + @('--execution-admission-check-signature',$exe,$signature.SignerCertificate.Thumbprint)) -Label 'Native cache-only signature verification' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 120)
}
foreach($revision in @('7030','7031','7032')){
    $path=Join-Path $Repo ("docs\experiments\NOVELTY01_FORMAL_CONTRACT_{0}.json" -f $revision)
    $contract=Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json
    $d=$contract.comparisonDesign
    $b=$d.runBudget
    if($b.formalTotalRuns -ne 90 -or $b.expectedRunsPerMethod -ne 45 -or $d.formalSmokeIncluded -ne $false -or $d.qualificationRequiredForFormalEvidence -ne $false){throw "Invalid 90-run design: $revision"}
    foreach($item in @(@('pilot',10),@('formal',36),@('performance',36),@('determinism',4),@('soak',4))){
        if($b.profileRunCounts.($item[0]) -ne $item[1]){throw "Invalid profile budget: $revision"}
    }
    $w=$contract.fixedWorkload
    if($w.displayStrandCount -ne 100000 -or $w.guideStrandCount -ne 4000 -or $w.followersPerGuide -ne 24 -or $w.particlesPerStrand -ne 128 -or $w.solverIterations -ne 6 -or $w.groupsPerBlock -ne 32 -or $w.renderWidth -ne 1920 -or $w.renderHeight -ne 1080 -or $w.vsync -ne $false){throw "Invalid fixed workload: $revision"}
    $p=$contract.resultPolicy
    if($p.performanceThresholdMissIsFatal -ne $false -or $p.qualityThresholdMissIsFatal -ne $false -or $p.hardwareThermalOrClockThresholdMissIsFatal -ne $false -or $p.determinismMismatchIsFatal -ne $false -or $p.recordNonFatalOutcomes -ne $true){throw "Invalid result policy: $revision"}
    if($revision -ne '7030'){
        $g=$contract.formalWindowGuard
        if($g.viewerExit92RemainsFatal -ne $true -or $g.autoRecoverAfterActualResize -ne $false -or $g.guardFailureExitCode -ne 96 -or $g.expectedGuardRecords -ne 90){throw "Invalid window guard: $revision"}
        if($revision -eq '7032' -and ($g.normalShutdownWindowGraceSeconds -ne 2 -or $g.revision -ne 'fixed-client-window-guard-v2')){throw 'Invalid 70.32 shutdown policy.'}
    }
}
if((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $testedHash){throw 'Native image changed during preparation tests.'}
Write-Host 'NATIVE_PREPARATION_CONTRACTS_PASS (local native admission, not formal GPU evidence)'
