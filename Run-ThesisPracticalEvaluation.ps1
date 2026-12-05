param(
    [Parameter(Mandatory=$true)]
    [string]$RepoRoot,

    [Parameter(Mandatory=$true)]
    [string]$ViewerExe,

    [Parameter(Mandatory=$false)]
    [string]$Template = "",

    [Parameter(Mandatory=$false)]
    [string]$Output = "",

    [Parameter(Mandatory=$false)]
    [ValidateSet("smoke","pilot","formal","performance","soak","determinism","gtx1660")]
    [string]$Profile = "pilot",

    [Parameter(Mandatory=$false)]
    [string]$Cases = "T01,T02,T03,T04,T05,T06,T07",

    [Parameter(Mandatory=$false)]
    [string]$Seeds = "1,2",
    [switch]$PlanOnly,
    [switch]$ReportOnly
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path $RepoRoot).Path
$ViewerExe = (Resolve-Path $ViewerExe).Path

if ([string]::IsNullOrWhiteSpace($Template)) {
    $Template = Join-Path $RepoRoot "docs\sample_assets\final_runtime_suite_template.json"
}
if ([string]::IsNullOrWhiteSpace($Output)) {
    $stamp = Get-Date -Format "yyyyMMdd_HHmmss"
    $Output = Join-Path $RepoRoot "thesis_practical_results\$stamp"
}

$native = Join-Path $RepoRoot "bin\Release\HairSystemExperiment\HairSystemExperiment.exe"
if (-not (Test-Path -LiteralPath $native -PathType Leaf)) { throw "Build HairSystemExperiment.vcxproj Release x64 first." }
if (-not (Test-Path $Template)) { throw "Missing: $Template" }
if ($ReportOnly) {
    & $native --practical-report $Output (Join-Path $Output 'report') 8
    if ($LASTEXITCODE -ne 0) { throw 'Existing practical evidence failed validation.' }
    return
}
New-Item -ItemType Directory -Force -Path $Output | Out-Null
$configPath = Join-Path $Output "native_practical_config.json"
if (Test-Path -LiteralPath $configPath) { throw "Configuration already exists." }
$config = @{dry_run=[bool]$PlanOnly; repo=$RepoRoot; viewer=$ViewerExe; template=(Resolve-Path $Template).Path; output=[IO.Path]::GetFullPath($Output);  profile=$Profile; cases=$Cases; seeds=$Seeds}
[IO.File]::WriteAllText($configPath,($config | ConvertTo-Json -Depth 4),(New-Object Text.UTF8Encoding($false)))
& $native --legacy-practical-matrix $configPath

if ($LASTEXITCODE -ne 0) {
    throw "Thesis practical matrix failed. ExitCode=$LASTEXITCODE"
}

if ($PlanOnly) { return }
$reportScript = Join-Path $RepoRoot "bin\Release\HairSystemExperiment\HairSystemExperiment.exe"
$reportOutput = Join-Path $Output "report"
& $reportScript --practical-report $Output $reportOutput 8
if ($LASTEXITCODE -ne 0) {
    throw "Evidence report is incomplete. Inspect $reportOutput"
}

Write-Host ""
Write-Host "Completed."
Write-Host "Raw results : $Output"
Write-Host "Report      : $reportOutput"
