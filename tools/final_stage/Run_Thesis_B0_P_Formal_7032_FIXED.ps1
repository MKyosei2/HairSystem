param(
    [string]$Repo = "C:\Users\kyose\source\repos\HairSystem",
    [string]$OutputRoot = "C:\HairSystemFormalResults",
    [string]$ExpectedCommit = "",
    [string]$SessionId = "",
    [string]$Operator = "kyose",
    [string]$SigningSubjectLike = "HairSystem Internal Test Signing",
    [ValidateSet("CurrentUser", "LocalMachine")]
    [string]$SigningStoreScope = "CurrentUser",
    [switch]$ValidateOnly,
    [switch]$PrepareOnly,
    [switch]$QualificationOnly,
    [switch]$ScreeningOnly,
    [switch]$ScreeningFollowup,
    [switch]$FinalizePreparation,
    [switch]$ResumePrepared,
    [switch]$RetryQualification,
    [switch]$ResumeInterruptedStage,
    [switch]$ResumePostprocessing,
    [switch]$SyncMain,
    [switch]$NativeDevelopment,
    [string]$SigningThumbprint,
    [ValidateSet('LocalBuild','ApprovedArtifact','LocalResearch')][string]$ArtifactMode = 'LocalBuild',
    [string]$ApprovedManifest = "",
    [string]$ApprovedManifestSha256 = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

# Explicitly select the native path before the historical main-only orchestrator
# performs host setup or any Git checkout. Never silently certify development data.
if ($NativeDevelopment) {
    if ($QualificationOnly -or $FinalizePreparation -or $ScreeningOnly -or $ScreeningFollowup) { throw 'Qualification boundary modes are formal main only.' }
    if ($ArtifactMode -ne 'LocalBuild' -or $ApprovedManifest -or $ApprovedManifestSha256) { throw 'ApprovedArtifact is for formal main only.' }
    if ($ResumePostprocessing -or $ResumeInterruptedStage -or $RetryQualification -or $SyncMain) { throw 'Use the native migration launcher for development recovery; no main sync is performed.' }
    $nativeStage = if($ValidateOnly){'Validate'}elseif($PrepareOnly){'PrepareOnly'}elseif($ResumePrepared){'Matrix'}else{'RunAll'}
    & (Join-Path $PSScriptRoot 'Invoke-NativeMigrationEntry.ps1') -Repo $Repo -OutputRoot $OutputRoot -ExpectedCommit $ExpectedCommit -SessionId $SessionId -SigningThumbprint $SigningThumbprint -Stage $nativeStage
    return
}
if (-not $ValidateOnly) {
    $currentBranch = @(& git.exe -C $Repo branch --show-current)
    if ($LASTEXITCODE -ne 0) { throw 'Cannot determine current repository branch.' }
    if (($currentBranch -join '').Trim() -eq 'cpp-experiment-migration') {
        throw 'Migration branch: use -NativeDevelopment with exact -ExpectedCommit (development evidence only). Refusing automatic checkout of main.'
    }
}

# HairSystem thesis formal experiment - actual revision 70.32.
#
# Formal evidence:
#   Pilot 10 + Quality 36 + Performance 36 + Determinism 4 + Soak 4 = 90
#   B0 = 45 / P = 45
#   Smoke excluded
#   Qualification excluded
#
# 70.32 keeps all 70.31 scientific conditions and fixes only the false
# ExitCode-96 race caused by normal Win32 HWND destruction immediately before
# successful Viewer process exit. Native Viewer ExitCode 92 remains fatal.

$FormalRevision = "70.32"
$GuardRevision = "fixed-client-window-guard-v2"
$GuardEvidenceName = "formal_window_guard_7032.json"
$ExpectedPowerSchemeGuid = "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c"
$ExpectedGpuRegex = "^(NVIDIA )?GeForce RTX 4070 Ti SUPER$"
$ExpectedVramMinMiB = 15000
$ExpectedVramMaxMiB = 17000
$Seeds = "1"
$Repetitions = 1

$Repo = [IO.Path]::GetFullPath($Repo)
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
. (Join-Path $Repo "tools\final_stage\Invoke-HairSystemNativeProcess.ps1")
$StageRunner = Join-Path $Repo "tools\final_stage\Run_Thesis_B0_P_Formal_7032.ps1"
$PowerShellExe = Join-Path $env:SystemRoot "System32\WindowsPowerShell\v1.0\powershell.exe"

function Write-Section {
    param([Parameter(Mandatory = $true)][string]$Title)
    Write-Host ""
    Write-Host "================================================================"
    Write-Host $Title
    Write-Host "================================================================"
}

function Read-JsonFile {
    param([Parameter(Mandatory = $true)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Required JSON file is missing: $Path"
    }
    return Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
}

function Write-JsonUtf8NoBom {
    param(
        [Parameter(Mandatory = $true)]$Value,
        [Parameter(Mandatory = $true)][string]$Path
    )
    $json = $Value | ConvertTo-Json -Depth 100
    $temporary = "$Path.tmp.$PID"
    [IO.File]::WriteAllText(
        $temporary,
        $json + [Environment]::NewLine,
        (New-Object System.Text.UTF8Encoding($false))
    )
    Move-Item -LiteralPath $temporary -Destination $Path -Force
}

function Set-JsonProperty {
    param(
        [Parameter(Mandatory = $true)]$Object,
        [Parameter(Mandatory = $true)][string]$Name,
        $Value
    )
    if ($Object.PSObject.Properties.Name -contains $Name) {
        $Object.$Name = $Value
    }
    else {
        $Object | Add-Member -NotePropertyName $Name -NotePropertyValue $Value
    }
}

function Assert-PowerShell51 {
    if (
        $PSVersionTable.PSEdition -ne "Desktop" -or
        $PSVersionTable.PSVersion.Major -ne 5 -or
        $PSVersionTable.PSVersion.Minor -ne 1
    ) {
        throw "Windows PowerShell 5.1 is required. Observed=$($PSVersionTable.PSVersion)"
    }
}

function Assert-ScriptParses {
    param([Parameter(Mandatory = $true)][string]$Path)
    $tokens = $null
    $errors = $null
    [void][System.Management.Automation.Language.Parser]::ParseFile(
        $Path,
        [ref]$tokens,
        [ref]$errors
    )
    if (@($errors).Count -ne 0) {
        $errors | Format-List | Out-String | Write-Host
        throw "PowerShell 5.1 parser check failed: $Path"
    }
}

function Invoke-NativeChecked {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][AllowEmptyCollection()][AllowEmptyString()][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$Label,
        [ValidateRange(0,86400)][int]$TimeoutSeconds = 0
    )
    [void](Invoke-HairSystemNativeProcess -FilePath $FilePath -Arguments $Arguments `
        -Label $Label -EvidenceRoot (Join-Path $OutputRoot "orchestrator_processes") -WorkingDirectory $Repo -TimeoutSeconds $TimeoutSeconds)
}

function Get-ActivePowerSchemeGuid {
    $text = (& powercfg.exe /GETACTIVESCHEME | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) {
        throw "powercfg /GETACTIVESCHEME failed."
    }
    $match = [regex]::Match(
        $text,
        "(?i)\b[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\b"
    )
    if (-not $match.Success) {
        throw "Could not parse active power-scheme GUID. Raw=$text"
    }
    return $match.Value.ToLowerInvariant()
}

function Assert-RepositoryState {
    if (-not (Test-Path -LiteralPath $Repo -PathType Container)) {
        throw "Repository was not found: $Repo"
    }
    $branch = (& git.exe -C $Repo branch --show-current | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -ne "main") {
        throw "Formal execution requires main. Observed=$branch"
    }
    $head = (& git.exe -C $Repo rev-parse HEAD | Out-String).Trim().ToLowerInvariant()
    if ($LASTEXITCODE -ne 0 -or $head -notmatch "^[0-9a-f]{40}$") {
        throw "Could not resolve a valid repository HEAD."
    }
    $originMain = (& git.exe -C $Repo rev-parse origin/main | Out-String).Trim().ToLowerInvariant()
    if ($LASTEXITCODE -ne 0 -or $originMain -notmatch "^[0-9a-f]{40}$") {
        throw "Could not resolve a valid origin/main."
    }
    if ($head -ne $originMain) {
        throw "Local HEAD and origin/main differ. HEAD=$head origin/main=$originMain"
    }
    if ($ExpectedCommit) {
        $expected = $ExpectedCommit.Trim().ToLowerInvariant()
        if ($expected -notmatch "^[0-9a-f]{40}$") {
            throw "ExpectedCommit must be a full 40-character SHA. Observed=$ExpectedCommit"
        }
        if ($head -ne $expected -or $originMain -ne $expected) {
            throw "Formal commit mismatch. Expected=$expected HEAD=$head origin/main=$originMain"
        }
    }
    $dirty = (& git.exe -C $Repo status --porcelain=v1 --untracked-files=all | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) {
        throw "git status failed."
    }
    if ($dirty) {
        Write-Host $dirty
        throw "Formal execution requires a clean worktree."
    }
    return [PSCustomObject]@{
        Branch = $branch
        Head = $head
        OriginMain = $originMain
    }
}

function Get-NvidiaQueryRows {
    param([Parameter(Mandatory = $true)][string]$Query)
    $exe = (Get-Command nvidia-smi.exe -ErrorAction Stop).Source
    $previousPreference = $ErrorActionPreference
    try {
        $ErrorActionPreference = "Continue"
        for ($attempt = 1; $attempt -le 3; $attempt++) {
            # Drain the native process completely before reading its exit code.
            # Select-Object -First on the native pipeline can stop it early.
            $raw = @(& $exe "--query-gpu=$Query" "--format=csv,noheader,nounits" 2>&1)
            $code = $LASTEXITCODE
            $rows = @($raw | Where-Object {
                $_ -isnot [System.Management.Automation.ErrorRecord] -and
                -not [string]::IsNullOrWhiteSpace([string]$_)
            })
            $stderr = @($raw | Where-Object { $_ -is [System.Management.Automation.ErrorRecord] })
            Write-Host ("nvidia-smi query={0} attempt={1} exit={2} rows={3}" -f $Query, $attempt, $code, $rows.Count)
            foreach ($item in $stderr) { Write-Host ("nvidia-smi stderr: " + $item.ToString()) }
            if ($code -eq 0 -and $rows.Count -gt 0) {
                foreach ($row in $rows) { Write-Host ("nvidia-smi stdout: " + [string]$row) }
                return $rows
            }
            foreach ($item in $raw) { Write-Host ([string]$item) }
            if ($attempt -lt 3) { Start-Sleep -Seconds 2 }
        }
        throw "nvidia-smi query failed after 3 attempts. Query=$Query ExitCode=$code Output=$($raw -join ' | ')"
    }
    finally { $ErrorActionPreference = $previousPreference }
}

function Assert-FormalHost {
    Write-Section -Title "FORMAL 70.32 HOST PREFLIGHT"

    $powerGuid = Get-ActivePowerSchemeGuid
    # Read-only: keep the existing required power-plan condition without changing it.
    if ($powerGuid -ne $ExpectedPowerSchemeGuid) {
        throw "High Performance GUID mismatch. Expected=$ExpectedPowerSchemeGuid Observed=$powerGuid"
    }

    Add-Type -AssemblyName System.Windows.Forms
    $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    if ([int]$bounds.Width -ne 1920 -or [int]$bounds.Height -ne 1080) {
        throw "Primary display must be 1920x1080. Observed=$($bounds.Width)x$($bounds.Height)"
    }

    $gpuLines = @(Get-NvidiaQueryRows -Query "name,memory.total")
    $line = [string]$gpuLines[0]
    $parts = @([string]$line -split ",")
    if ($parts.Count -lt 2) {
        throw "Could not parse nvidia-smi output: $line"
    }
    $gpuName = $parts[0].Trim()
    $vram = 0
    if (-not [int]::TryParse($parts[1].Trim(), [ref]$vram)) {
        throw "Could not parse GPU VRAM: $line"
    }
    if ($gpuName -notmatch $ExpectedGpuRegex) {
        throw "Formal GPU mismatch. Observed=$gpuName"
    }
    if ($vram -lt $ExpectedVramMinMiB -or $vram -gt $ExpectedVramMaxMiB) {
        throw "Formal GPU VRAM mismatch. Observed=$vram MiB"
    }

    $cores = 0
    foreach ($cpu in @(Get-CimInstance Win32_Processor)) {
        $cores += [int]$cpu.NumberOfCores
    }
    if ($cores -lt 6) {
        throw "Formal host requires at least 6 physical CPU cores. Observed=$cores"
    }

    $disk = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='C:'"
    if ($null -eq $disk -or ([double]$disk.FreeSpace / 1GB) -lt 20.0) {
        throw "At least 20 GiB free space is required on C:."
    }

    if (@(Get-Process -Name HairSystem -ErrorAction SilentlyContinue).Count -gt 0) {
        throw "Close HairSystem before starting a formal or preparation session."
    }

    Write-Host "Power scheme: $powerGuid" -ForegroundColor Green
    Write-Host "Display     : 1920x1080" -ForegroundColor Green
    Write-Host "GPU         : $gpuName / $vram MiB" -ForegroundColor Green
    Write-Host "CPU cores   : $cores" -ForegroundColor Green
}

# An admission check, not a modification of the scientific thresholds.
# Record a 30 s baseline before launching the GPU qualification or formal suite.
function Assert-IdleMeasurementHost {
    param([Parameter(Mandatory=$true)][string]$Label)
    $directory = Join-Path (Join-Path $OutputRoot "host_admission") $SessionId
    New-Item -ItemType Directory -Path $directory -Force | Out-Null
    $samples = @()
    $resultPath = Join-Path $directory ("idle_{0}_{1}.json" -f $Label,(Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
    $reason = $null
    try {
        for ($i = 0; $i -lt 7; $i++) {
            if ($i -gt 0) { Start-Sleep -Seconds 5 }
            $rows = @(Get-NvidiaQueryRows -Query "name,utilization.gpu,memory.used,temperature.gpu")
            $matches = @($rows | Where-Object { ([string]$_ -split ',')[0].Trim() -match $ExpectedGpuRegex })
            if ($matches.Count -ne 1) { throw "Expected exactly one matching formal GPU." }
            $p = @([string]$matches[0] -split ',')
            if ($p.Count -ne 4) { throw "GPU idle query schema mismatch." }
            $util = 0; $mem = 0; $temp = 0
            if (-not [int]::TryParse($p[1].Trim(), [ref]$util) -or
                -not [int]::TryParse($p[2].Trim(), [ref]$mem) -or
                -not [int]::TryParse($p[3].Trim(), [ref]$temp) -or
                $util -lt 0 -or $util -gt 100 -or $mem -lt 0) {
                throw "GPU idle query contained invalid values: $($matches[0])"
            }
            $samples += [pscustomobject]@{
                atUtc = [DateTime]::UtcNow.ToString('o')
                gpuUtilizationPercent = $util; memoryUsedMiB = $mem; temperatureC = $temp
            }
        }
        $sorted = @($samples | ForEach-Object { $_.gpuUtilizationPercent } | Sort-Object)
        if ($sorted[3] -gt 5 -or $sorted[6] -gt 20) {
            throw "GPU baseline is busy. Median=$($sorted[3])% Peak=$($sorted[6])%. Close GPU-heavy applications before measuring."
        }
        if (@(Get-Process HairSystem -ErrorAction SilentlyContinue).Count -gt 0) {
            throw "Another HairSystem process is running."
        }
    }
    catch { $reason = $_.Exception.Message }
    finally {
        $status = if ($null -eq $reason -and $samples.Count -eq 7) { "PASS" } else { "FAIL" }
        Write-JsonUtf8NoBom -Path $resultPath -Value ([ordered]@{
            status = $status; label = $Label; formalEvidence = $false
            sampleIntervalSeconds = 5; medianLimitPercent = 5; peakLimitPercent = 20
            samples = @($samples); reason = $reason
        })
    }
    if ($null -ne $reason) { throw "$reason Evidence=$resultPath" }
    Write-Host "GPU idle admission PASS: $resultPath" -ForegroundColor Green
}

function Invoke-FormalStage {
    param([Parameter(Mandatory = $true)][string]$Stage)

    if ($ResumeInterruptedStage) {
        $existing = Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')
        if (@($existing.completedStages) -contains $Stage) {
            $native = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
            & $native --verify-completed-native-stage $Repo $SessionDirectory $Stage
            if ($LASTEXITCODE -ne 0) { throw "Completed stage failed revalidation: $Stage" }
            Write-Host "STAGE REVALIDATED: $Stage" -ForegroundColor Green
            return
        }
    }

    Write-Section -Title "FORMAL 70.32 STAGE: $Stage"
    $stageArguments = @(
        "-NoProfile", "-NonInteractive",
        "-File", $StageRunner, "-Stage", $Stage, "-Repo", $Repo,
        "-OutputRoot", $OutputRoot, "-SessionId", $SessionId, "-Operator", $Operator,
        "-Seeds", $Seeds, "-Repetitions", $Repetitions,
        "-SigningSubjectLike", $SigningSubjectLike, "-SigningStoreScope", $SigningStoreScope
    )
    if ($SigningThumbprint) { $stageArguments += @('-SigningThumbprint',$SigningThumbprint) }
    if ($ArtifactMode -eq 'ApprovedArtifact') { $stageArguments += @('-ArtifactMode',$ArtifactMode,'-ApprovedManifest',$ApprovedManifest,'-ApprovedManifestSha256',$ApprovedManifestSha256) }
    elseif ($ArtifactMode -eq 'LocalResearch') { $stageArguments += @('-ArtifactMode','LocalResearch') }
    Invoke-NativeChecked -FilePath $PowerShellExe -Label ("Formal stage " + $Stage) -Arguments $stageArguments

    $session = Read-JsonFile -Path (Join-Path $SessionDirectory "formal_session.json")
    if ($Stage -notin @("Qualification","ScreeningPair","ScreeningThree") -and @($session.completedStages) -notcontains $Stage) {
        throw "Stage did not enter completedStages: $Stage"
    }
    Write-Host "STAGE VERIFIED: $Stage" -ForegroundColor Green
}

function Approve-HardwareProfile {
    Write-Section -Title "FORMAL 70.32 HARDWARE PROFILE APPROVAL"
    $path = Join-Path $SessionDirectory "environment\hardware_profile.json"
    $profile = Read-JsonFile -Path $path
    if ([string]$profile.status -ne "PENDING_USER_REVIEW") {
        throw "Unexpected hardware profile state: $($profile.status)"
    }
    $powerGuid = Get-ActivePowerSchemeGuid
    if ($powerGuid -ne $ExpectedPowerSchemeGuid) {
        throw "Power scheme changed after Prepare. Observed=$powerGuid"
    }
    if ([string]$profile.gpu -notmatch $ExpectedGpuRegex) {
        throw "Hardware-profile GPU mismatch. Observed=$($profile.gpu)"
    }
    if ([string]$profile.gpuVramSource -ne "nvidia-smi" -or
        [int]$profile.gpuVramMiB -lt $ExpectedVramMinMiB -or
        [int]$profile.gpuVramMiB -gt $ExpectedVramMaxMiB) {
        throw "Formal hardware profile must have valid NVIDIA VRAM evidence."
    }
    if ([string]$profile.displayResolution -ne "1920x1080") {
        throw "Hardware-profile displayResolution must be 1920x1080."
    }
    if ($profile.acPowerRequired -ne $true) {
        throw "Hardware-profile acPowerRequired must remain true."
    }
    Set-JsonProperty -Object $profile -Name "status" -Value "READY"
    Set-JsonProperty -Object $profile -Name "formalRevision" -Value $FormalRevision
    Set-JsonProperty -Object $profile -Name "powerPlanGuid" -Value $ExpectedPowerSchemeGuid
    Set-JsonProperty -Object $profile -Name "powerPlan" -Value "GUID: $ExpectedPowerSchemeGuid (High Performance / SCHEME_MIN)"
    Set-JsonProperty -Object $profile -Name "notes" -Value "70.32 formal host approved by stable power-scheme GUID; localized power-plan display text is non-authoritative."
    Write-JsonUtf8NoBom -Value $profile -Path $path
    $verified = Read-JsonFile -Path $path
    if ([string]$verified.status -ne "READY" -or [string]$verified.powerPlanGuid -ne $ExpectedPowerSchemeGuid) {
        throw "Hardware profile approval did not persist correctly."
    }
    Write-Host "Hardware profile: READY" -ForegroundColor Green
}

function Assert-WindowGuardCount {
    param([Parameter(Mandatory = $true)][int]$ExpectedCount, [string]$Root = $SessionDirectory)

    $files = @(
        Get-ChildItem `
            -LiteralPath $Root `
            -Recurse `
            -File `
            -Filter $GuardEvidenceName `
            -ErrorAction Stop
    )
    if ($files.Count -ne $ExpectedCount) {
        throw "Window Guard count mismatch. Expected=$ExpectedCount Observed=$($files.Count)"
    }
    foreach ($file in $files) {
        $guard = Read-JsonFile -Path $file.FullName
        if ([string]$guard.formalRevision -ne $FormalRevision) {
            throw "Guard formalRevision mismatch: $($file.FullName)"
        }
        if ([string]$guard.guardRevision -ne $GuardRevision) {
            throw "Guard revision mismatch: $($file.FullName)"
        }
        if ([string]$guard.status -ne "PASS") {
            $reason = ""
            if ($guard.PSObject.Properties.Name -contains "failureReason") {
                $reason = [string]$guard.failureReason
            }
            throw "Window Guard did not PASS: $($file.FullName) Reason=$reason"
        }
        if ($guard.viewerExit92RemainsFatal -ne $true) {
            throw "Viewer ExitCode 92 is not preserved as fatal: $($file.FullName)"
        }
        if (@($guard.violations).Count -ne 0) {
            throw "Window Guard recorded a real client/display violation: $($file.FullName)"
        }
        if ([double]$guard.normalShutdownWindowGraceSeconds -ne 2.0) {
            throw "70.32 shutdown grace metadata mismatch: $($file.FullName)"
        }
    }
    Write-Host "Window Guard evidence: PASS $ExpectedCount/$ExpectedCount" -ForegroundColor Green
}

function Assert-FinalEvidence {
    Assert-WindowGuardCount -ExpectedCount 90

    $reportPath = Join-Path $SessionDirectory "report\thesis_statistical_report.json"
    $report = Read-JsonFile -Path $reportPath
    if ([string]$report.formalRevision -ne $FormalRevision) {
        throw "Report formalRevision mismatch. Observed=$($report.formalRevision)"
    }
    if ([string]$report.formalWindowGuard.status -ne "PASS" -or [int]$report.formalWindowGuard.recordCount -ne 90) {
        throw "Report Window Guard audit did not PASS 90/90."
    }

    $gatePath = Join-Path $SessionDirectory "integrity\final_gate.json"
    $gate = Read-JsonFile -Path $gatePath
    if ([string]$gate.executableTopology -ne "single-image-v1") { throw "FinalGate single-image identity missing." }
    if ([string]$gate.status -ne "PASS") {
        throw "FinalGate did not PASS. Observed=$($gate.status)"
    }
    if ([string]$gate.formalRevision -ne $FormalRevision) {
        throw "FinalGate formalRevision mismatch. Observed=$($gate.formalRevision)"
    }
    if ([string]$gate.formalWindowGuard.status -ne "PASS" -or [int]$gate.formalWindowGuard.recordCount -ne 90) {
        throw "FinalGate Window Guard audit did not PASS 90/90."
    }

    $session = Read-JsonFile -Path (Join-Path $SessionDirectory "formal_session.json")
    if ([string]$session.formalRevision -ne $FormalRevision) {
        throw "Session formalRevision mismatch. Observed=$($session.formalRevision)"
    }
    if ([string]$session.executableTopology -ne "single-image-v1" -or $session.viewerSha256 -ine $session.nativeFormalToolSha256) { throw "Final session single-image role mismatch." }
    if ([string]$session.status -ne "FORMAL_COMPLETE_VALID") {
        throw "Session did not reach FORMAL_COMPLETE_VALID. Observed=$($session.status)"
    }
    foreach ($stage in @(
        "Prepare", "Asset", "Pilot", "Quality", "Performance",
        "Determinism", "Soak", "Report", "VerifyBranches", "FinalGate", "Archive"
    )) {
        if (@($session.completedStages) -notcontains $stage) {
            throw "Completed stage missing: $stage"
        }
    }
    if (@($session.completedStages) -contains "Smoke" -or @($session.completedStages) -contains "Qualification") {
        throw "Smoke/Qualification must not enter formal completedStages."
    }

    $archivePath = Join-Path (Join-Path $OutputRoot "archives") "$SessionId.zip"
    $shaPath = "$archivePath.sha256"
    if (-not (Test-Path -LiteralPath $archivePath -PathType Leaf)) {
        throw "Archive is missing: $archivePath"
    }
    if (-not (Test-Path -LiteralPath $shaPath -PathType Leaf)) {
        throw "Archive SHA-256 sidecar is missing: $shaPath"
    }
    $actual = (Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $recorded = (Get-Content -LiteralPath $shaPath -Raw -Encoding ASCII).Trim().ToLowerInvariant()
    if ($recorded -notmatch [regex]::Escape($actual)) {
        throw "Archive SHA-256 mismatch. Actual=$actual Sidecar=$recorded"
    }

    $repoState = Assert-RepositoryState
    Write-Section -Title "THESIS FORMAL 70.32 COMPLETE"
    Write-Host "Commit         : $($repoState.Head)"
    Write-Host "Session ID     : $SessionId"
    Write-Host "Pilot          : 10"
    Write-Host "Quality        : 36"
    Write-Host "Performance    : 36"
    Write-Host "Determinism    : 4"
    Write-Host "Soak           : 4"
    Write-Host "TOTAL          : 90 = 45 B0 + 45 P"
    Write-Host "Window Guard   : PASS 90/90 ($GuardRevision)"
    Write-Host "FinalGate      : PASS"
    Write-Host "Session status : FORMAL_COMPLETE_VALID"
    Write-Host "Archive        : $archivePath"
    Write-Host "Archive SHA256 : $actual"
}

# This record is diagnostic only. It is not permission to start formal measurements.
function Save-OrVerifyQualificationBoundary {
    param(
        [Parameter(Mandatory=$true)][System.Collections.IDictionary]$Identity,
        [Parameter(Mandatory=$true)][string]$Path,
        [switch]$Create,
        [switch]$AllowSessionAdvance
    )
    if ([IO.File]::Exists($Path)) {
        $observed = Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
        foreach ($key in $Identity.Keys) {
            if ($AllowSessionAdvance -and $key -eq 'sessionSha256') { continue }
            if (-not $observed.PSObject.Properties[$key] -or [string]$observed.$key -cne [string]$Identity[$key]) {
                throw "Qualification checkpoint identity changed: $key"
            }
        }
        return
    }
    if (-not $Create) { throw "Qualification checkpoint is missing: $Path" }
    $temporary = "$Path.tmp.$PID.$([guid]::NewGuid().ToString('N'))"
    try {
        [IO.File]::WriteAllText($temporary,($Identity | ConvertTo-Json -Depth 20),(New-Object Text.UTF8Encoding($false)))
        [IO.File]::Move($temporary,$Path)
    } finally {
        if ([IO.File]::Exists($temporary)) { [IO.File]::Delete($temporary) }
    }
}

function Assert-PreparedReadiness {
    param([switch]$QualificationBoundaryOnly)
    $sessionPath = Join-Path $SessionDirectory "formal_session.json"
    $session = Read-JsonFile -Path $sessionPath
    . (Join-Path $Repo 'tools\final_stage\FormalRecovery.ps1')
    Assert-FormalRecoveryImageIdentity -State $session
    $recordedMode=if ($session.PSObject.Properties['artifactMode']) { [string]$session.artifactMode } else { 'LocalBuild' }
    if ($recordedMode -cne $ArtifactMode) { throw 'Cannot change artifact mode for a prepared session.' }
    if ($session.PSObject.Properties['artifactMode'] -and $session.artifactMode -eq 'ApprovedArtifact') {
        . (Join-Path $Repo 'tools\final_stage\FormalApprovedArtifacts.ps1')
        if ($ArtifactMode -ne 'ApprovedArtifact' -or $ApprovedManifestSha256 -ine $session.approvedManifestSha256) { throw 'Resume requires original ApprovedArtifact identity.' }
        $null=Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath (Join-Path $SessionDirectory 'integrity\approved_artifacts.json') -ManifestSha256 $session.approvedManifestSha256 -Commit $session.formalCommit -Tree $session.sourceTreeSha -Revision $FormalRevision -Signer $session.viewerSignatureThumbprint -BuildLogPath (Join-Path $SessionDirectory 'logs\formal_release_build.log')
    } elseif ($ArtifactMode -eq 'ApprovedArtifact') { throw 'Cannot switch artifact mode on resume.' }
    if ($SigningThumbprint -and [string]$session.viewerSignatureThumbprint -ine $SigningThumbprint) { throw 'Prepared session signer differs from the requested signer.' }
    if ([string]$session.formalCommit -ne $ExpectedCommit -or
        [string]$session.formalRevision -ne $FormalRevision -or
        [string]$session.sessionId -ne $SessionId -or
        (([string]$session.status -ne "ASSET_FROZEN") -and (-not $ResumePostprocessing -or [string]$session.status -ne "FORMAL_COMPLETE_VALID")) -or
        (-not $ResumeInterruptedStage -and -not $ResumePostprocessing -and (@($session.completedStages) -join ",") -ne "Prepare,Asset")) {
        throw "Prepared session is not a fresh, matching Prepare/Asset session."
    }
    if (-not $ResumeInterruptedStage -and -not $ResumePostprocessing) { Assert-WindowGuardCount -ExpectedCount 0 }
    $qualificationRoot = Join-Path (Join-Path $OutputRoot "qualification") $SessionId
    $qualificationPath = Join-Path $qualificationRoot "qualification_result.json"
    $qualification = Read-JsonFile -Path $qualificationPath
    if ([string]$qualification.status -ne "PASS" -or $qualification.formalEvidence -ne $false -or
        [string]$qualification.formalCommit -ne $ExpectedCommit -or
        [string]$qualification.sessionId -ne $SessionId) {
        throw "Qualification evidence is incomplete or mismatched."
    }
    # 30 fixed diagnostic runs plus 2, 4 or 6 thermal conditioning runs.
    $guardCount = @(Get-ChildItem -LiteralPath $qualificationRoot -Recurse -File -Filter $GuardEvidenceName).Count
    if ($guardCount -notin @(32,34,36)) { throw "Qualification guard count mismatch: $guardCount" }
    Assert-WindowGuardCount -ExpectedCount $guardCount -Root $qualificationRoot
    $native = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    if ((Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash -ine [string]$session.nativeFormalToolSha256) { throw 'Pinned native executable changed.' }
    Invoke-NativeChecked -FilePath $native -Arguments @('--verify-native-qualification',$Repo,$SessionDirectory,$qualificationRoot) -Label 'Native qualification evidence verification' -TimeoutSeconds 900
    if ((Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash -ine [string]$session.nativeFormalToolSha256) { throw 'Pinned native executable changed during qualification verification.' }
    $viewer = Join-Path $Repo "bin\Release\HairSystem\HairSystem.exe"
    $manifest = Join-Path $SessionDirectory "asset\frozen_asset_manifest.json"
    $profile = Join-Path $SessionDirectory "environment\hardware_profile.json"
    $identity = [ordered]@{
        schema = "hairsystem-preparation-ready-v1"
        status = "READY_FOR_FORMAL"
        formalEvidence = $false
        sessionId = $SessionId
        commit = $ExpectedCommit
        qualificationGuardCount = $guardCount
        qualificationSha256 = (Get-FileHash -LiteralPath $qualificationPath -Algorithm SHA256).Hash.ToLowerInvariant()
        sessionSha256 = (Get-FileHash -LiteralPath $sessionPath -Algorithm SHA256).Hash.ToLowerInvariant()
        viewerSha256 = (Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash.ToLowerInvariant()
        assetManifestSha256 = (Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash.ToLowerInvariant()
        hardwareProfileSha256 = (Get-FileHash -LiteralPath $profile -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    foreach ($key in @("viewerSha256","assetManifestSha256","hardwareProfileSha256")) {
        if ([string]$identity[$key] -ne [string]$session.$key) { throw "Prepared input hash mismatch: $key" }
    }
    # All native qualification and frozen-input checks above must succeed first.
    $checkpointPath = Join-Path $qualificationRoot 'qualification_complete.json'
    $boundary = [ordered]@{
        schema = 'hairsystem-qualification-complete-v1'
        status = 'QUALIFICATION_COMPLETE'
        formalEvidence = $false
        formalRunCountAtQualification = 0
        nativeSha256 = (Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    foreach ($key in $identity.Keys) {
        if ($key -notin @('schema','status','formalEvidence')) { $boundary[$key] = $identity[$key] }
    }
    if ($QualificationBoundaryOnly) {
        if (Test-Path -LiteralPath (Join-Path $qualificationRoot 'preparation_ready.json')) { throw 'Preparation is already finalized.' }
        Save-OrVerifyQualificationBoundary -Identity $boundary -Path $checkpointPath -Create
        Write-Host "QUALIFICATION_COMPLETE: $checkpointPath" -ForegroundColor Green
        return
    }
    if ($PrepareOnly -and -not $QualificationBoundaryOnly) {
        # Record qualification before storage checks; no separate launch.
        Save-OrVerifyQualificationBoundary -Identity $boundary -Path $checkpointPath -Create
        Write-Host "QUALIFICATION_COMPLETE: $checkpointPath" -ForegroundColor Green
    } elseif ($FinalizePreparation -or [IO.File]::Exists($checkpointPath)) {
        Save-OrVerifyQualificationBoundary -Identity $boundary -Path $checkpointPath -AllowSessionAdvance:($ResumeInterruptedStage -or $ResumePostprocessing)
    } elseif (-not ($ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing)) {
        Save-OrVerifyQualificationBoundary -Identity $boundary -Path $checkpointPath -Create
        Write-Host "QUALIFICATION_COMPLETE: $checkpointPath" -ForegroundColor Green
    }
    . (Join-Path $Repo 'tools\final_stage\FormalStorage.ps1')
    if (-not $ResumeInterruptedStage -and -not $ResumePostprocessing) {
        $estimate=Assert-FormalStorageCapacity -OutputRoot $OutputRoot -QualificationRoot $qualificationRoot
        $storagePath=Join-Path $qualificationRoot 'storage_estimate.json'
        if(-not (Test-Path -LiteralPath $storagePath)){Write-JsonUtf8NoBom -Value $estimate -Path $storagePath}
    }
    $readyPath = Join-Path $qualificationRoot "preparation_ready.json"
    if ($ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing) {
        $ready = Read-JsonFile -Path $readyPath
        foreach ($key in $identity.Keys) {
            if (($ResumeInterruptedStage -or $ResumePostprocessing) -and $key -eq 'sessionSha256') { continue }
            if ([string]$ready.$key -ne [string]$identity[$key]) { throw "Preparation identity changed: $key" }
        }
    }
    else {
        if (Test-Path -LiteralPath $readyPath) { throw "Preparation readiness record already exists." }
        Write-JsonUtf8NoBom -Value $identity -Path $readyPath
    }
    Write-Host "READY_FOR_FORMAL: $readyPath" -ForegroundColor Green
}

Assert-PowerShell51
if ($ArtifactMode -eq 'ApprovedArtifact') {
    if (-not $ApprovedManifest -or $ApprovedManifestSha256 -notmatch '^[0-9a-fA-F]{64}$' -or -not $SigningThumbprint) { throw 'ApprovedArtifact requires an independently pinned manifest and explicit signer.' }
    $ApprovedManifest=[IO.Path]::GetFullPath($ApprovedManifest)
} elseif ($ApprovedManifest -or $ApprovedManifestSha256) { throw 'Manifest arguments require ApprovedArtifact mode.' }
if ($ArtifactMode -eq 'LocalResearch' -and $SigningThumbprint) { throw 'LocalResearch requires no signing thumbprint.' }
if ($SigningThumbprint) {
    $SigningThumbprint = ($SigningThumbprint -replace '\s+','').ToUpperInvariant()
    if ($SigningThumbprint -notmatch '^[0-9A-F]{40}$') { throw 'SigningThumbprint must contain exactly 40 hexadecimal characters.' }
}
if (($ScreeningOnly -or $ScreeningFollowup) -and ($QualificationOnly -or $FinalizePreparation -or $ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing -or $RetryQualification -or $ValidateOnly -or ($ScreeningOnly -and $ScreeningFollowup))) { throw 'Screening modes are mutually exclusive with qualification and formal execution.' }
if ($ScreeningOnly -and -not $PrepareOnly) { throw 'ScreeningOnly requires PrepareOnly.' }
if ($ScreeningFollowup -and ($PrepareOnly -or $SyncMain -or [string]::IsNullOrWhiteSpace($SessionId))) { throw 'ScreeningFollowup requires an existing frozen session and no source sync.' }
if ($QualificationOnly -and (-not $PrepareOnly -or $ValidateOnly -or $ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing -or $FinalizePreparation)) {
    throw 'QualificationOnly requires PrepareOnly and cannot enter any formal/resume mode.'
}
if ($FinalizePreparation -and ($PrepareOnly -or $QualificationOnly -or $ValidateOnly -or $ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing -or $RetryQualification -or $SyncMain -or [string]::IsNullOrWhiteSpace($SessionId))) {
    throw 'FinalizePreparation requires the existing SessionId and exact commit; no other mode or source sync.'
}
if ($ResumePostprocessing -and ($PrepareOnly -or $ResumePrepared -or $ResumeInterruptedStage -or $RetryQualification -or $ValidateOnly -or $SyncMain -or [string]::IsNullOrWhiteSpace($SessionId))) { throw 'ResumePostprocessing requires the existing SessionId and exact commit; no other run mode.' }
if (($PrepareOnly -and $ResumePrepared) -or ($ValidateOnly -and ($PrepareOnly -or $ResumePrepared))) {
    throw "ValidateOnly, PrepareOnly and ResumePrepared are mutually exclusive."
}
if ($ResumeInterruptedStage -and ($PrepareOnly -or $ResumePrepared -or $RetryQualification -or $ValidateOnly -or $SyncMain -or [string]::IsNullOrWhiteSpace($SessionId))) { throw 'ResumeInterruptedStage requires the existing SessionId and exact commit; no other run mode.' }
if ($RetryQualification -and (-not $PrepareOnly -or $ResumePrepared -or $ValidateOnly -or [string]::IsNullOrWhiteSpace($SessionId))) {
    throw "RetryQualification requires -PrepareOnly and the exact existing SessionId."
}
if ($ResumePrepared -and [string]::IsNullOrWhiteSpace($SessionId)) {
    throw "ResumePrepared requires the exact prepared SessionId."
}

if (-not (Test-Path -LiteralPath $StageRunner -PathType Leaf)) {
    throw "Formal 70.32 stage runner is missing: $StageRunner"
}
Assert-ScriptParses -Path $PSCommandPath
Assert-ScriptParses -Path $StageRunner

if ($ValidateOnly) {
    Write-Section -Title "FORMAL 70.32 VALIDATE-ONLY"
    $validateArguments = @('-NoProfile','-NonInteractive','-File',$StageRunner,'-Stage','Asset','-Repo',$Repo,'-OutputRoot',$OutputRoot,'-Operator',$Operator,'-Seeds',$Seeds,'-Repetitions',$Repetitions,'-SigningSubjectLike',$SigningSubjectLike,'-SigningStoreScope',$SigningStoreScope,'-ValidateTransformOnly')
    if ($SigningThumbprint) { $validateArguments += @('-SigningThumbprint',$SigningThumbprint) }
    if ($ArtifactMode -eq 'ApprovedArtifact') { $validateArguments += @('-ArtifactMode',$ArtifactMode,'-ApprovedManifest',$ApprovedManifest,'-ApprovedManifestSha256',$ApprovedManifestSha256) }
    elseif ($ArtifactMode -eq 'LocalResearch') { $validateArguments += @('-ArtifactMode','LocalResearch') }
    & $PowerShellExe @validateArguments
    if ($LASTEXITCODE -ne 0) {
        throw "Formal 70.32 runtime transformation validation failed. ExitCode=$LASTEXITCODE"
    }
    Write-Host "Formal 70.32 parser/runtime validation: PASS" -ForegroundColor Green
    exit 0
}

if ([string]::IsNullOrWhiteSpace($ExpectedCommit)) {
    throw "Real formal execution requires -ExpectedCommit with the exact 40-character Main SHA."
}
if ($null -eq (Get-Command git.exe -ErrorAction SilentlyContinue)) {
    throw "git.exe was not found."
}

# Source sync is explicit and never part of a qualification retry or resume.
if ($SyncMain) {
    if ($ResumePrepared -or $RetryQualification) { throw "Do not synchronize source during a pinned-session resume." }
    Invoke-NativeChecked -FilePath "git.exe" -Arguments @("-C", $Repo, "fetch", "origin", "--prune") -Label "Fetch origin"
    Invoke-NativeChecked -FilePath "git.exe" -Arguments @("-C", $Repo, "checkout", "main") -Label "Checkout main"
    Invoke-NativeChecked -FilePath "git.exe" -Arguments @("-C", $Repo, "pull", "--ff-only", "origin", "main") -Label "Fast-forward main"
}
$repoState = Assert-RepositoryState
Write-Host "Formal commit: $($repoState.Head)" -ForegroundColor Green
. (Join-Path $Repo 'tools\final_stage\Read-CodeIntegrityEvidence.ps1')
# The base runner checks the actual selected certificate before building.
# This early check records the host state without launching the image.
Assert-HairSystemFormalPolicyAssessment (Get-HairSystemFormalPolicyAssessment -ArtifactMode $ArtifactMode -SmartAppControlState (Get-HairSystemSmartAppControlState))

# Verify publisher artifact before host qualification for a fresh deployment.
if ($ArtifactMode -eq 'ApprovedArtifact' -and -not ($ResumePrepared -or $ResumeInterruptedStage -or $ResumePostprocessing -or $RetryQualification -or $FinalizePreparation -or $ScreeningFollowup)) {
    . (Join-Path $Repo 'tools\final_stage\FormalApprovedArtifacts.ps1')
    $treeLines=@(& git.exe -C $Repo rev-parse 'HEAD^{tree}')
    if ($LASTEXITCODE -ne 0 -or $treeLines.Count -ne 1) { throw 'Cannot verify source tree for approved release.' }
    $approvedInput=Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath $ApprovedManifest -ManifestSha256 $ApprovedManifestSha256 -Commit $ExpectedCommit -Tree ($treeLines[0].Trim()) -Revision $FormalRevision -Signer $SigningThumbprint
    Write-Host "APPROVED_ARTIFACT_PRECHECK: SHA256=$($approvedInput.viewerSha256); execution permission not yet verified."
}
Assert-FormalHost

if ([string]::IsNullOrWhiteSpace($SessionId)) {
    $SessionId = "thesis_7032_{0}" -f (Get-Date -Format "yyyyMMdd_HHmmss_fff")
}
if ($SessionId -notmatch "^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}$" -or $SessionId.EndsWith(".") -or $SessionId -match "^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)") {
    throw "SessionId contains unsupported characters: $SessionId"
}
$SessionDirectory = Join-Path (Join-Path $OutputRoot "sessions") $SessionId
$lockDirectory = Join-Path $OutputRoot 'session_locks'
New-Item -ItemType Directory -Path $lockDirectory -Force | Out-Null
$sessionLock = $null
try {
try {
    $sessionLock = [IO.File]::Open((Join-Path $lockDirectory ($SessionId+'.lock')),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
} catch { throw "Cannot acquire exclusive formal session lock: $SessionId. $($_.Exception.Message)" }
if ($ScreeningFollowup) {
    $existing=Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')
    if (-not $existing.PSObject.Properties['executableTopology'] -or $existing.executableTopology -cne 'single-image-v1' -or $existing.viewerSha256 -ine $existing.nativeFormalToolSha256) { throw 'Single-image session identity required.' }
    if ($existing.formalCommit -cne $ExpectedCommit -or $existing.formalRevision -cne $FormalRevision -or $existing.artifactMode -cne $ArtifactMode -or $existing.status -cne 'ASSET_FROZEN' -or (@($existing.completedStages) -join ',') -cne 'Prepare,Asset') { throw 'Screening requires the original frozen session before formal measurements.' }
    Assert-WindowGuardCount -ExpectedCount 0
    Assert-IdleMeasurementHost -Label 'screening-followup'
    Invoke-FormalStage -Stage 'ScreeningThree'
    Assert-WindowGuardCount -ExpectedCount 0
    Write-Host 'SCREENING_THREE_COMPLETE: six diagnostic runs, no formal evidence.'
    return
}
if ($FinalizePreparation) {
    # Revalidate existing qualification; never run Prepare, Asset, Qualification or Pilot here.
    Assert-PreparedReadiness
    return
}
if ($RetryQualification) {
    $existing = Read-JsonFile -Path (Join-Path $SessionDirectory "formal_session.json")
    if (-not $existing.PSObject.Properties['executableTopology'] -or $existing.executableTopology -cne 'single-image-v1' -or $existing.viewerSha256 -ine $existing.nativeFormalToolSha256) { throw 'Single-image session identity required; start a new session.' }
    if ([string]$existing.formalCommit -cne $ExpectedCommit -or [string]$existing.formalRevision -ne $FormalRevision -or [string]$existing.status -ne "ASSET_FROZEN" -or (@($existing.completedStages) -join ',') -ne 'Prepare,Asset') { throw "Retry requires an intact frozen session with no formal measurement." }
    Assert-WindowGuardCount -ExpectedCount 0
    $qualificationRoot = Join-Path (Join-Path $OutputRoot 'qualification') $SessionId
    if (Test-Path -LiteralPath (Join-Path $qualificationRoot 'preparation_ready.json')) { throw 'Readiness already recorded; use ResumePrepared.' }
    $priorResult=Join-Path $qualificationRoot 'qualification_result.json'
    if (Test-Path -LiteralPath $priorResult) {
        $prior=Read-JsonFile -Path $priorResult
        if ($prior.status -eq 'PASS') {
            # A previous storage or final readiness check can fail after every
            # qualification run has passed. Revalidate, do not repeat captures.
            Assert-PreparedReadiness -QualificationBoundaryOnly:$QualificationOnly
            return
        }
    }
    if (Test-Path -LiteralPath (Join-Path $qualificationRoot 'qualification_complete.json')) { throw 'Previously completed qualification is damaged; preserve its evidence and investigate.' }
    $retryRoot = Join-Path (Join-Path $OutputRoot 'qualification_attempts') $SessionId
    New-Item -ItemType Directory -Path $retryRoot -Force | Out-Null
    if (Test-Path -LiteralPath $qualificationRoot) {
        $previous = Join-Path $retryRoot ((Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N'))
        Move-Item -LiteralPath $qualificationRoot -Destination $previous -ErrorAction Stop
        Write-Host "Prior qualification attempt retained: $previous"
    }
    Assert-IdleMeasurementHost -Label "qualification retry"
    Invoke-FormalStage -Stage "Qualification"
    Assert-PreparedReadiness -QualificationBoundaryOnly:$QualificationOnly
    return
}
elseif ($ResumePostprocessing) {
    Assert-PreparedReadiness
    Assert-WindowGuardCount -ExpectedCount 90
    . (Join-Path $Repo 'tools\final_stage\FormalRecovery.ps1')
    $native=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    foreach($stage in @('Pilot','Quality','Performance','Determinism','Soak')){
        & $native --verify-completed-native-stage $Repo $SessionDirectory $stage
        if($LASTEXITCODE -ne 0){throw "Measurement stage failed revalidation: $stage"}
    }
    Reset-InterruptedFormalPostprocessing -SessionDirectory $SessionDirectory -OutputRoot $OutputRoot -SessionId $SessionId
}
elseif ($ResumeInterruptedStage) {
    Assert-PreparedReadiness
    $native = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    . (Join-Path $Repo 'tools\final_stage\FormalRecovery.ps1')
    $state = Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')
    $next = Get-InterruptedFormalStage -Completed @($state.completedStages)
    # Verify each completed stage before touching partial evidence.
    foreach ($stage in @($state.completedStages | Where-Object { $_ -in @('Pilot','Quality','Performance','Determinism','Soak') })) {
        & $native --verify-completed-native-stage $Repo $SessionDirectory $stage
        if ($LASTEXITCODE -ne 0) { throw "Prior stage invalid: $stage" }
    }
    $attempt = Move-InterruptedFormalStage -SessionDirectory $SessionDirectory -OutputRoot $OutputRoot -SessionId $SessionId -Stage $next
    if ($attempt) { Write-Host "Interrupted stage preserved: $attempt" }
    Write-Host "Resume at $next (entire interrupted stage, original pair order)."
}
elseif ($ResumePrepared) {
    Assert-PreparedReadiness
}
else {
if (Test-Path -LiteralPath $SessionDirectory) {
    throw "Formal session already exists; evidence overwrite is forbidden: $SessionDirectory"
}

Write-Section -Title "NEW THESIS FORMAL 70.32 SESSION"
Write-Host "Session ID : $SessionId"
Write-Host "Commit     : $($repoState.Head)"
Write-Host "Run budget : 90 = 45 B0 + 45 P"

Invoke-FormalStage -Stage "Prepare"
$prepared = Read-JsonFile -Path (Join-Path $SessionDirectory "formal_session.json")
if ([string]$prepared.formalRevision -ne $FormalRevision) {
    throw "Prepare created the wrong formalRevision. Observed=$($prepared.formalRevision)"
}
if ([int]$prepared.expectedFormalRunCount -ne 90 -or [int]$prepared.expectedMethodRunCount -ne 45) {
    throw "Prepare run-budget mismatch."
}
if ($prepared.formalSmokeIncluded -ne $false) {
    throw "Prepare unexpectedly included Smoke."
}

Approve-HardwareProfile
Invoke-FormalStage -Stage "Asset"
Assert-WindowGuardCount -ExpectedCount 0
if ($ScreeningOnly) {
    Assert-IdleMeasurementHost -Label 'screening-pair'
    Invoke-FormalStage -Stage 'ScreeningPair'
    Assert-WindowGuardCount -ExpectedCount 0
    Write-Host 'SCREENING_PAIR_COMPLETE: two diagnostic runs, no formal evidence.'
    return
}
Assert-IdleMeasurementHost -Label "qualification"
Invoke-FormalStage -Stage "Qualification"
Assert-PreparedReadiness -QualificationBoundaryOnly:$QualificationOnly
if ($PrepareOnly) { return }
}

if (-not $ResumePostprocessing) {
Assert-IdleMeasurementHost -Label "formal"
Invoke-FormalStage -Stage "Pilot"
if (-not $ResumeInterruptedStage -or (Get-FormalCompletedRunCount -Completed @((Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')).completedStages)) -eq 10) { Assert-WindowGuardCount -ExpectedCount 10 }

Invoke-FormalStage -Stage "Quality"
if (-not $ResumeInterruptedStage -or (Get-FormalCompletedRunCount -Completed @((Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')).completedStages)) -eq 46) { Assert-WindowGuardCount -ExpectedCount 46 }

Invoke-FormalStage -Stage "Performance"
if (-not $ResumeInterruptedStage -or (Get-FormalCompletedRunCount -Completed @((Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')).completedStages)) -eq 82) { Assert-WindowGuardCount -ExpectedCount 82 }

Invoke-FormalStage -Stage "Determinism"
if (-not $ResumeInterruptedStage -or (Get-FormalCompletedRunCount -Completed @((Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')).completedStages)) -eq 86) { Assert-WindowGuardCount -ExpectedCount 86 }

Invoke-FormalStage -Stage "Soak"
if (-not $ResumeInterruptedStage -or (Get-FormalCompletedRunCount -Completed @((Read-JsonFile -Path (Join-Path $SessionDirectory 'formal_session.json')).completedStages)) -eq 90) { Assert-WindowGuardCount -ExpectedCount 90 }

}
Invoke-FormalStage -Stage "Report"
Invoke-FormalStage -Stage "VerifyBranches"
Invoke-FormalStage -Stage "FinalGate"
Invoke-FormalStage -Stage "Archive"

Assert-FinalEvidence
} finally { if ($null -ne $sessionLock) { $sessionLock.Dispose() } }
