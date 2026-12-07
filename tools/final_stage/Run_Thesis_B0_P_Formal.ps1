param(
    [ValidateSet(
        "Prepare",
        "Asset",
        "Smoke",
        "Pilot",
        "Quality",
        "Performance",
        "Determinism",
        "Soak",
        "Report",
        "VerifyBranches",
        "FinalGate",
        "Archive",
        "ScreeningPair",
        "ScreeningThree"
    )]
    [string]$Stage = "Prepare",
    [string]$Repo = "C:\Users\kyose\source\repos\HairSystem",
    [string]$OutputRoot = "C:\HairSystemFormalResults",
    [string]$SessionId = "",
    [string]$Operator = "kyose",
    [string]$Seeds = "1",
    [ValidateRange(1, 100)]
    [int]$Repetitions = 1,
    [string]$SigningSubjectLike = "HairSystem Internal Test Signing",
    [ValidateSet("CurrentUser","LocalMachine")]
    [string]$SigningStoreScope = "CurrentUser",
    [string]$SigningThumbprint = "",
    [ValidateSet('LocalBuild','ApprovedArtifact','LocalResearch')][string]$ArtifactMode = 'LocalBuild',
    [string]$ApprovedManifest = "",
    [string]$ApprovedManifestSha256 = ""
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

# ----------------------------------------------------------------------
# Formal child-process text encoding contract.
#
# Windows PowerShell 5.1 and localized Windows utilities such as
# powercfg.exe can otherwise disagree about the inherited console code page.
# The thesis runner uses UTF-8 end-to-end so native subprocess
# readers decode exactly the bytes emitted by native child processes.  This is
# an execution-environment fix only: it does not change B0/P physics, workload,
# thresholds, run counts, or evidence semantics.
# ----------------------------------------------------------------------
$FormalUtf8NoBom = New-Object System.Text.UTF8Encoding($false)
[Console]::OutputEncoding = $FormalUtf8NoBom
$OutputEncoding = $FormalUtf8NoBom
$env:HAIRGPU_FORMAL_TEXT_ENCODING = "utf-8"

$ChcpPath = Join-Path $env:SystemRoot "System32\chcp.com"
if (Test-Path -LiteralPath $ChcpPath -PathType Leaf) {
    & $ChcpPath 65001 | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Could not activate UTF-8 console code page 65001 for formal child-process I/O."
    }
}

$Repo = [IO.Path]::GetFullPath($Repo)
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
. (Join-Path $Repo "tools\final_stage\Invoke-HairSystemNativeProcess.ps1")
. (Join-Path $Repo "tools\final_stage\FormalApprovedArtifacts.ps1")
. (Join-Path $Repo "tools\final_stage\Read-CodeIntegrityEvidence.ps1")
. (Join-Path $Repo "tools\final_stage\Resolve-HairSystemMSBuild.ps1")
if ($ArtifactMode -eq 'ApprovedArtifact') {
    if (-not $ApprovedManifest -or $ApprovedManifestSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$') { throw 'Explicit authorized manifest/hash/signer required.' }
} elseif ($ApprovedManifest -or $ApprovedManifestSha256) { throw 'Manifest arguments require ApprovedArtifact mode.' }
if ($ArtifactMode -eq 'LocalResearch' -and $SigningThumbprint) { throw 'LocalResearch requires no signing thumbprint.' }
$SessionsRoot = Join-Path $OutputRoot "sessions"
$CurrentSessionPointer = Join-Path $OutputRoot "CURRENT_SESSION.txt"
$ExpectedRemotePattern = "MKyosei2/HairSystem"
$ReducedSamplingPolicy = "paired-thesis-100-v1"
$ExpectedReducedSeeds = "1"
$ExpectedReducedRepetitions = 1

# ----------------------------------------------------------------------
# Host guard for the real ExitCode=92 failure observed during unattended
# Quality execution.  The Viewer keeps its fail-closed resolution check;
# this runner prevents ordinary Windows idle/display power management from
# causing the resize in the first place and verifies 1920x1080 before every
# measurement matrix.
# ----------------------------------------------------------------------

if (-not ("HairGpuFormalExecutionState" -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class HairGpuFormalExecutionState
{
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern uint SetThreadExecutionState(uint esFlags);
}
"@
}

function Get-ActivePowerSchemeIdentity {
    $raw = (& powercfg.exe /GETACTIVESCHEME | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) {
        throw "Could not query the active Windows power scheme."
    }

    $match = [regex]::Match(
        $raw,
        '(?i)\b[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\b'
    )
    if (-not $match.Success) {
        throw "Could not parse the active Windows power-scheme GUID. Raw=$raw"
    }

    return [PSCustomObject]@{
        Guid = $match.Value.ToLowerInvariant()
        Raw = $raw
    }
}

function Assert-FormalHighPerformancePowerScheme {
    $identity = Get-ActivePowerSchemeIdentity
    $highPerformanceGuid = "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c"

    if ($identity.Guid -ne $highPerformanceGuid) {
        throw "Formal High Performance power scheme is not active. ExpectedGuid=$highPerformanceGuid ObservedGuid=$($identity.Guid) Raw=$($identity.Raw)"
    }

    return $identity
}

function Enter-FormalHostGuard {
    [uint32]$ES_CONTINUOUS = 2147483648
    [uint32]$ES_SYSTEM_REQUIRED = 0x00000001
    [uint32]$ES_DISPLAY_REQUIRED = 0x00000002
    [uint32]$flags = $ES_CONTINUOUS -bor $ES_SYSTEM_REQUIRED -bor $ES_DISPLAY_REQUIRED

    $result = [HairGpuFormalExecutionState]::SetThreadExecutionState($flags)
    if ($result -eq 0) {
        throw "SetThreadExecutionState failed. Formal display/sleep guard is unavailable."
    }

    # Read-only power-plan validation: never change Windows settings.
    # Validate by GUID, not by the localized display name.  The native runtime
    # still records the localized name as evidence, but pass/fail of this host
    # guard is language-independent.
    $activeScheme = Assert-FormalHighPerformancePowerScheme
    Write-Host "Formal power scheme GUID: $($activeScheme.Guid)"
}

function Exit-FormalHostGuard {
    [uint32]$ES_CONTINUOUS = 2147483648
    [void][HairGpuFormalExecutionState]::SetThreadExecutionState($ES_CONTINUOUS)
}

function Get-PrimaryDisplayResolution {
    Add-Type -AssemblyName System.Windows.Forms
    $bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    return [PSCustomObject]@{
        Width = [int]$bounds.Width
        Height = [int]$bounds.Height
        Text = "{0}x{1}" -f $bounds.Width, $bounds.Height
    }
}

function Assert-FormalDisplayResolution {
    param([Parameter(Mandatory = $true)]$Session)

    $display = Get-PrimaryDisplayResolution
    if ($display.Width -ne 1920 -or $display.Height -ne 1080) {
        $diagnostic = [ordered]@{
            schema = "hairgpu-formal-display-guard-v1"
            status = "FAIL"
            expected = "1920x1080"
            observed = $display.Text
            stage = $Stage
            capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
            reason = "Primary display resolution changed before formal matrix launch."
        }
        Write-JsonFile -Value $diagnostic -Path (
            Join-Path $Session.Directory "environment\display_guard_last.json"
        )
        throw "Formal primary display resolution must be 1920x1080. Observed=$($display.Text)"
    }

    $diagnostic = [ordered]@{
        schema = "hairgpu-formal-display-guard-v1"
        status = "PASS"
        expected = "1920x1080"
        observed = $display.Text
        stage = $Stage
        systemSleepGuard = $true
        displaySleepGuard = $true
        powerScheme = (& powercfg.exe /getactivescheme | Out-String).Trim()
        capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
    }
    Write-JsonFile -Value $diagnostic -Path (
        Join-Path $Session.Directory "environment\display_guard_last.json"
    )
}

function Invoke-NativeChecked {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][AllowEmptyCollection()][AllowEmptyString()][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$Label,
        [string]$WorkingDirectory = "",
        [int]$TimeoutSeconds = 0
    )
    if (-not $WorkingDirectory) { $WorkingDirectory = $Repo }
    $root = Join-Path (Join-Path $OutputRoot "process_logs") ("stage_" + $PID)
    [void](Invoke-HairSystemNativeProcess -FilePath $FilePath -Arguments $Arguments `
        -Label $Label -EvidenceRoot $root -WorkingDirectory $WorkingDirectory -TimeoutSeconds $TimeoutSeconds)
}

function Get-MSBuildPath {
    return (Resolve-HairSystemMSBuild)
}

function Get-SignToolPath {
    $direct = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($null -ne $direct) {
        return $direct.Source
    }

    $roots = @(
        "${env:ProgramFiles(x86)}\Windows Kits\10\bin",
        "$env:ProgramFiles\Windows Kits\10\bin"
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_) }

    foreach ($root in $roots) {
        $candidate = Get-ChildItem `
            -LiteralPath $root `
            -Recurse `
            -Filter signtool.exe `
            -File `
            -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\signtool\.exe$' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1

        if ($null -ne $candidate) {
            return $candidate.FullName
        }
    }

    throw "signtool.exe was not found. Install the Windows SDK / Visual Studio signing tools."
}

function Get-CertificateEkuOidValues {
    param(
        [Parameter(Mandatory = $true)]
        $Certificate
    )

    $values = @()

    foreach ($eku in @($Certificate.EnhancedKeyUsageList)) {
        if ($null -eq $eku) {
            continue
        }

        # Windows PowerShell 5.1 normally exposes EnhancedKeyUsageList items
        # as System.Security.Cryptography.Oid objects with a direct Value
        # property.  Other PowerShell/.NET combinations can expose a wrapper
        # whose ObjectId property contains the Oid.  Resolve both shapes
        # without touching a missing property under Set-StrictMode.
        $directValueProperty = $eku.PSObject.Properties["Value"]
        if (
            $null -ne $directValueProperty -and
            -not [string]::IsNullOrWhiteSpace([string]$directValueProperty.Value)
        ) {
            $values += [string]$directValueProperty.Value
            continue
        }

        $objectIdProperty = $eku.PSObject.Properties["ObjectId"]
        if ($null -ne $objectIdProperty -and $null -ne $objectIdProperty.Value) {
            $objectId = $objectIdProperty.Value

            # Windows PowerShell 5.1 can expose
            # EnhancedKeyUsageRepresentation.ObjectId as the OID string itself.
            if (
                $objectId -is [string] -and
                -not [string]::IsNullOrWhiteSpace([string]$objectId)
            ) {
                $values += [string]$objectId
                continue
            }

            $nestedValueProperty = $objectId.PSObject.Properties["Value"]
            if (
                $null -ne $nestedValueProperty -and
                -not [string]::IsNullOrWhiteSpace([string]$nestedValueProperty.Value)
            ) {
                $values += [string]$nestedValueProperty.Value
                continue
            }
        }

        throw "Unsupported EnhancedKeyUsageList item type: $($eku.GetType().FullName)"
    }

    return @($values)
}

function Get-FormalSigningCertificate {
    param([string]$ExpectedThumbprint = $SigningThumbprint)
    $store = "Cert:\$SigningStoreScope\My"
    $selectedThumbprint = ($ExpectedThumbprint -replace '\s+','').ToUpperInvariant()
    if ($selectedThumbprint -and $selectedThumbprint -notmatch '^[0-9A-F]{40}$') { throw 'SigningThumbprint must contain exactly 40 hexadecimal characters.' }
    $cert = Get-ChildItem -Path $store -ErrorAction Stop |
        Where-Object {
            (
                ($selectedThumbprint -and $_.Thumbprint -ieq $selectedThumbprint) -or
                (-not $selectedThumbprint -and ($_.Subject -like "*$SigningSubjectLike*" -or $_.FriendlyName -like "*$SigningSubjectLike*"))
            ) -and
            $_.HasPrivateKey -and
            (Get-Date) -ge $_.NotBefore -and
            (Get-Date) -le $_.NotAfter -and
            @(Get-CertificateEkuOidValues -Certificate $_) -contains '1.3.6.1.5.5.7.3.3'
        } |
        Sort-Object NotAfter -Descending |
        Select-Object -First 1

    if ($null -eq $cert) {
        throw @"
Formal signing certificate was not found in $store.

Required thumbprint (if provided): $selectedThumbprint
Otherwise required subject/friendly-name: $SigningSubjectLike

Use an existing authorized code-signing certificate in the selected store. A valid signature alone does not grant execution permission.
Do not disable Windows App Control / Code Integrity.
"@
    }

    $ekuOids = @(Get-CertificateEkuOidValues -Certificate $cert)
    if ($ekuOids -notcontains "1.3.6.1.5.5.7.3.3") {
        throw "Formal signing certificate does not contain the Code Signing EKU. Thumbprint=$($cert.Thumbprint)"
    }

    return $cert
}

function Assert-FormalSigningReady {
    param([string]$ExpectedThumbprint = $SigningThumbprint)
    $signScript = Join-Path $Repo "tools\signing\Sign-HairSystemBuild.ps1"
    if (-not (Test-Path -LiteralPath $signScript -PathType Leaf)) {
        throw "Formal signing script is missing: $signScript"
    }

    $signtool = Get-SignToolPath
    $cert = Get-FormalSigningCertificate -ExpectedThumbprint $ExpectedThumbprint
    Assert-HairSystemFormalPolicyAssessment (Get-HairSystemFormalPolicyAssessment -ArtifactMode LocalBuild -SmartAppControlState (Get-HairSystemSmartAppControlState) -SignerKnown $true -SelfIssued ($cert.Subject -eq $cert.Issuer))

    Write-Host ""
    Write-Host "============================================================"
    Write-Host "FORMAL CODE SIGNING PREFLIGHT"
    Write-Host "============================================================"
    Write-Host "SignTool   : $signtool"
    Write-Host "Certificate: $($cert.Subject)"
    Write-Host "Thumbprint : $($cert.Thumbprint)"
    Write-Host "Store      : $SigningStoreScope\My"
    Write-Host "Valid until: $($cert.NotAfter.ToString('o'))"
    Write-Host "Status     : SIGNING_MATERIAL_READY (execution permission not certified)"
    Write-Host "============================================================"

    return [PSCustomObject]@{
        SignTool = $signtool
        Certificate = $cert
        SignScript = $signScript
    }
}

function Get-NativeErrorCode {
    param([Parameter(Mandatory = $true)]$Exception)

    $cursor = $Exception
    while ($null -ne $cursor) {
        if ($cursor.PSObject.Properties.Name -contains "NativeErrorCode") {
            try {
                return [int]$cursor.NativeErrorCode
            }
            catch {
            }
        }
        $cursor = $cursor.InnerException
    }
    return $null
}

function Invoke-ViewerExecutionPolicyProbe {
    param(
        [Parameter(Mandatory = $true)][string]$Viewer,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$Label,
        [Parameter(Mandatory = $true)]$Session,
        [ValidateRange(1, 600)]
        [int]$TimeoutSeconds = 180
    )

    Write-Host ""
    Write-Host "============================================================"
    Write-Host "[RUN] $Label"
    Write-Host "============================================================"

    try {
        $process = Start-Process `
            -FilePath $Viewer `
            -ArgumentList $Arguments `
            -WorkingDirectory (Split-Path -Parent $Viewer) `
            -PassThru `
            -ErrorAction Stop

        $exited = $process.WaitForExit($TimeoutSeconds * 1000)
        if (-not $exited) {
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
            throw "$Label timed out after $TimeoutSeconds seconds."
        }

        $process.Refresh()
        if ($process.ExitCode -ne 0) {
            throw "$Label failed. ExitCode=$($process.ExitCode)"
        }

        Write-Host "[PASS] $Label"
    }
    catch {
        $nativeCode = Get-NativeErrorCode -Exception $_.Exception
        $failure = [ordered]@{
            schema = "hairgpu-formal-execution-policy-failure-v1"
            status = "FAIL"
            label = $Label
            viewer = $Viewer
            arguments = $Arguments
            nativeErrorCode = $nativeCode
            exceptionType = $_.Exception.GetType().FullName
            message = $_.Exception.Message
            capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
        }
        Write-JsonFile `
            -Value $failure `
            -Path (Join-Path $Session.Directory "integrity\formal_signing_failure.json")

        if ($nativeCode -eq 4551 -or $_.Exception.Message -match "4551") {
            throw @"
Windows App Control / Code Integrity still blocked the signed HairSystem.exe (WinError 4551).

The formal runner did NOT disable or bypass the policy.
The configured signing certificate must be permitted by the machine's App Control policy.
Evidence:
$(Join-Path $Session.Directory "integrity\formal_signing_failure.json")
"@
        }

        throw
    }
}

function Assert-ViewerSignatureInvariant {
    param(
        [Parameter(Mandatory = $true)]$Session,
        [Parameter(Mandatory = $true)][string]$Viewer
    )

    $signature = Get-AuthenticodeSignature -LiteralPath $Viewer
    if ($ArtifactMode -eq 'LocalResearch') {
        if ($Session.Value.viewerSigningRequired -ne $false -or $Session.Value.viewerSignatureStatus -ne 'NotSigned' -or $Session.Value.viewerSignatureThumbprint -ne '' -or $signature.Status -ne 'NotSigned') { throw 'LocalResearch Viewer identity mismatch.' }
    } else {
    if ($signature.Status -ne "Valid") {
        throw "Viewer Authenticode signature is no longer Valid. Status=$($signature.Status)"
    }
    if ($null -eq $signature.SignerCertificate) {
        throw "Viewer signature has no signer certificate."
    }

    $expectedThumbprint = ([string]$Session.Value.viewerSignatureThumbprint).ToUpperInvariant()
    $observedThumbprint = ([string]$signature.SignerCertificate.Thumbprint).ToUpperInvariant()
    if ($expectedThumbprint -ne $observedThumbprint) {
        throw "Viewer signer changed after Asset freeze. Expected=$expectedThumbprint Observed=$observedThumbprint"
    }

    }
    $evidencePath = Join-Path $Session.Directory "integrity\formal_signing.json"
    if (-not (Test-Path -LiteralPath $evidencePath -PathType Leaf)) {
        throw "Formal signing evidence is missing: $evidencePath"
    }
    $evidenceHash = (
        Get-FileHash -LiteralPath $evidencePath -Algorithm SHA256
    ).Hash.ToLowerInvariant()
    if ($evidenceHash -ne ([string]$Session.Value.signingEvidenceSha256).ToLowerInvariant()) {
        throw "Formal signing evidence changed after it was frozen."
    }
}

function Read-JsonFile {
    param([Parameter(Mandatory = $true)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "JSON file is missing: $Path"
    }
    return Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
}

function Write-JsonFile {
    param(
        [Parameter(Mandatory = $true)]$Value,
        [Parameter(Mandatory = $true)][string]$Path
    )
    $parent = Split-Path -Parent $Path
    New-Item -ItemType Directory -Path $parent -Force | Out-Null
    $temporary = "$Path.tmp.$PID.$([guid]::NewGuid().ToString('N'))"
    $Value | ConvertTo-Json -Depth 30 |
        Set-Content -LiteralPath $temporary -Encoding UTF8
    if ([IO.File]::Exists($Path)) {
        $backup = "$Path.previous.$([guid]::NewGuid().ToString('N'))"
        [IO.File]::Replace($temporary, $Path, $backup)
        Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
    }
    else { [IO.File]::Move($temporary, $Path) }
}

function Set-ObjectProperty {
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

function Get-RepositoryIdentity {
    if (-not (Test-Path -LiteralPath $Repo -PathType Container)) {
        throw "Repository was not found: $Repo"
    }
    $inside = (& git.exe -C $Repo rev-parse --is-inside-work-tree | Out-String).Trim()
    if ($inside -ne "true") {
        throw "Not a Git worktree: $Repo"
    }
    $branch = (& git.exe -C $Repo branch --show-current | Out-String).Trim()
    $head = (& git.exe -C $Repo rev-parse HEAD | Out-String).Trim().ToLowerInvariant()
    $tree = (& git.exe -C $Repo rev-parse "HEAD^{tree}" | Out-String).Trim().ToLowerInvariant()
    $origin = (& git.exe -C $Repo remote get-url origin | Out-String).Trim()
    if ($branch -ne "main") {
        throw "Formal experiment requires the existing main branch. Current=$branch"
    }
    if ($origin -notmatch $ExpectedRemotePattern) {
        throw "Unexpected Git remote: $origin"
    }
    if ($head -notmatch "^[0-9a-f]{40}$") {
        throw "Could not resolve a valid 40-character HEAD SHA."
    }
    return [PSCustomObject]@{
        Branch = $branch
        Head = $head
        Tree = $tree
        Origin = $origin
    }
}

function Assert-CleanWorktree {
    $dirty = (& git.exe -C $Repo status --porcelain --untracked-files=all | Out-String).Trim()
    if ($dirty) {
        Write-Host $dirty
        throw "Formal execution requires a clean worktree. Commit the fixes on main first."
    }
}

function Save-LocalBranchInventory {
    param([Parameter(Mandatory = $true)][string]$Path)
    $rows = @(
        & git.exe -C $Repo for-each-ref `
            "--format=%(refname)`t%(objectname)" `
            refs/heads
    )
    if ($LASTEXITCODE -ne 0) {
        throw "Could not read the local branch inventory."
    }
    $rows | Sort-Object | Set-Content -LiteralPath $Path -Encoding UTF8
}

function Get-DirectoryDigest {
    param([Parameter(Mandatory = $true)][string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "Directory is missing: $Path"
    }
    $rootPath = [IO.Path]::GetFullPath($Path)
    $records = foreach (
        $file in Get-ChildItem -LiteralPath $rootPath -File -Recurse | Sort-Object FullName
    ) {
        $relative = $file.FullName.Substring($rootPath.Length).TrimStart('\', '/')
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        "$relative`t$($file.Length)`t$hash"
    }
    $temporary = Join-Path $env:TEMP "hairgpu_tree_$PID.txt"
    try {
        $records | Set-Content -LiteralPath $temporary -Encoding UTF8
        return (Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    finally {
        Remove-Item -LiteralPath $temporary -Force -ErrorAction SilentlyContinue
    }
}

function Resolve-SessionDirectory {
    if ($SessionId) {
        return Join-Path $SessionsRoot $SessionId
    }
    if (-not (Test-Path -LiteralPath $CurrentSessionPointer -PathType Leaf)) {
        throw "No current session is recorded. Run Stage=Prepare first or pass -SessionId."
    }
    $resolvedId = (Get-Content -LiteralPath $CurrentSessionPointer -Raw).Trim()
    if (-not $resolvedId) {
        throw "CURRENT_SESSION.txt is empty."
    }
    return Join-Path $SessionsRoot $resolvedId
}

function Load-Session {
    $directory = Resolve-SessionDirectory
    $manifest = Join-Path $directory "formal_session.json"
    $value = Read-JsonFile -Path $manifest
    $recordedMode=if ($value.PSObject.Properties['artifactMode']) { [string]$value.artifactMode } else { 'LocalBuild' }
    if ($recordedMode -cne $ArtifactMode) { throw 'Cannot change artifact mode after Prepare.' }
    return [PSCustomObject]@{
        Directory = $directory
        ManifestPath = $manifest
        Value = $value
    }
}

function Save-Session {
    param([Parameter(Mandatory = $true)]$Session)
    Set-ObjectProperty -Object $Session.Value -Name "lastUpdatedAt" -Value (
        Get-Date
    ).ToUniversalTime().ToString("o")
    Write-JsonFile -Value $Session.Value -Path $Session.ManifestPath
}

function Add-CompletedStage {
    param(
        [Parameter(Mandatory = $true)]$Session,
        [Parameter(Mandatory = $true)][string]$Name
    )
    $stages = @()
    if ($Session.Value.PSObject.Properties.Name -contains "completedStages") {
        $stages = @($Session.Value.completedStages)
    }
    if ($stages -notcontains $Name) {
        $stages += $Name
    }
    Set-ObjectProperty -Object $Session.Value -Name "completedStages" -Value $stages
    Save-Session -Session $Session
}

function Assert-CompletedStages {
    param(
        [Parameter(Mandatory = $true)]$Session,
        [Parameter(Mandatory = $true)][string[]]$Required
    )
    $completed = @($Session.Value.completedStages)
    $missing = @($Required | Where-Object { $completed -notcontains $_ })
    if ($missing.Count -gt 0) {
        throw "Required earlier stages are missing: $($missing -join ', ')"
    }
}

function Get-CurrentApprovedArtifacts {
    $identity=Get-RepositoryIdentity
    $revision=[Environment]::GetEnvironmentVariable('HAIRGPU_FORMAL_REVISION','Process')
    if (-not $revision) { $revision='70.29' }
    Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath $ApprovedManifest -ManifestSha256 $ApprovedManifestSha256 -Commit $identity.Head -Tree $identity.Tree -Revision $revision -Signer $SigningThumbprint
}
# Freeze the actual tested native image, not a later rebuilt replacement.
function Get-FormalNativeIdentity {
    param([string]$Native,[string]$ExpectedSigner,[string]$ExpectedSha256='')
    if ($ArtifactMode -eq 'LocalResearch') {
        if ($ExpectedSigner) { throw 'LocalResearch must not claim a signer.' }
        $hash=(Get-FileHash -LiteralPath $Native -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($ExpectedSha256 -and ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $hash -ine $ExpectedSha256)) { throw 'Prepared native executable changed.' }
        if ((Get-AuthenticodeSignature -LiteralPath $Native).Status -ne 'NotSigned') { throw 'LocalResearch requires a fresh unsigned native image.' }
        if ((Get-FileHash -LiteralPath $Native -Algorithm SHA256).Hash -ine $hash) { throw 'Native changed during identity verification.' }
        return [pscustomobject]@{sha256=$hash;signerThumbprint=''}
    }
    if ($ExpectedSigner -notmatch '^[0-9a-fA-F]{40}$') { throw 'Expected native signer is required.' }
    $hash=(Get-FileHash -LiteralPath $Native -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($ExpectedSha256 -and ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $hash -ine $ExpectedSha256)) { throw 'Prepared native executable changed.' }
    $sig=Get-AuthenticodeSignature -LiteralPath $Native
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $sig.SignerCertificate.Thumbprint -ine $ExpectedSigner) { throw 'Prepared native signature mismatch.' }
    if ((Get-FileHash -LiteralPath $Native -Algorithm SHA256).Hash -ine $hash) { throw 'Native changed during signature verification.' }
    return [pscustomobject]@{sha256=$hash;signerThumbprint=$sig.SignerCertificate.Thumbprint.ToUpperInvariant()}
}
function Invoke-StaticContractChecks {
    param([Parameter(Mandatory=$true)][ref]$PreparedNative)
    $native = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    $signLogs = Join-Path (Join-Path (Join-Path $OutputRoot 'process_logs') ('prepare_native_sign_'+[guid]::NewGuid().ToString('N'))) 'signing_processes'
    $prepareLog=Join-Path $signLogs 'formal_release_build.log'
    if ($ArtifactMode -eq 'ApprovedArtifact') {
        $approved=Get-CurrentApprovedArtifacts
        $prepareLog=$approved.buildLogPath
        $expectedSigner=$approved.signerThumbprint
        if ($approved.manifest.PSObject.Properties['signingProviderMode'] -and $approved.manifest.signingProviderMode -ceq 'SignPath') {
            Write-Host "SIGNPATH_APPROVED_INPUT_VERIFIED: request=$($approved.manifest.signingRequestId); no local build or signing; OS admission still required."
        }
        & (Join-Path $Repo 'tools\final_stage\Build-NativeExperimentForTests.ps1') -Repo $Repo -VerifyOnly -ExpectedSha256 $approved.nativeSha256 -ExpectedSigner $SigningThumbprint
        $viewer=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
        Invoke-NativeChecked -FilePath $viewer -Arguments @('--native-self-test') -Label 'Approved Viewer execution admission' -TimeoutSeconds 60
    } elseif ($ArtifactMode -eq 'LocalResearch') {
        Assert-HairSystemFormalPolicyAssessment (Get-HairSystemFormalPolicyAssessment -ArtifactMode LocalResearch -SmartAppControlState (Get-HairSystemSmartAppControlState))
        $expectedSigner=''
        & (Join-Path $Repo 'tools\final_stage\Build-NativeExperimentForTests.ps1') -Repo $Repo -Rebuild -FormalBuild -EvidenceRoot $signLogs -BuildLogPath $prepareLog
        # The first test in Test-NativePreparationContracts is the mandatory
        # ordinary native execution admission for all artifact modes.
    } else {
    $signing = Assert-FormalSigningReady
    $expectedSigner=$signing.Certificate.Thumbprint
    & (Join-Path $Repo 'tools\final_stage\Build-NativeExperimentForTests.ps1') -Repo $Repo -Rebuild -FormalBuild -EvidenceRoot $signLogs -BuildLogPath $prepareLog
    Invoke-NativeChecked -FilePath 'powershell.exe' -Arguments @('-NoProfile','-NonInteractive','-File',$signing.SignScript,'-BuildRoot',(Split-Path -Parent $native),'-Thumbprint',$signing.Certificate.Thumbprint,'-StoreScope',$SigningStoreScope,'-EvidenceRoot',$signLogs,'-SignOnly','-FirstPartyExecutable','HairSystem.exe') -Label 'Sign native preparation tool' -TimeoutSeconds 900
    $signature = Get-AuthenticodeSignature -LiteralPath $native
    if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $signing.Certificate.Thumbprint) { throw 'Native preparation signature mismatch.' }
    }
    $admitted=Get-FormalNativeIdentity -Native $native -ExpectedSigner $expectedSigner
    $imageRecord=Invoke-HairSystemNativeProcess -FilePath $native -Arguments @('--experiment-image-info') -Label 'Single-image formal build identity' -EvidenceRoot $signLogs -WorkingDirectory $Repo -TimeoutSeconds 60
    $image=Get-Content -LiteralPath $imageRecord.stdout -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($image.executableTopology -cne 'single-image-v1' -or $image.formalBuild -ne $true) { throw 'A formal single-image build is required.' }
    & (Join-Path $Repo 'tools\final_stage\Test-NativePreparationContracts.ps1') -Repo $Repo -NoBuild -ExpectedSha256 $admitted.sha256 -EvidenceRoot (Join-Path $signLogs 'contract_tests')
    $null=Get-FormalNativeIdentity -Native $native -ExpectedSigner $admitted.signerThumbprint -ExpectedSha256 $admitted.sha256
    # Native-only dependency and per-revision plan checks still run; the same
    # three self-tests already passed on these pinned bytes above.
    & (Join-Path $Repo 'tools\final_stage\Test-NativeOnlyContracts.ps1') -Repo $Repo -AfterPreparationTests -ExpectedSha256 $admitted.sha256
    $preflightPath = Join-Path (Join-Path $OutputRoot 'process_logs') ('strict_preflight_'+[guid]::NewGuid().ToString('N')+'.json')
    Invoke-NativeChecked -FilePath $native -Arguments @('--preflight',$Repo,$preflightPath,'required','clean') -Label 'Strict native source and shader preflight' -TimeoutSeconds 900
    if ($ArtifactMode -eq 'ApprovedArtifact') {
        $approved=Get-CurrentApprovedArtifacts
        Invoke-NativeChecked -FilePath $native -Arguments @('--execution-admission-check-signature',$native,$SigningThumbprint,$approved.nativeSha256) -Label 'Native approved tool identity' -TimeoutSeconds 120
        Invoke-NativeChecked -FilePath $native -Arguments @('--execution-admission-check-signature',(Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'),$SigningThumbprint,$approved.viewerSha256) -Label 'Native approved Viewer identity' -TimeoutSeconds 120
        $null=Get-CurrentApprovedArtifacts
    }
    # The native regression suite runs before preparation.
    Invoke-NativeChecked `
        -FilePath "git.exe" `
        -Arguments @("-C", $Repo, "diff", "--check") `
        -Label "Git whitespace and conflict-marker check"
    $pinned=Get-FormalNativeIdentity -Native $native -ExpectedSigner $admitted.signerThumbprint -ExpectedSha256 $admitted.sha256
    $PreparedNative.Value=[pscustomobject]@{sha256=$pinned.sha256;signerThumbprint=$pinned.signerThumbprint;buildLogPath=$prepareLog;buildLogSha256=(Get-FileHash -LiteralPath $prepareLog -Algorithm SHA256).Hash.ToLowerInvariant()}
}

function Assert-SessionInvariant {
    param([Parameter(Mandatory = $true)]$Session)
    if (-not $Session.Value.PSObject.Properties['executableTopology'] -or $Session.Value.executableTopology -cne 'single-image-v1') { throw 'Historical split-image sessions cannot be resumed by the single-image runner.' }
    $identity = Get-RepositoryIdentity
    Assert-CleanWorktree
    if ($identity.Head -ne ([string]$Session.Value.formalCommit).ToLowerInvariant()) {
        throw "HEAD changed after Prepare. Expected=$($Session.Value.formalCommit) Observed=$($identity.Head)"
    }
    if ($identity.Tree -ne ([string]$Session.Value.sourceTreeSha).ToLowerInvariant()) {
        throw "Git tree changed after Prepare. Expected=$($Session.Value.sourceTreeSha) Observed=$($identity.Tree)"
    }
    if ($identity.Branch -ne "main") {
        throw "Formal session left main. Observed=$($identity.Branch)"
    }
    return $identity
}

function Assert-NewOutputDirectory {
    param([Parameter(Mandatory = $true)][string]$Path)
    if (Test-Path -LiteralPath $Path) {
        throw "Stage output already exists. Refusing to mix or overwrite evidence: $Path"
    }
    New-Item -ItemType Directory -Path $Path -Force | Out-Null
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

function Capture-Hardware {
    param([Parameter(Mandatory = $true)][string]$EnvironmentDirectory)

    $cpu = @(
        Get-CimInstance Win32_Processor |
            Select-Object Name, Manufacturer, NumberOfCores, NumberOfLogicalProcessors, MaxClockSpeed
    )
    $gpu = @(
        Get-CimInstance Win32_VideoController |
            Select-Object Name, DriverVersion, AdapterRAM, VideoProcessor, PNPDeviceID
    )
    $computer = Get-CimInstance Win32_ComputerSystem |
        Select-Object Manufacturer, Model, TotalPhysicalMemory
    $os = Get-CimInstance Win32_OperatingSystem |
        Select-Object Caption, Version, BuildNumber, OSArchitecture, TotalVisibleMemorySize
    $powerPlan = (& powercfg.exe /getactivescheme | Out-String).Trim()
    # Preparation does not require an interpreter. Actual legacy measurement
    # records its interpreter separately before the first measured case.
    $measurementEngine = "native-cpp"
    $msbuild = Get-MSBuildPath
    $msbuildVersion = (& $msbuild -version -nologo | Out-String).Trim()
    $disk = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='C:'" |
        Select-Object DeviceID, Size, FreeSpace, FileSystem

    $visualStudioVersion = ""
    $visualStudioPath = ""
    $msvcVersion = ""
    $windowsSdkVersion = ""
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $visualStudioVersion = (
            & $vswhere -latest -products "*" -property catalog_productDisplayVersion |
            Out-String
        ).Trim()
        $visualStudioPath = (
            & $vswhere -latest -products "*" -property installationPath |
            Out-String
        ).Trim()
        $msvcRoot = Join-Path $visualStudioPath "VC\Tools\MSVC"
        if (Test-Path -LiteralPath $msvcRoot -PathType Container) {
            $latestMsvc = Get-ChildItem -LiteralPath $msvcRoot -Directory |
                Sort-Object Name -Descending |
                Select-Object -First 1
            if ($null -ne $latestMsvc) {
                $msvcVersion = $latestMsvc.Name
            }
        }
    }

    $sdkRoot = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\Include"
    if (Test-Path -LiteralPath $sdkRoot -PathType Container) {
        $latestSdk = Get-ChildItem -LiteralPath $sdkRoot -Directory |
            Sort-Object Name -Descending |
            Select-Object -First 1
        if ($null -ne $latestSdk) {
            $windowsSdkVersion = $latestSdk.Name
        }
    }

    $primaryCpu = @($cpu)[0]
    $primaryGpu = @($gpu)[0]
    $ramMiB = if ($computer.TotalPhysicalMemory) {
        [math]::Round([double]$computer.TotalPhysicalMemory / 1MB)
    }
    else {
        $null
    }

    $nvidiaSmiGpuMemory = @()
    $nvidiaSmi = Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue
    if ($null -ne $nvidiaSmi) {
        $nvidiaLines = @(Get-NvidiaQueryRows -Query "name,memory.total")
        foreach ($line in $nvidiaLines) {
            $parts = @([string]$line -split ",")
            if ($parts.Count -lt 2) {
                continue
            }
            $memoryTotalMiB = 0
            if (-not [int]::TryParse($parts[1].Trim(), [ref]$memoryTotalMiB)) {
                continue
            }
            $nvidiaSmiGpuMemory += [PSCustomObject]@{
                Name = $parts[0].Trim()
                MemoryTotalMiB = $memoryTotalMiB
            }
        }
    }

    $matchedNvidiaGpu = $nvidiaSmiGpuMemory |
        Where-Object { $_.Name -eq [string]$primaryGpu.Name } |
        Select-Object -First 1

    $gpuVramMiB = $null
    $gpuVramSource = "unavailable"
    if (
        $null -ne $matchedNvidiaGpu -and
        [int]$matchedNvidiaGpu.MemoryTotalMiB -gt 0
    ) {
        $gpuVramMiB = [int]$matchedNvidiaGpu.MemoryTotalMiB
        $gpuVramSource = "nvidia-smi"
    }
    elseif ($primaryGpu.AdapterRAM) {
        $gpuVramMiB = [math]::Round([double]$primaryGpu.AdapterRAM / 1MB)
        $gpuVramSource = "Win32_VideoController.AdapterRAM"
    }

    $observed = [ordered]@{
        schema = "hairgpu-observed-hardware-v1"
        capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
        cpu = $cpu
        gpu = $gpu
        nvidiaSmiGpuMemory = $nvidiaSmiGpuMemory
        resolvedGpuVramMiB = $gpuVramMiB
        gpuVramSource = $gpuVramSource
        computer = $computer
        operatingSystem = $os
        powerPlan = $powerPlan
        measurementEngine = $measurementEngine
        msbuildPath = $msbuild
        msbuildVersion = $msbuildVersion
        visualStudioVersion = $visualStudioVersion
        visualStudioPath = $visualStudioPath
        msvcVersion = $msvcVersion
        windowsSdkVersion = $windowsSdkVersion
        systemDrive = $disk
        displayResolutionRequested = "1920x1080"
    }
    Write-JsonFile -Value $observed -Path (
        Join-Path $EnvironmentDirectory "observed_hardware.json"
    )

    $profilePath = Join-Path $EnvironmentDirectory "hardware_profile.json"
    if (-not (Test-Path -LiteralPath $profilePath -PathType Leaf)) {
        $profile = [ordered]@{
            schema = "hairgpu-formal-hardware-profile-v2"
            status = "PENDING_USER_REVIEW"
            cpu = [string]$primaryCpu.Name
            gpu = [string]$primaryGpu.Name
            gpuVramMiB = $gpuVramMiB
            gpuVramSource = $gpuVramSource
            gpuDriver = [string]$primaryGpu.DriverVersion
            ramMiB = $ramMiB
            windowsVersion = "{0} {1}" -f $os.Caption, $os.Version
            windowsBuild = [string]$os.BuildNumber
            visualStudioVersion = $visualStudioVersion
            msvcVersion = $msvcVersion
            windowsSdkVersion = $windowsSdkVersion
            measurementEngine = $measurementEngine
            powerPlan = $powerPlan
            displayResolution = "1920x1080"
            acPowerRequired = $true
            notes = "Review every value against observed_hardware.json, correct it, then set status to READY."
        }
        Write-JsonFile -Value $profile -Path $profilePath
    }
}

function Assert-HardwareProfileReady {
    param([Parameter(Mandatory = $true)]$Session)

    $profilePath = Join-Path $Session.Directory "environment\hardware_profile.json"
    $observedPath = Join-Path $Session.Directory "environment\observed_hardware.json"
    $profile = Read-JsonFile -Path $profilePath
    $observed = Read-JsonFile -Path $observedPath

    if ($profile.status -ne "READY") {
        throw "Review hardware_profile.json, complete every required field, then set status to READY: $profilePath"
    }

    $requiredTextFields = @(
        "cpu", "gpu", "gpuDriver", "windowsVersion", "windowsBuild",
        "visualStudioVersion", "msvcVersion", "windowsSdkVersion",
        "measurementEngine", "powerPlan"
    )
    foreach ($field in $requiredTextFields) {
        if (
            -not ($profile.PSObject.Properties.Name -contains $field) -or
            -not ([string]$profile.$field).Trim()
        ) {
            throw "Hardware profile required field is empty: $field"
        }
    }

    foreach ($field in @("gpuVramMiB", "ramMiB")) {
        if (
            -not ($profile.PSObject.Properties.Name -contains $field) -or
            [double]$profile.$field -le 0.0
        ) {
            throw "Hardware profile numeric field must be positive: $field"
        }
    }

    $observedCpu = (@($observed.cpu | ForEach-Object { $_.Name }) -join " | ")
    $observedGpu = (@($observed.gpu | ForEach-Object { $_.Name }) -join " | ")

    if ($profile.cpu -and $observedCpu -notlike "*$($profile.cpu)*") {
        throw "CPU profile mismatch. Profile=$($profile.cpu) Observed=$observedCpu"
    }
    if ($profile.gpu -and $observedGpu -notlike "*$($profile.gpu)*") {
        throw "GPU profile mismatch. Profile=$($profile.gpu) Observed=$observedGpu"
    }

    $observedGpuDrivers = (
        @($observed.gpu | ForEach-Object { $_.DriverVersion }) -join " | "
    )
    if ($observedGpuDrivers -notlike "*$($profile.gpuDriver)*") {
        throw "GPU driver profile mismatch. Profile=$($profile.gpuDriver) Observed=$observedGpuDrivers"
    }
    if ($profile.displayResolution -ne "1920x1080") {
        throw "Formal displayResolution must be 1920x1080."
    }
    if ($profile.acPowerRequired -ne $true) {
        throw "acPowerRequired must remain true for formal evidence."
    }

    $profileHash = (
        Get-FileHash -LiteralPath $profilePath -Algorithm SHA256
    ).Hash.ToLowerInvariant()

    $recordedHash = ""
    if ($Session.Value.PSObject.Properties.Name -contains "hardwareProfileSha256") {
        $recordedHash = ([string]$Session.Value.hardwareProfileSha256).ToLowerInvariant()
    }

    if ($recordedHash -and $recordedHash -ne $profileHash) {
        throw "Hardware profile changed after it was frozen. Create a new formal session."
    }
    if (-not $recordedHash) {
        Set-ObjectProperty `
            -Object $Session.Value `
            -Name "hardwareProfileSha256" `
            -Value $profileHash
        Save-Session -Session $Session
    }
}

function Assert-NativeFormalTool {
    param([Parameter(Mandatory = $true)]$Session)
    $native = Join-Path $Repo "bin\Release\HairSystem\HairSystem.exe"
    if (-not (Test-Path -LiteralPath $native -PathType Leaf)) { throw "Native formal tool missing; start a new session with Asset." }
    if (-not $Session.Value.PSObject.Properties["nativeFormalToolSha256"]) { throw "Session has no pinned native formal tool." }
    if ((Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash.ToLowerInvariant() -cne [string]$Session.Value.nativeFormalToolSha256) { throw "Native formal tool changed after Asset." }
    if ($Session.Value.nativeFormalToolSha256 -ine $Session.Value.viewerSha256) { throw 'Single image role hash mismatch.' }
    $signature = Get-AuthenticodeSignature -LiteralPath $native
    if ($ArtifactMode -eq 'LocalResearch') {
        if ($signature.Status -ne 'NotSigned' -or $Session.Value.viewerSignatureThumbprint -ne '') { throw 'LocalResearch native identity mismatch.' }
    } elseif ($signature.Status -ne "Valid" -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine [string]$Session.Value.viewerSignatureThumbprint) { throw "Native formal tool signature mismatch." }
    return $native
}

function Build-FormalRelease {
    param([Parameter(Mandatory = $true)]$Session)

    $approved=$null
    if ($Session.Value.PSObject.Properties['artifactMode'] -and $Session.Value.artifactMode -ne $ArtifactMode) { throw 'Cannot change artifact mode after Prepare.' }
    if ($ArtifactMode -eq 'ApprovedArtifact') {
        $approved=Get-CurrentApprovedArtifacts
        if ($Session.Value.approvedManifestSha256 -ine $approved.manifestSha256) { throw 'Approved manifest changed after Prepare.' }
    }
    # Prepare owns the only build/sign operation. Asset copies provenance
    # and verifies the exact same executable in both logical roles.
    $log = Join-Path $Session.Directory "logs\formal_release_build.log"
    $buildRoot = Join-Path $Repo "bin\Release\HairSystem"
    $viewer = Join-Path $buildRoot "HairSystem.exe"
    $nativeExe=$viewer
    if (@(Get-Process HairSystem -ErrorAction SilentlyContinue).Count -gt 0) { throw 'Close running HairSystem processes.' }
    $preparedNative=Get-FormalNativeIdentity -Native $nativeExe -ExpectedSigner $Session.Value.prepareNativeSignerThumbprint -ExpectedSha256 $Session.Value.prepareNativeSha256
    if ($SigningThumbprint -and ($SigningThumbprint -replace '\s+','') -ine $preparedNative.signerThumbprint) { throw 'Requested signer differs from prepared signer.' }
    if ([IO.File]::Exists($log)) { throw 'Build provenance already exists.' }
    $sourceLog=[string]$Session.Value.prepareBuildLogPath
    if ((Get-FileHash -LiteralPath $sourceLog -Algorithm SHA256).Hash -ine $Session.Value.prepareBuildLogSha256) { throw 'Prepare build log changed.' }
    [IO.File]::Copy($sourceLog,$log,$false)
    if ((Get-FileHash -LiteralPath $log -Algorithm SHA256).Hash -ine $Session.Value.prepareBuildLogSha256) { throw 'Copied build log mismatch.' }
    if ($null -ne $approved) {
        $manifestCopy=Join-Path $Session.Directory 'integrity\approved_artifacts.json'
        if ([IO.File]::Exists($manifestCopy)) { throw 'Approved provenance already exists.' }
        [IO.File]::WriteAllBytes($manifestCopy,$approved.manifestBytes)
        if ($null -ne $approved.signPathPreparationBytes) {
            $prepCopy=Join-Path $Session.Directory 'integrity\signpath_unsigned.json'
            if ([IO.File]::Exists($prepCopy)) { throw 'SignPath preparation provenance already exists.' }
            [IO.File]::WriteAllBytes($prepCopy,$approved.signPathPreparationBytes)
            if ((Get-FileHash -LiteralPath $prepCopy -Algorithm SHA256).Hash -ine $approved.manifest.unsignedPreparationSha256) { throw 'SignPath preparation provenance copy mismatch.' }
        }
        if ((Get-FileHash -LiteralPath $log -Algorithm SHA256).Hash -ine $approved.manifest.buildLogSha256) { throw 'Approved build log changed during copy.' }
    }
    Write-JsonFile -Path (Join-Path $Session.Directory "integrity\build_checkpoint.json") -Value ([ordered]@{
        status = "BUILD_COMPLETE"
        executableTopology = "single-image-v1"
        formalCommit = [string]$Session.Value.formalCommit
        preparedExecutableSha256 = $preparedNative.sha256
        buildLogSha256 = $Session.Value.prepareBuildLogSha256
        capturedAtUtc = [DateTime]::UtcNow.ToString("o")
    })
    # Signing and process logs were captured at Prepare. Asset retains its
    # independent Viewer probes and failure record, not a second signature.
    $signPhase = "SIGNATURE_VALIDATION"
    try {
    $viewerSignature = Get-AuthenticodeSignature -LiteralPath $viewer
    if ($ArtifactMode -eq 'LocalResearch') {
        if ($viewerSignature.Status -ne 'NotSigned') { throw 'LocalResearch requires a fresh unsigned Viewer.' }
        $observedThumbprint=''
    } else {
    if ($viewerSignature.Status -ne "Valid") {
        throw "Formal Viewer signature is not Valid after signing. Status=$($viewerSignature.Status) Message=$($viewerSignature.StatusMessage)"
    }
    if ($null -eq $viewerSignature.SignerCertificate) {
        throw "Formal Viewer signature has no signer certificate."
    }

    $expectedThumbprint = $preparedNative.signerThumbprint
    $observedThumbprint = (
        [string]$viewerSignature.SignerCertificate.Thumbprint
    ).ToUpperInvariant()
    if ($expectedThumbprint -ne $observedThumbprint) {
        throw "Formal Viewer was signed by an unexpected certificate. Expected=$expectedThumbprint Observed=$observedThumbprint"
    }

    }
    if ($observedThumbprint -ine $preparedNative.signerThumbprint) { throw 'Viewer and prepared native signer mismatch.' }
    $signedViewerHash=(Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($null -ne $approved -and $signedViewerHash -ine $approved.viewerSha256) { throw 'Approved Viewer changed before execution probes.' }
    if ($signedViewerHash -ine $preparedNative.sha256) { throw 'Single image changed after Prepare.' }
    # These are real CreateProcess probes. A valid Authenticode signature alone
    # is not sufficient: the machine's App Control policy must actually permit
    # HairSystem.exe to start.
    $signPhase = "NATIVE_EXECUTION_PROBE"
    Invoke-ViewerExecutionPolicyProbe `
        -Viewer $viewer `
        -Arguments @("--native-self-test") `
        -Label "signed Viewer native self-test / App Control probe" `
        -Session $Session

    $signPhase = "SHADER_EXECUTION_PROBE"
    Invoke-ViewerExecutionPolicyProbe `
        -Viewer $viewer `
        -Arguments @("--shader-self-test") `
        -Label "signed Viewer shader self-test / App Control probe" `
        -Session $Session

    }
    catch {
        $failure = $_
        try {
            $observed = Get-AuthenticodeSignature -LiteralPath $viewer
            Write-JsonFile -Path (Join-Path $Session.Directory "integrity\build_signing_failure.json") -Value ([ordered]@{
                status = "FAIL"; phase = $signPhase; message = $failure.Exception.Message
                exceptionType = $failure.Exception.GetType().FullName; scriptStackTrace = $failure.ScriptStackTrace
                observedSignatureStatus = [string]$observed.Status
                observedSignatureMessage = $observed.StatusMessage
                observedViewerSha256 = (Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash.ToLowerInvariant()
                capturedAtUtc = [DateTime]::UtcNow.ToString("o")
            })
        } catch { Write-Warning ("Could not record build/signing failure: " + $_.Exception.Message) }
        throw $failure
    }

    # Hash only AFTER the final signed bytes and policy probes are complete.
    $viewerHash = (
        Get-FileHash -LiteralPath $viewer -Algorithm SHA256
    ).Hash.ToLowerInvariant()
    if ($viewerHash -ine $signedViewerHash) { throw 'Viewer changed during post-sign execution probes.' }
    $buildLogHash = (
        Get-FileHash -LiteralPath $log -Algorithm SHA256
    ).Hash.ToLowerInvariant()

    $signingEvidence = [ordered]@{
        schema = "hairgpu-formal-signing-evidence-v1"
        executableTopology = "single-image-v1"
        nativeFormalToolSha256 = $viewerHash
        status = "PASS"
        signerSubject = $(if ($ArtifactMode -eq 'LocalResearch') { '' } else { [string]$viewerSignature.SignerCertificate.Subject })
        signerThumbprint = $observedThumbprint
        signingStoreScope = $(if ($null -ne $approved) { 'ApprovedArtifact' } else { $SigningStoreScope })
        artifactMode = $ArtifactMode
        signatureStatus = [string]$viewerSignature.Status
        signatureStatusMessage = [string]$viewerSignature.StatusMessage
        viewerPath = $viewer
        viewerSha256 = $viewerHash
        nativeSelfTest = "PASS"
        shaderSelfTest = "PASS"
        applicationControlExecutionProbe = "PASS"
        hashRecordedAfterSigning = ($ArtifactMode -ne 'LocalResearch')
        hashRecordedAfterExecutionProbe = $true
        capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
    }
    # Preserve signature and build observations inside the hashed formal
    # signing record. They do not replace the actual admission probes above.
    . (Join-Path $Repo 'tools\final_stage\Read-HairSystemBuildReceipt.ps1')
    if($null -ne $approved){$signingEvidence['publisherEvidence']=$approved.signatureEvidence}
    elseif($ArtifactMode -eq 'LocalBuild'){
        $signingEvidence['publisherEvidence']=[ordered]@{signer=(Get-HairSystemCertificateObservation -Certificate $viewerSignature.SignerCertificate);timestampSigner=(Get-HairSystemCertificateObservation -Certificate $viewerSignature.TimeStamperCertificate -Purpose Timestamp);authenticodeStatus=[string]$viewerSignature.Status;executionPermissionVerified=$false}
    }
    $signingEvidence['buildAndSigningObservation']=Read-HairSystemBuildReceipt -Executable $viewer -ExpectedProject HairSystem -ExpectedConfiguration Release
    if((Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash -ine $viewerHash){throw 'Viewer changed while collecting signing observations.'}
    $signingEvidencePath = Join-Path $Session.Directory "integrity\formal_signing.json"
    Write-JsonFile -Value $signingEvidence -Path $signingEvidencePath
    $signingEvidenceHash = (
        Get-FileHash -LiteralPath $signingEvidencePath -Algorithm SHA256
    ).Hash.ToLowerInvariant()

    # Reuse the admitted native image; no second build or signature.
    $null=Get-FormalNativeIdentity -Native $nativeExe -ExpectedSigner $preparedNative.signerThumbprint -ExpectedSha256 $preparedNative.sha256
    $nativeSignature = Get-AuthenticodeSignature -LiteralPath $nativeExe
    if ($ArtifactMode -eq 'LocalResearch') {
        if ($nativeSignature.Status -ne 'NotSigned') { throw 'LocalResearch native signature status changed.' }
    } elseif ($nativeSignature.Status -ne "Valid" -or $null -eq $nativeSignature.SignerCertificate -or $nativeSignature.SignerCertificate.Thumbprint -ine $observedThumbprint) { throw "Native formal tool signature mismatch." }
    Invoke-NativeChecked -FilePath $nativeExe -Arguments @("--self-test") -Label "Signed native formal tool self-test" -TimeoutSeconds 300
    Invoke-NativeChecked -FilePath $nativeExe -Arguments @("--source-contract-tests", $Repo) -Label "Native source and shader safety regression tests" -TimeoutSeconds 300
    if ($null -ne $approved) {
        $checked=Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath (Join-Path $Session.Directory 'integrity\approved_artifacts.json') -ManifestSha256 $approved.manifestSha256 -Commit $Session.Value.formalCommit -Tree $Session.Value.sourceTreeSha -Revision $approved.manifest.formalRevision -Signer $observedThumbprint -BuildLogPath $log
        Invoke-NativeChecked -FilePath $nativeExe -Arguments @('--execution-admission-check-signature',$nativeExe,$observedThumbprint,$checked.nativeSha256) -Label 'Approved native hash and signature' -TimeoutSeconds 120
        Invoke-NativeChecked -FilePath $nativeExe -Arguments @('--execution-admission-check-signature',$viewer,$observedThumbprint,$checked.viewerSha256) -Label 'Approved Viewer hash and signature' -TimeoutSeconds 120
    }
    $nativeFinal=Get-FormalNativeIdentity -Native $nativeExe -ExpectedSigner $preparedNative.signerThumbprint -ExpectedSha256 $preparedNative.sha256
    if ($nativeFinal.sha256 -ine $viewerHash) { throw 'Single image role hash mismatch.' }
    if ((Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash -ine $viewerHash) { throw 'Viewer changed during native verification.' }
    if ($null -ne $approved) { $null=Get-CurrentApprovedArtifacts }
    $null=Assert-SessionInvariant -Session $Session
    Set-ObjectProperty -Object $Session.Value -Name "nativeFormalToolSha256" -Value $nativeFinal.sha256
    Set-ObjectProperty -Object $Session.Value -Name "viewerPath" -Value $viewer
    Set-ObjectProperty -Object $Session.Value -Name "viewerSha256" -Value $viewerHash
    Set-ObjectProperty -Object $Session.Value -Name "buildLogSha256" -Value $buildLogHash
    Set-ObjectProperty -Object $Session.Value -Name "viewerSigningRequired" -Value ($ArtifactMode -ne 'LocalResearch')
    Set-ObjectProperty -Object $Session.Value -Name "viewerSignatureStatus" -Value ([string]$viewerSignature.Status)
    Set-ObjectProperty -Object $Session.Value -Name "viewerSignatureThumbprint" -Value $observedThumbprint
    Set-ObjectProperty -Object $Session.Value -Name "viewerExecutionPolicyProbe" -Value "PASS"
    Set-ObjectProperty -Object $Session.Value -Name "signingEvidenceSha256" -Value $signingEvidenceHash
    Save-Session -Session $Session
}

function Assert-FrozenInputs {
    param([Parameter(Mandatory = $true)]$Session)

    $viewer = Join-Path $Repo "bin\Release\HairSystem\HairSystem.exe"
    $assetManifest = Join-Path $Session.Directory "asset\frozen_asset_manifest.json"

    if (-not (Test-Path -LiteralPath $viewer -PathType Leaf)) {
        throw "Viewer is missing. Run Stage=Asset first."
    }
    if (-not (Test-Path -LiteralPath $assetManifest -PathType Leaf)) {
        throw "Frozen asset manifest is missing. Run Stage=Asset first."
    }

    if ($Session.Value.PSObject.Properties['artifactMode'] -and $Session.Value.artifactMode -eq 'ApprovedArtifact') {
        $null=Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath (Join-Path $Session.Directory 'integrity\approved_artifacts.json') -ManifestSha256 $Session.Value.approvedManifestSha256 -Commit $Session.Value.formalCommit -Tree $Session.Value.sourceTreeSha -Revision $Session.Value.formalRevision -Signer $Session.Value.viewerSignatureThumbprint -BuildLogPath (Join-Path $Session.Directory 'logs\formal_release_build.log')
    }
    Assert-ViewerSignatureInvariant -Session $Session -Viewer $viewer

    $viewerHash = (
        Get-FileHash -LiteralPath $viewer -Algorithm SHA256
    ).Hash.ToLowerInvariant()
    $manifestHash = (
        Get-FileHash -LiteralPath $assetManifest -Algorithm SHA256
    ).Hash.ToLowerInvariant()

    if ($viewerHash -ne ([string]$Session.Value.viewerSha256).ToLowerInvariant()) {
        throw "Viewer SHA-256 changed after Asset freeze."
    }
    if (
        $manifestHash -ne
        ([string]$Session.Value.assetManifestSha256).ToLowerInvariant()
    ) {
        throw "Frozen asset manifest SHA-256 changed."
    }

    $scenarioRoot = Join-Path $Repo "benchmarks\novelty01\sgapt_scenarios"
    $scenarioHash = Get-DirectoryDigest -Path $scenarioRoot
    if (
        $scenarioHash -ne
        ([string]$Session.Value.canonicalScenarioTreeSha256).ToLowerInvariant()
    ) {
        throw "Canonical scenario tree changed after Asset freeze."
    }

    $native = Assert-NativeFormalTool -Session $Session
    Invoke-NativeChecked `
        -FilePath $native `
        -Arguments @("--verify-formal-asset", (Join-Path $Session.Directory "asset"), $viewer) `
        -Label "Verify frozen asset bytes and manifest"
}


# ----------------------------------------------------------------------
# 70.24 qualification / crash-dump / downstream guards.
# Qualification artifacts live outside sessions\ so the thesis FinalGate never
# counts them as formal evidence. They are intentionally destructive-to-time but
# non-formal: their only purpose is to discover P/Performance, Determinism and
# long-run failures before the 100-run session spends hours collecting evidence.
# ----------------------------------------------------------------------
function Assert-FreeDiskSpace {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [double]$MinimumFreeGiB = 20.0
    )
    $full = [IO.Path]::GetFullPath($Path)
    $root = [IO.Path]::GetPathRoot($full)
    if ([string]::IsNullOrWhiteSpace($root)) {
        throw "Could not resolve a drive root for disk-space preflight: $full"
    }
    $driveName = $root.TrimEnd('\').TrimEnd(':')
    $drive = Get-PSDrive -Name $driveName -ErrorAction Stop
    $freeGiB = [double]$drive.Free / 1GB
    Write-Host ("Disk free on {0}: {1:N2} GiB" -f $root, $freeGiB)
    if ($freeGiB -lt $MinimumFreeGiB) {
        throw ("Insufficient free disk space. Required>={0:N2} GiB Observed={1:N2} GiB Drive={2}" -f $MinimumFreeGiB, $freeGiB, $root)
    }
}

function Assert-MatrixSummaryContract {
    param(
        [Parameter(Mandatory = $true)][string]$Output,
        [Parameter(Mandatory = $true)][string]$Profile,
        [Parameter(Mandatory = $true)][int]$ExpectedRuns
    )
    $summaryPath = Join-Path $Output "novelty01_matrix_summary.json"
    if (-not (Test-Path -LiteralPath $summaryPath -PathType Leaf)) {
        throw "Matrix summary is missing: $summaryPath"
    }
    $summary = Read-JsonFile -Path $summaryPath
    if ($summary.passed -ne $true) {
        throw "Matrix summary did not pass: $summaryPath"
    }
    if ([string]$summary.profile -ne $Profile) {
        throw "Matrix profile mismatch. Expected=$Profile Observed=$($summary.profile)"
    }
    if ([int]$summary.runCount -ne $ExpectedRuns) {
        throw "Matrix run count mismatch. Profile=$Profile Expected=$ExpectedRuns Observed=$($summary.runCount)"
    }
    $rows = @($summary.results)
    if ($rows.Count -ne $ExpectedRuns) {
        throw "Matrix results count mismatch. Profile=$Profile Expected=$ExpectedRuns Observed=$($rows.Count)"
    }
    $failed = @($rows | Where-Object { $_.ok -ne $true })
    if ($failed.Count -ne 0) {
        throw "Matrix contains failed rows. Profile=$Profile Failed=$($failed.Count)"
    }
    if (@($summary.scenarioInputParityIssues).Count -ne 0) {
        throw "Scenario-input parity issues were detected in $summaryPath"
    }
    if (@($summary.seedVariationIssues).Count -ne 0) {
        throw "Seed-variation issues were detected in $summaryPath"
    }
    if ($Profile -eq "determinism" -and @($summary.determinismIssues).Count -ne 0) {
        throw "Determinism mismatches were detected in $summaryPath"
    }
    $b0 = @($rows | Where-Object { [string]$_.variant -eq "B0" }).Count
    $proposal = @($rows | Where-Object { [string]$_.variant -eq "P" }).Count
    if ($b0 -ne ($ExpectedRuns / 2) -or $proposal -ne ($ExpectedRuns / 2)) {
        throw "B0/P balance mismatch. Profile=$Profile B0=$b0 P=$proposal ExpectedEach=$($ExpectedRuns / 2)"
    }
}

function Assert-FormalEvidenceReadyForReport {
    param([Parameter(Mandatory = $true)]$Session)

    $expected = [ordered]@{
        smoke = 10
        pilot = 10
        formal = 36
        performance = 36
        determinism = 4
        soak = 4
    }
    $summaries = @(
        Get-ChildItem -LiteralPath $Session.Directory -Recurse -File -Filter "novelty01_matrix_summary.json" -ErrorAction Stop
    )
    if ($summaries.Count -ne 6) {
        throw "Pre-Report gate requires exactly 6 formal matrix summaries. Observed=$($summaries.Count)"
    }
    $total = 0
    $b0Total = 0
    $pTotal = 0
    foreach ($file in $summaries) {
        $summary = Read-JsonFile -Path $file.FullName
        $profile = [string]$summary.profile
        if (-not $expected.Contains($profile)) {
            throw "Unexpected formal matrix profile before Report: $profile ($($file.FullName))"
        }
        $want = [int]$expected[$profile]
        if ($summary.passed -ne $true -or [int]$summary.runCount -ne $want) {
            throw "Formal matrix is incomplete before Report. Profile=$profile Expected=$want Observed=$($summary.runCount) Passed=$($summary.passed)"
        }
        $rows = @($summary.results)
        if ($rows.Count -ne $want -or @($rows | Where-Object { $_.ok -ne $true }).Count -ne 0) {
            throw "Formal matrix result rows are incomplete before Report. Profile=$profile"
        }
        if (@($summary.scenarioInputParityIssues).Count -ne 0 -or
            @($summary.seedVariationIssues).Count -ne 0 -or
            @($summary.determinismIssues).Count -ne 0) {
            throw "Formal matrix contains parity/determinism issues before Report. Profile=$profile"
        }
        $b0Total += @($rows | Where-Object { [string]$_.variant -eq "B0" }).Count
        $pTotal += @($rows | Where-Object { [string]$_.variant -eq "P" }).Count
        $total += $rows.Count
    }
    if ($total -ne 100 -or $b0Total -ne 50 -or $pTotal -ne 50) {
        throw "Pre-Report formal count mismatch. Total=$total B0=$b0Total P=$pTotal Expected=100/50/50"
    }
    Write-Host "Pre-Report evidence gate: PASS (100 total / 50 B0 / 50 P)" -ForegroundColor Green
}

function Invoke-Matrix {
    param(
        [Parameter(Mandatory = $true)]$Session,
        [Parameter(Mandatory = $true)][string]$Profile,
        [Parameter(Mandatory = $true)][string]$Scenarios,
        [Parameter(Mandatory = $true)][string]$SeedList,
        [Parameter(Mandatory = $true)][int]$RepeatCount,
        [Parameter(Mandatory = $true)][string]$Output,
        [int]$ExpectedRunCount = 0,
        [switch]$DiagnosticCheckpoints
    )

    Assert-SessionInvariant -Session $Session | Out-Null
    Assert-FrozenInputs -Session $Session
    Enter-FormalHostGuard
    Assert-FormalDisplayResolution -Session $Session
    # This guard creates the new directory as well as rejecting pre-existing evidence.
    Assert-NewOutputDirectory -Path $Output

    $native = Assert-NativeFormalTool -Session $Session
    $gitExe = (Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $nvidiaExe = (Get-Command nvidia-smi.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    $revision = if ($Session.Value.PSObject.Properties.Name -contains 'formalRevision') { [string]$Session.Value.formalRevision } else { '70.29' }
    $viewer = Join-Path $Repo "bin\Release\HairSystem\HairSystem.exe"
    $matrix = $native
    $template = Join-Path $Repo "docs\sample_assets\final_runtime_suite_template.json"
    $timeline = Join-Path $Repo "benchmarks\novelty01\sgapt_scenarios"
    $manifest = Join-Path $Session.Directory "asset\frozen_asset_manifest.json"

    foreach ($required in @($viewer, $matrix, $template, $timeline, $manifest)) {
        if (-not (Test-Path -LiteralPath $required)) {
            throw "Required formal input is missing: $required"
        }
    }

    $env:HAIRGPU_FROZEN_ASSET_MANIFEST = $manifest
    $env:HAIRGPU_FORMAL_SESSION_ID = [string]$Session.Value.sessionId
    $env:HAIRGPU_FORMAL_COMMIT = [string]$Session.Value.formalCommit

    Write-Host ""
    Write-Host "============================================================"
    Write-Host "THESIS METHOD LEGEND / CURRENT VIEWER TITLE"
    Write-Host "============================================================"
    Write-Host "B0 = PRE-NOVELTY BASELINE (新規性実装前相当)" -ForegroundColor Cyan
    Write-Host "P  = POST-NOVELTY SG-APT (新規性実装後)" -ForegroundColor Yellow
    Write-Host "Each B0/P condition uses the same scenario, seed and repetition."
    Write-Host "The HairSystem window title identifies the case currently running."
    Write-Host "============================================================"

    $diagnosticRoot = Join-Path $OutputRoot "diagnostics\$([string]$Session.Value.sessionId)"
    # Keep process stdout/stderr/exit evidence and optional application checkpoints.
    # Do not configure Windows Error Reporting or modify the registry.
    $oldCheckpoint = $env:HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE
    if ($DiagnosticCheckpoints) {
        New-Item -ItemType Directory -Path $diagnosticRoot -Force | Out-Null
        $env:HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE = (
            Join-Path $diagnosticRoot "viewer_checkpoints.log"
        )
    }
    else {
        Remove-Item Env:HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE -ErrorAction SilentlyContinue
    }

    try {
        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--native-formal-matrix", $Repo, $Session.Directory, $gitExe, $nvidiaExe, $Output, $Profile, $Scenarios, $SeedList, "$RepeatCount", $revision) `
            -Label "B0/P $Profile matrix"

        if ($ExpectedRunCount -gt 0) {
            Assert-MatrixSummaryContract `
                -Output $Output `
                -Profile $Profile `
                -ExpectedRuns $ExpectedRunCount
        }
    }
    finally {
        if ([string]::IsNullOrEmpty($oldCheckpoint)) {
            Remove-Item Env:HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE -ErrorAction SilentlyContinue
        }
        else {
            $env:HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE = $oldCheckpoint
        }
        Remove-Item Env:HAIRGPU_FROZEN_ASSET_MANIFEST -ErrorAction SilentlyContinue
        Remove-Item Env:HAIRGPU_FORMAL_SESSION_ID -ErrorAction SilentlyContinue
        Remove-Item Env:HAIRGPU_FORMAL_COMMIT -ErrorAction SilentlyContinue
        Exit-FormalHostGuard
    }
}


# ----------------------------------------------------------------------
# 70.27 soak thermal-stability hardening.
#
# Formal thresholds are not weakened. The GPU is brought to a repeatable
# loaded thermal state using a balanced B0/P Pilot pair, and the exact four-run
# Soak matrix is exercised outside sessions\ before thesis evidence starts.
# ----------------------------------------------------------------------
function Get-NvidiaFormalGpuState {
    $nvidia = Get-Command nvidia-smi.exe -ErrorAction SilentlyContinue
    if ($null -eq $nvidia) {
        throw "nvidia-smi.exe is required for formal GPU thermal conditioning."
    }

    $raw = @(Get-NvidiaQueryRows -Query "index,temperature.gpu,clocks.current.graphics,utilization.gpu,pstate,power.draw,power.limit")

    $fields = @(([string]$raw[0]).Split(',') | ForEach-Object { $_.Trim() })
    if ($fields.Count -lt 7) {
        throw "Unexpected nvidia-smi thermal-state output: $($raw[0])"
    }

    $culture = [System.Globalization.CultureInfo]::InvariantCulture
    return [PSCustomObject]@{
        index = [int]::Parse($fields[0], $culture)
        temperatureC = [double]::Parse($fields[1], $culture)
        graphicsClockMHz = [double]::Parse($fields[2], $culture)
        utilizationPercent = [double]::Parse($fields[3], $culture)
        pstate = [string]$fields[4]
        powerDrawW = [double]::Parse($fields[5], $culture)
        powerLimitW = [double]::Parse($fields[6], $culture)
    }
}

function Invoke-SoakThermalConditioning {
    param(
        [Parameter(Mandatory = $true)]$Session,
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][string]$Label
    )

    Assert-SessionInvariant -Session $Session | Out-Null
    Assert-FrozenInputs -Session $Session
    Assert-HardwareProfileReady -Session $Session
    Assert-NewOutputDirectory -Path $Root
    New-Item -ItemType Directory -Path $Root -Force | Out-Null

    $hardwareProfiles = Read-JsonFile -Path (
        Join-Path $Repo "benchmarks\novelty01\hardware_profiles.json"
    )
    $executionContract = $hardwareProfiles.profiles.measurement_rtx4070ti_super.executionContract
    [double]$maximumTemperatureC = [double]$executionContract.maximumGpuTemperatureCelsius

    [int]$maximumCycles = 6
    [int]$requiredStableCycles = 3
    [double]$maximumEndpointSpreadC = 3.0
    $states = @()
    $stable = $false
    [double]$stableSpreadC = [double]::PositiveInfinity

    Write-Host ""
    Write-Host "============================================================"
    Write-Host "SOAK THERMAL CONDITIONING (NOT THESIS EVIDENCE)"
    Write-Host "============================================================"
    Write-Host "Label                     : $Label"
    Write-Host "Load                      : counterbalanced B0/P Pilot S13"
    Write-Host "Required stable cycles    : $requiredStableCycles"
    Write-Host "Endpoint temperature span : <= $maximumEndpointSpreadC C"
    Write-Host "Maximum GPU temperature   : <= $maximumTemperatureC C"
    Write-Host "Formal thresholds         : UNCHANGED"
    Write-Host "============================================================"

    for ($cycle = 1; $cycle -le $maximumCycles; ++$cycle) {
        $cycleOutput = Join-Path $Root ("cycle_{0:D2}" -f $cycle)

        # Non-strict, non-evidence load. Both methods are used so conditioning
        # does not favor B0 or P.
        Invoke-Matrix `
            -Session $Session `
            -Profile "pilot" `
            -Scenarios "S13" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output $cycleOutput `
            -ExpectedRunCount 2

        Start-Sleep -Milliseconds 500
        $gpu = Get-NvidiaFormalGpuState
        $state = [PSCustomObject]@{
            cycle = $cycle
            capturedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
            temperatureC = [double]$gpu.temperatureC
            graphicsClockMHz = [double]$gpu.graphicsClockMHz
            utilizationPercent = [double]$gpu.utilizationPercent
            pstate = [string]$gpu.pstate
            powerDrawW = [double]$gpu.powerDrawW
            powerLimitW = [double]$gpu.powerLimitW
        }
        $states += $state

        Write-Host ("Thermal cycle {0}: temp={1:N1}C clock={2:N0}MHz util={3:N0}% pstate={4} power={5:N1}/{6:N1}W" -f `
            $cycle, $state.temperatureC, $state.graphicsClockMHz, `
            $state.utilizationPercent, $state.pstate, $state.powerDrawW, $state.powerLimitW)

        if ([double]$state.temperatureC -gt $maximumTemperatureC) {
            $failure = [ordered]@{
                schema = "hairsystem-soak-thermal-conditioning-v1"
                status = "FAIL"
                reason = "maximum_gpu_temperature_exceeded"
                label = $Label
                maximumTemperatureC = $maximumTemperatureC
                states = @($states)
            }
            Write-JsonFile -Value $failure -Path (Join-Path $Root "thermal_conditioning.json")
            throw "GPU exceeded the unchanged formal maximum temperature during conditioning. Observed=$($state.temperatureC)C Limit=$maximumTemperatureC C"
        }

        if ($states.Count -ge $requiredStableCycles) {
            $window = @($states | Select-Object -Last $requiredStableCycles)
            $temperatures = @($window | ForEach-Object { [double]$_.temperatureC })
            [double]$windowMaximum = ($temperatures | Measure-Object -Maximum).Maximum
            [double]$windowMinimum = ($temperatures | Measure-Object -Minimum).Minimum
            $stableSpreadC = $windowMaximum - $windowMinimum
            if ($stableSpreadC -le $maximumEndpointSpreadC) {
                $stable = $true
                break
            }
        }
    }

    $result = [ordered]@{
        schema = "hairsystem-soak-thermal-conditioning-v1"
        status = if ($stable) { "PASS" } else { "FAIL" }
        formalEvidence = $false
        label = $Label
        methodBalance = "counterbalanced B0/P"
        profile = "pilot"
        scenario = "S13"
        maximumCycles = $maximumCycles
        requiredStableCycles = $requiredStableCycles
        maximumEndpointSpreadC = $maximumEndpointSpreadC
        observedStableSpreadC = if ([double]::IsPositiveInfinity($stableSpreadC)) { $null } else { $stableSpreadC }
        maximumTemperatureC = $maximumTemperatureC
        thresholdsChanged = $false
        states = @($states)
        completedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
    }
    Write-JsonFile -Value $result -Path (Join-Path $Root "thermal_conditioning.json")

    if (-not $stable) {
        throw "GPU did not reach a repeatable loaded thermal plateau before Soak. Required endpoint spread <= $maximumEndpointSpreadC C across $requiredStableCycles consecutive B0/P load cycles."
    }
    Write-Host ("Soak thermal conditioning: PASS (endpoint spread={0:N1}C)" -f $stableSpreadC) -ForegroundColor Green
}


function Invoke-PreFormalQualificationSuite {
    param([Parameter(Mandatory = $true)]$Session)

    Assert-HardwareProfileReady -Session $Session
    Assert-FreeDiskSpace -Path $OutputRoot -MinimumFreeGiB 20.0

    $root = Join-Path (Join-Path $OutputRoot "qualification") ([string]$Session.Value.sessionId)
    Assert-NewOutputDirectory -Path $root
    New-Item -ItemType Directory -Path $root -Force | Out-Null

    Write-Host ""
    Write-Host "============================================================"
    Write-Host "PRE-FORMAL QUALIFICATION (NOT THESIS EVIDENCE)"
    Write-Host "============================================================"
    Write-Host "1) P/B0 Performance S01 repeated 3x: reproduce the former 0xC0000005 path"
    Write-Host "2) Representative Performance S01/S07/S13/S16/S17/S18"
    Write-Host "3) Determinism S01 repeated 3x"
    Write-Host "4) Ground-truth stress S13 with formal profile"
    Write-Host "5) Loaded B0/P thermal conditioning until a stable endpoint plateau"
    Write-Host "6) Exact full Soak S01/S13 B0/P before thesis evidence"
    Write-Host "Outputs stay outside sessions\\ and cannot be counted by FinalGate."
    Write-Host "============================================================"

    Invoke-Matrix `
        -Session $Session `
        -Profile "performance" `
        -Scenarios "S01" `
        -SeedList "1" `
        -RepeatCount 3 `
        -Output (Join-Path $root "performance_s01_repeat3") `
        -ExpectedRunCount 6 `
        -DiagnosticCheckpoints

    Invoke-Matrix `
        -Session $Session `
        -Profile "performance" `
        -Scenarios "S01,S07,S13,S16,S17,S18" `
        -SeedList "1" `
        -RepeatCount 1 `
        -Output (Join-Path $root "performance_representative") `
        -ExpectedRunCount 12 `
        -DiagnosticCheckpoints

    Invoke-Matrix `
        -Session $Session `
        -Profile "determinism" `
        -Scenarios "S01" `
        -SeedList "1" `
        -RepeatCount 3 `
        -Output (Join-Path $root "determinism_s01_repeat3") `
        -ExpectedRunCount 6 `
        -DiagnosticCheckpoints

    Invoke-Matrix `
        -Session $Session `
        -Profile "formal" `
        -Scenarios "S13" `
        -SeedList "1" `
        -RepeatCount 1 `
        -Output (Join-Path $root "ground_truth_repair_stress") `
        -ExpectedRunCount 2 `
        -DiagnosticCheckpoints

    Invoke-SoakThermalConditioning `
        -Session $Session `
        -Root (Join-Path $root "thermal_conditioning") `
        -Label "preformal_exact_soak"

    Invoke-Matrix `
        -Session $Session `
        -Profile "soak" `
        -Scenarios "S01,S13" `
        -SeedList "1" `
        -RepeatCount 1 `
        -Output (Join-Path $root "soak_full_prequalification") `
        -ExpectedRunCount 4 `
        -DiagnosticCheckpoints

    $summary = [ordered]@{
        schema = "hairsystem-preformal-qualification-v1"
        status = "PASS"
        formalEvidence = $false
        sessionId = [string]$Session.Value.sessionId
        formalCommit = [string]$Session.Value.formalCommit
        completedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
        checks = @(
            "performance_s01_repeat3",
            "performance_representative",
            "determinism_s01_repeat3",
            "ground_truth_repair_stress",
            "thermal_conditioning",
            "soak_full_prequalification"
        )
        crashDumpDirectory = Join-Path (Join-Path (Join-Path $OutputRoot "diagnostics") ([string]$Session.Value.sessionId)) "crash_dumps"
        checkpointLog = Join-Path (Join-Path (Join-Path $OutputRoot "diagnostics") ([string]$Session.Value.sessionId)) "viewer_checkpoints.log"
    }
    Write-JsonFile -Value $summary -Path (Join-Path $root "qualification_result.json")
    Write-Host "Pre-formal qualification: PASS" -ForegroundColor Green
}

function Verify-LocalBranches {
    param([Parameter(Mandatory = $true)]$Session)

    Assert-SessionInvariant -Session $Session | Out-Null
    $before = Join-Path $Session.Directory "integrity\local_branches_before.txt"
    if (-not (Test-Path -LiteralPath $before -PathType Leaf)) {
        throw "Prepare branch inventory is missing: $before"
    }

    $after = Join-Path $Session.Directory "integrity\local_branches_after.txt"
    Save-LocalBranchInventory -Path $after

    $difference = Compare-Object `
        -ReferenceObject (Get-Content -LiteralPath $before) `
        -DifferenceObject (Get-Content -LiteralPath $after)

    if ($difference) {
        $difference | Out-String |
            Set-Content `
                -LiteralPath (
                    Join-Path $Session.Directory "integrity\LOCAL_BRANCH_CHANGE_DETECTED.txt"
                ) `
                -Encoding UTF8
        Set-ObjectProperty `
            -Object $Session.Value `
            -Name "status" `
            -Value "INVALID_LOCAL_BRANCH_CHANGE"
        Save-Session -Session $Session
        throw "Local branch inventory changed. Formal evidence is invalid."
    }

    $result = [ordered]@{
        status = "PASS"
        branchesUnchanged = $true
        beforeSha256 = (
            Get-FileHash -LiteralPath $before -Algorithm SHA256
        ).Hash.ToLowerInvariant()
        afterSha256 = (
            Get-FileHash -LiteralPath $after -Algorithm SHA256
        ).Hash.ToLowerInvariant()
        verifiedAtUtc = (Get-Date).ToUniversalTime().ToString("o")
    }

    Write-JsonFile `
        -Value $result `
        -Path (
            Join-Path $Session.Directory "integrity\branch_integrity_result.json"
        )
    Add-CompletedStage -Session $Session -Name "VerifyBranches"
}

# Paired 100-run thesis design is fixed, not user-selectable. Every counted
# condition has a matched B0/P pair; FinalGate requires exactly 50 runs each.
if ($Seeds -ne $ExpectedReducedSeeds) {
    throw "Paired 100-run thesis runner requires -Seeds `"$ExpectedReducedSeeds`". Observed=$Seeds"
}
if ($Repetitions -ne $ExpectedReducedRepetitions) {
    throw "Paired 100-run thesis runner requires -Repetitions $ExpectedReducedRepetitions. Observed=$Repetitions"
}

New-Item -ItemType Directory -Path $OutputRoot -Force | Out-Null
New-Item -ItemType Directory -Path $SessionsRoot -Force | Out-Null

switch ($Stage) {
    "Prepare" {
        $identity = Get-RepositoryIdentity
        Assert-CleanWorktree
        if (-not $SessionId) {
            $SessionId = "{0}_{1}" -f (
                Get-Date -Format "yyyyMMdd_HHmmss"
            ), $identity.Head.Substring(0, 8)
        }
        if ($SessionId -notmatch "^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}$" -or $SessionId.EndsWith(".") -or $SessionId -match "^(?i:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)") {
            throw "SessionId contains unsupported characters: $SessionId"
        }

        $sessionDirectory = Join-Path $SessionsRoot $SessionId
        if (Test-Path -LiteralPath $sessionDirectory) {
            throw "Session already exists. Refusing overwrite: $sessionDirectory"
        }
        # Validate identity and execute Prepare only after checking the session path.
        $preparedNative=$null
        Invoke-StaticContractChecks -PreparedNative ([ref]$preparedNative)
        if ($null -eq $preparedNative) { throw 'Missing prepared native identity.' }
        Assert-CleanWorktree
        $afterPrepare=Get-RepositoryIdentity
        if ($afterPrepare.Head -cne $identity.Head -or $afterPrepare.Tree -cne $identity.Tree -or $afterPrepare.Branch -cne $identity.Branch) { throw 'Source identity changed during preparation.' }
        $approved=$null
        if ($ArtifactMode -eq 'ApprovedArtifact') { $approved=Get-CurrentApprovedArtifacts }

        foreach ($relative in @(
            "environment", "integrity", "logs", "smoke", "pilot",
            "quality", "performance", "determinism", "soak", "report", "archive"
        )) {
            New-Item `
                -ItemType Directory `
                -Path (Join-Path $sessionDirectory $relative) `
                -Force |
                Out-Null
        }

        $before = Join-Path $sessionDirectory "integrity\local_branches_before.txt"
        Save-LocalBranchInventory -Path $before
        Capture-Hardware -EnvironmentDirectory (
            Join-Path $sessionDirectory "environment"
        )

        $sessionValue = [ordered]@{
            schema = "hairgpu-thesis-formal-session-v2"
            measurementEngine = "native-cpp"
            executableTopology = "single-image-v1"
            prepareBuildLogPath = $preparedNative.buildLogPath
            prepareBuildLogSha256 = $preparedNative.buildLogSha256
            artifactMode = $ArtifactMode
            prepareNativeSha256 = $preparedNative.sha256
            prepareNativeSignerThumbprint = $preparedNative.signerThumbprint
            approvedManifestSha256 = $(if ($null -ne $approved) { $approved.manifestSha256 } else { "" })
            status = "PREPARED"
            sessionId = $SessionId
            repository = $identity.Origin
            repositoryPath = $Repo
            canonicalScenarioRoot = (
                Join-Path $Repo "benchmarks\novelty01\sgapt_scenarios"
            )
            branch = $identity.Branch
            formalCommit = $identity.Head
            sourceTreeSha = $identity.Tree
            createdAtUtc = (Get-Date).ToUniversalTime().ToString("o")
            operator = $Operator
            outputDirectory = $sessionDirectory
            localBranchInventorySha256 = (
                Get-FileHash -LiteralPath $before -Algorithm SHA256
            ).Hash.ToLowerInvariant()
            comparisonMethods = @("B0", "P")
            sameBinary = $true
            sameCommit = $true
            schedule = "counterbalanced"
            seedAlgorithm = "sha256-scenario-physical-input-v2"
            seeds = @(1)
            repetitions = 1
            samplingPolicy = $ReducedSamplingPolicy
            expectedFormalRunCount = 100
            expectedMethodRunCount = 50
            comparisonLabels = [ordered]@{
                B0 = "PRE-NOVELTY BASELINE"
                P = "POST-NOVELTY SG-APT"
            }
            completedStages = @("Prepare")
            branchCreated = $false
            committed = $false
            pushed = $false
        }

        Write-JsonFile `
            -Value $sessionValue `
            -Path (Join-Path $sessionDirectory "formal_session.json")
        Set-Content `
            -LiteralPath $CurrentSessionPointer `
            -Value $SessionId `
            -Encoding UTF8

        Write-Host "Prepared isolated formal session: $sessionDirectory"
        Write-Host "Reduced thesis design: 100 total runs / 50 B0 / 50 P"
        Write-Host "Hardware profile to complete later: $(Join-Path $sessionDirectory 'environment\hardware_profile.json')"
    }

    "Asset" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Prepare")
        Assert-SessionInvariant -Session $session | Out-Null

        $assetManifest = Join-Path $session.Directory "asset\frozen_asset_manifest.json"
        if (Test-Path -LiteralPath $assetManifest) {
            throw "Asset evidence already exists. Create a new session instead of overwriting it."
        }

        Build-FormalRelease -Session $session

        $viewer = Join-Path $Repo "bin\Release\HairSystem\HairSystem.exe"
        $native = Assert-NativeFormalTool -Session $session
        $gitExe = (Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
        $template = Join-Path $Repo "docs\sample_assets\novelty01_100k_asset_manifest.json"
        $bundle = Join-Path $session.Directory "asset"

        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--preflight", $Repo, (Join-Path $session.Directory "integrity\novelty01_preflight.json"), "required", "clean") `
            -Label "Novelty01 source preflight"

        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--freeze-formal-asset", $template, $bundle, $viewer, $Repo, $gitExe, $Operator, "create") `
            -Label "Generate and freeze canonical 100k asset"

        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--verify-formal-asset", $bundle, $viewer) `
            -Label "Verify canonical 100k asset"

        $frozen = Read-JsonFile -Path $assetManifest
        if ($frozen.freezeStatus -ne "FROZEN") {
            throw "Frozen asset manifest did not reach FROZEN status."
        }
        if (
            [int]$frozen.generation.displayStrandCount -ne 100000 -or
            [int]$frozen.generation.primaryGuideStrandCount -ne 4000 -or
            [int]$frozen.generation.followersPerGuide -ne 24 -or
            [int]$frozen.generation.particlesPerGuide -ne 128 -or
            [int]$frozen.generation.solverIterations -ne 6 -or
            [int]$frozen.generation.groupsPerBlock -ne 32
        ) {
            throw "Frozen asset generation contract mismatch."
        }

        Set-ObjectProperty `
            -Object $session.Value `
            -Name "assetManifestSha256" `
            -Value (
                Get-FileHash -LiteralPath $assetManifest -Algorithm SHA256
            ).Hash.ToLowerInvariant()
        Set-ObjectProperty `
            -Object $session.Value `
            -Name "assetBundleSha256" `
            -Value ([string]$frozen.bundleSha256).ToLowerInvariant()
        Set-ObjectProperty `
            -Object $session.Value `
            -Name "canonicalScenarioTreeSha256" `
            -Value (
                Get-DirectoryDigest -Path (
                    Join-Path $Repo "benchmarks\novelty01\sgapt_scenarios"
                )
            )
        Set-ObjectProperty `
            -Object $session.Value `
            -Name "status" `
            -Value "ASSET_FROZEN"
        Save-Session -Session $session

        # Fail early on the previously crashing P/Performance path and the next
        # unvisited formal stages. Qualification output is deliberately outside
        # the session directory and is never thesis evidence.
        Invoke-PreFormalQualificationSuite -Session $session

        Add-CompletedStage -Session $session -Name "Asset"
    }

    "ScreeningPair" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Prepare","Asset")
        if ((@($session.Value.completedStages) -join ',') -cne 'Prepare,Asset') { throw 'Screening requires a frozen session before any formal measurement.' }
        Invoke-Matrix -Session $session -Profile "performance" -Scenarios "S14" -SeedList "1" -RepeatCount 1 -Output (Join-Path $OutputRoot "screening\$($session.Value.sessionId)\pair") -ExpectedRunCount 2
    }
    "ScreeningThree" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Prepare","Asset")
        if ((@($session.Value.completedStages) -join ',') -cne 'Prepare,Asset') { throw 'Screening requires a frozen session before any formal measurement.' }
        $pairPath=Join-Path $OutputRoot "screening\$($session.Value.sessionId)\pair"
        Assert-MatrixSummaryContract -Output $pairPath -Profile "performance" -ExpectedRuns 2
        Invoke-Matrix -Session $session -Profile "performance" -Scenarios "S01,S11,S14" -SeedList "1" -RepeatCount 1 -Output (Join-Path $OutputRoot "screening\$($session.Value.sessionId)\three") -ExpectedRunCount 6
    }

    "Smoke" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Asset")
        Invoke-Matrix `
            -Session $session `
            -Profile "smoke" `
            -Scenarios "S01,S06,S11,S17,S18" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output (Join-Path $session.Directory "smoke\B0_vs_P") `
            -ExpectedRunCount 10
        Add-CompletedStage -Session $session -Name "Smoke"
    }

    "Pilot" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Smoke")
        Invoke-Matrix `
            -Session $session `
            -Profile "pilot" `
            -Scenarios "S01,S07,S13,S16,S17" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output (Join-Path $session.Directory "pilot\B0_vs_P") `
            -ExpectedRunCount 10
        Add-CompletedStage -Session $session -Name "Pilot"
    }

    "Quality" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Pilot")
        Assert-HardwareProfileReady -Session $session
        Invoke-Matrix `
            -Session $session `
            -Profile "formal" `
            -Scenarios "all" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output (Join-Path $session.Directory "quality\B0_vs_P") `
            -ExpectedRunCount 36
        Add-CompletedStage -Session $session -Name "Quality"
    }

    "Performance" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Quality")
        Assert-HardwareProfileReady -Session $session
        Invoke-Matrix `
            -Session $session `
            -Profile "performance" `
            -Scenarios "all" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output (Join-Path $session.Directory "performance\B0_vs_P") `
            -ExpectedRunCount 36
        Add-CompletedStage -Session $session -Name "Performance"
    }

    "Determinism" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Performance")
        Assert-HardwareProfileReady -Session $session
        Invoke-Matrix `
            -Session $session `
            -Profile "determinism" `
            -Scenarios "S01" `
            -SeedList "1" `
            -RepeatCount 2 `
            -Output (Join-Path $session.Directory "determinism\B0_vs_P") `
            -ExpectedRunCount 4
        Add-CompletedStage -Session $session -Name "Determinism"
    }

    "Soak" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Determinism")
        Assert-HardwareProfileReady -Session $session
        Assert-FreeDiskSpace -Path $OutputRoot -MinimumFreeGiB 20.0

        $preSoakRoot = Join-Path (
            Join-Path $OutputRoot "pre_soak_conditioning"
        ) ([string]$session.Value.sessionId)
        Invoke-SoakThermalConditioning `
            -Session $session `
            -Root $preSoakRoot `
            -Label "official_soak_entry"

        Invoke-Matrix `
            -Session $session `
            -Profile "soak" `
            -Scenarios "S01,S13" `
            -SeedList "1" `
            -RepeatCount 1 `
            -Output (Join-Path $session.Directory "soak\B0_vs_P") `
            -ExpectedRunCount 4
        Add-CompletedStage -Session $session -Name "Soak"
    }

    "Report" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Soak")
        Assert-SessionInvariant -Session $session | Out-Null
        Assert-FrozenInputs -Session $session
        Assert-FormalEvidenceReadyForReport -Session $session

        $reportPath = Join-Path $session.Directory "report\thesis_statistical_report.json"
        if (Test-Path -LiteralPath $reportPath -PathType Leaf) {
            throw "Report already exists. Refusing overwrite: $reportPath"
        }

        $native = Assert-NativeFormalTool -Session $session
        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--formal-report", $session.Directory, "70.29") `
            -Label "Generate thesis statistical report"
        Add-CompletedStage -Session $session -Name "Report"
    }

    "VerifyBranches" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("Report")
        $branchResult = Join-Path $session.Directory "integrity\branch_integrity_result.json"
        if (Test-Path -LiteralPath $branchResult -PathType Leaf) {
            throw "Local branch integrity result already exists. Refusing overwrite: $branchResult"
        }
        Verify-LocalBranches -Session $session
        Write-Host "Local branch inventory is unchanged."
    }

    "FinalGate" {
        $session = Load-Session
        Assert-CompletedStages `
            -Session $session `
            -Required @("Report", "VerifyBranches")
        Assert-HardwareProfileReady -Session $session
        Assert-SessionInvariant -Session $session | Out-Null
        Assert-FrozenInputs -Session $session

        $gateResult = Join-Path $session.Directory "integrity\final_gate.json"
        if (Test-Path -LiteralPath $gateResult -PathType Leaf) {
            throw "Final gate result already exists. Refusing overwrite: $gateResult"
        }

        $native = Assert-NativeFormalTool -Session $session
        Invoke-NativeChecked `
            -FilePath $native `
            -Arguments @("--formal-final-gate", $session.Directory, "70.29") `
            -Label "Thesis final integrity gate"

        Set-ObjectProperty `
            -Object $session.Value `
            -Name "status" `
            -Value "FORMAL_COMPLETE_VALID"
        Save-Session -Session $session
        Add-CompletedStage -Session $session -Name "FinalGate"
    }

    "Archive" {
        $session = Load-Session
        Assert-CompletedStages -Session $session -Required @("FinalGate")
        Assert-FreeDiskSpace -Path $OutputRoot -MinimumFreeGiB 10.0

        $gateResult = Join-Path $session.Directory "integrity\final_gate.json"
        if (-not (Test-Path -LiteralPath $gateResult -PathType Leaf)) {
            throw "Final gate result is missing. Run Stage=FinalGate first."
        }

        $gate = Read-JsonFile -Path $gateResult
        if ($gate.status -ne "PASS") {
            throw "Cannot archive an invalid formal session."
        }

        $archives = Join-Path $OutputRoot "archives"
        New-Item -ItemType Directory -Path $archives -Force | Out-Null
        $destination = Join-Path $archives ("$($session.Value.sessionId).zip")
        if (Test-Path -LiteralPath $destination) {
            throw "Archive already exists. Refusing overwrite: $destination"
        }

        . (Join-Path $Repo 'tools\final_stage\FormalArchive.ps1')
        New-VerifiedFormalArchive -SessionDirectory $session.Directory -Destination $destination

        $archiveHash = (
            Get-FileHash -LiteralPath $destination -Algorithm SHA256
        ).Hash.ToLowerInvariant()

        Set-Content `
            -LiteralPath "$destination.sha256" `
            -Value "$archiveHash  $([IO.Path]::GetFileName($destination))" `
            -Encoding ASCII

        Set-ObjectProperty `
            -Object $session.Value `
            -Name "archivePath" `
            -Value $destination
        Set-ObjectProperty `
            -Object $session.Value `
            -Name "archiveSha256" `
            -Value $archiveHash
        Save-Session -Session $session
        Add-CompletedStage -Session $session -Name "Archive"

        Write-Host "Archive: $destination"
        Write-Host "SHA-256: $archiveHash"
    }
}
