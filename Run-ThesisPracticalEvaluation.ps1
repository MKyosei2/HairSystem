[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$RepoRoot,
    [string]$ViewerExe,
    [string]$Template,
    [string]$Output,
    [string]$FormalSession,
    [ValidateSet("pilot","performance")][string]$Profile="pilot",
    [string]$Cases="T01,T02,T03,T04,T05,T06,T07",
    [string]$Seeds="1,2",
    [ValidateRange(0,10)][int]$Repetitions=0,
    [switch]$PlanOnly,
    [switch]$ReportOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$RepoRoot=(Resolve-Path -LiteralPath $RepoRoot).ProviderPath
$native=Join-Path $RepoRoot 'bin\Release\HairSystem\HairSystem.exe'
if (-not (Test-Path -LiteralPath $native -PathType Leaf)) { throw 'Build or deploy the formal HairSystem single image first.' }
if ($ViewerExe -and (Resolve-Path -LiteralPath $ViewerExe).ProviderPath -ine $native) { throw 'Viewer and native tool must be the same executable.' }
if ($Template -and (Resolve-Path -LiteralPath $Template).ProviderPath -ine (Join-Path $RepoRoot 'docs\sample_assets\final_runtime_suite_template.json')) { throw 'Custom runtime templates are not supported for this frozen measurement.' }
if ($PlanOnly -and $ReportOnly) { throw 'PlanOnly and ReportOnly are mutually exclusive.' }
if (-not $Output) { $Output=Join-Path 'C:\HairSystemFormalResults\practical' (Get-Date -Format 'yyyyMMdd_HHmmss_fff') }
$Output=[IO.Path]::GetFullPath($Output)
if ($Repetitions -eq 0) { $Repetitions=if($Profile -eq 'performance'){3}else{2} }
if ($ReportOnly) {
    & $native --practical-report $Output (Join-Path $Output 'report') 8
    if ($LASTEXITCODE -ne 0) { throw 'Practical report failed.' }
    return
}
if (Test-Path -LiteralPath $Output) { throw 'Practical output already exists.' }
if ($PlanOnly) {
    New-Item -ItemType Directory -Path $Output -Force | Out-Null
    $config=@{dry_run=$true;repo=$RepoRoot;viewer=$native;template=(Join-Path $RepoRoot 'docs\sample_assets\final_runtime_suite_template.json');output=$Output;profile=$Profile;cases=$Cases;seeds=$Seeds}
    $configPath=Join-Path $Output 'native_practical_config.json'
    [IO.File]::WriteAllText($configPath,($config | ConvertTo-Json -Depth 4),(New-Object Text.UTF8Encoding($false)))
    & $native --legacy-practical-matrix $configPath
    if ($LASTEXITCODE -ne 0) { throw 'Practical plan failed.' }
    return
}
if (-not $FormalSession) { throw 'A completed single-image formal session is required for practical capture.' }
$FormalSession=(Resolve-Path -LiteralPath $FormalSession).ProviderPath
$manifest=Get-Content -LiteralPath (Join-Path $FormalSession 'formal_session.json') -Raw -Encoding UTF8 | ConvertFrom-Json
 . (Join-Path $RepoRoot 'tools\final_stage\FormalRecovery.ps1')
Assert-FormalRecoveryImageIdentity -State $manifest
if ($manifest.status -ne 'FORMAL_COMPLETE_VALID') { throw 'Completed single-image formal session required.' }
$gate=Get-Content -LiteralPath (Join-Path $FormalSession 'integrity\final_gate.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($gate.status -cne 'PASS' -or $gate.executableTopology -cne 'single-image-v1' -or $gate.sessionId -cne $manifest.sessionId -or $gate.formalCommit -ine $manifest.formalCommit) { throw 'Matching single-image FinalGate PASS required.' }
if ((Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash -ine $manifest.viewerSha256 -or $manifest.viewerSha256 -ine $manifest.nativeFormalToolSha256) { throw 'Practical image differs from formal measurement.' }
$git=(Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$nvidia=(Get-Command nvidia-smi.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
New-Item -ItemType Directory -Path $Output -Force | Out-Null
& $native --native-practical-matrix $RepoRoot $FormalSession $git $nvidia $Output $Profile $Cases $Seeds $Repetitions
if ($LASTEXITCODE -ne 0) { throw "Practical measurement failed. Evidence: $Output" }
& $native --practical-report $Output (Join-Path $Output 'report') 8
if ($LASTEXITCODE -ne 0) { throw 'Practical report failed.' }
$r=Get-Content -LiteralPath (Join-Path $Output 'report\thesis_practical_report.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $r.passedInputParity -or -not $r.passedEvidenceCompleteness) { throw "Practical evidence incomplete. Inspect $Output" }
Write-Host "Practical capture and report complete (outside counted 90-run evidence): $Output"
