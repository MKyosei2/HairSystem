# Development-only integrated Viewer/experiment validation, not formal readiness.
[CmdletBinding()]
param(
    [string]$Repo = (Join-Path $PSScriptRoot '..\..'),
    [string]$EvidenceRoot = (Join-Path $env:TEMP ('HairSystemIntegrated_' + [guid]::NewGuid().ToString('N'))),
    [switch]$NoBuild,
    [switch]$PackagingOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Repo = (Resolve-Path -LiteralPath $Repo).ProviderPath
$EvidenceRoot = [IO.Path]::GetFullPath($EvidenceRoot)
if ($EvidenceRoot.TrimEnd('\') -ieq $Repo.TrimEnd('\') -or $EvidenceRoot.StartsWith($Repo.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)) {
    throw 'Evidence root must be outside the repository.'
}
if (Test-Path -LiteralPath $EvidenceRoot) { throw 'Evidence directory already exists.' }
New-Item -ItemType Directory -Path $EvidenceRoot | Out-Null
. (Join-Path $PSScriptRoot 'Invoke-HairSystemNativeProcess.ps1')
. (Join-Path $PSScriptRoot 'Resolve-HairSystemMSBuild.ps1')
$exe = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
if (-not $NoBuild) {
    $msbuild = Resolve-HairSystemMSBuild
    $buildArgs = @(
        (Join-Path $Repo 'HairSystem.vcxproj'), '/m', '/t:Build',
        '/p:Configuration=Release','/p:Platform=x64',
        ('/p:SolutionDir=' + $Repo.TrimEnd('\') + '\'),
        '/p:BuildProjectReferences=false',
        '/p:HairGpuFormalBuild=false','/p:HairGpuStep0ProfileEnabled=false',
        '/p:HairGpuFormalSelfTest=false'
    )
    [void](Invoke-HairSystemNativeProcess -FilePath $msbuild -Arguments $buildArgs -Label 'Integrated development build' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 1800)
}
if (-not [IO.File]::Exists($exe)) { throw 'Integrated host executable missing.' }
$hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
& (Join-Path $Repo 'tests\final_stage\Test-WindowsExecutablePackaging.ps1') -Repo $Repo -Configuration Release -Target IntegratedViewer
if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $hash) { throw 'Integrated executable changed during packaging inspection.' }
if ($PackagingOnly) {
    $result = [ordered]@{
        schema='hairsystem-integrated-development-validation-v1'
        status='INTEGRATED_PACKAGING_VALIDATED'
        formalEvidence=$false
        readyForFormal=$false
        executableLaunched=$false
        formalMeasurementsExecuted=0
        executable=$exe
        sha256=$hash
    }
    $result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $EvidenceRoot 'integrated_validation.json') -Encoding UTF8
    Write-Host "INTEGRATED_PACKAGING_VALIDATED (NO EXECUTION OR FORMAL ADMISSION): $EvidenceRoot"
    return
}
& (Join-Path $PSScriptRoot 'Test-NativePreparationContracts.ps1') -Repo $Repo -NoBuild -IntegratedViewer -ExpectedSha256 $hash -EvidenceRoot (Join-Path $EvidenceRoot 'contracts')
$planRecord = Invoke-HairSystemNativeProcess -FilePath $exe -Arguments @('--experiment-tool','--matrix-plan',$Repo,'formal') -Label 'Integrated plan (not measured)' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 120
$plan = Get-Content -LiteralPath $planRecord.stdout -Raw -Encoding UTF8 | ConvertFrom-Json
if ($plan.formalEvidence -ne $false -or $plan.status -ne 'PLANNED_NOT_EXECUTED' -or @($plan.runs).Count -ne 90) { throw 'Invalid 90-run plan.' }
foreach ($method in @('B0','P')) {
    if (@($plan.runs | Where-Object {$_.variant -eq $method}).Count -ne 45) { throw "Invalid method count: $method" }
}
$qualificationRecord = Invoke-HairSystemNativeProcess -FilePath $exe -Arguments @('--experiment-tool','--qualification-plan') -Label 'Integrated qualification plan (not measured)' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 120
$qualification = Get-Content -LiteralPath $qualificationRecord.stdout -Raw -Encoding UTF8 | ConvertFrom-Json
if ($qualification.formalEvidence -ne $false -or $qualification.status -ne 'PLANNED_NOT_EXECUTED' -or $qualification.minimumRuns -ne 32 -or $qualification.maximumRuns -ne 36) { throw 'Invalid qualification plan.' }
$imageRecord=Invoke-HairSystemNativeProcess -FilePath $exe -Arguments @('--experiment-image-info') -Label 'Single-image identity' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 60
$image=Get-Content -LiteralPath $imageRecord.stdout -Raw -Encoding UTF8 | ConvertFrom-Json
if($image.executableTopology -cne 'single-image-v1'){throw 'Wrong executable topology.'}
$negativeRoot = Join-Path $EvidenceRoot 'negative'
$rejected = $false
try {
    [void](Invoke-HairSystemNativeProcess -FilePath $exe -Arguments @('--experiment-tool','--not-a-hairsystem-command') -Label 'Reject unknown tool command' -EvidenceRoot $negativeRoot -WorkingDirectory $Repo -TimeoutSeconds 30)
} catch { $rejected = $true }
if (-not $rejected) { throw 'Host accepted an unknown tool command.' }
$records = @(Get-ChildItem -LiteralPath $negativeRoot -Filter 'process.json' -File -Recurse)
if ($records.Count -ne 1) { throw 'Missing negative-test evidence.' }
$negative = Get-Content -LiteralPath $records[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
if ($negative.processStarted -ne $true -or $negative.exitCode -ne 64 -or (Get-Content -LiteralPath $negative.stderr -Raw -Encoding UTF8) -notmatch 'Unknown experiment command') {
    throw 'Unknown command was not rejected at the explicit command boundary.'
}
if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $hash) { throw 'Integrated executable changed during validation.' }
$result = [ordered]@{
    schema='hairsystem-integrated-development-validation-v1'
    status='INTEGRATED_DEVELOPMENT_VALIDATED'
    formalEvidence=$false
    readyForFormal=$false
    formalMeasurementsExecuted=0
    executable=$exe
    sha256=$hash
    plannedFormalRuns=90
    qualificationMinimum=32
    qualificationMaximum=36
}
$result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $EvidenceRoot 'integrated_validation.json') -Encoding UTF8
Write-Host "INTEGRATED_DEVELOPMENT_VALIDATED (NOT READY_FOR_FORMAL): $EvidenceRoot"
