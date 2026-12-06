[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$BuildOutputDir,
    [string]$SubjectLike = 'HairSystem Internal Test Signing',
    [ValidateSet('CurrentUser','LocalMachine')]
    [string]$StoreScope = 'CurrentUser'
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\final_stage\Invoke-HairSystemNativeProcess.ps1')

function Find-SignTool {
    $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $roots = @(
        "${env:ProgramFiles(x86)}\Windows Kits\10\bin",
        "$env:ProgramFiles\Windows Kits\10\bin"
    ) | Where-Object { $_ -and (Test-Path $_) }

    foreach ($root in $roots) {
        $candidate = Get-ChildItem -Path $root -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\signtool\.exe$' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($candidate) { return $candidate.FullName }
    }

    return $null
}

try {
    if (!(Test-Path $BuildOutputDir)) {
        Write-Host "Build output not found. Skipping auto-sign." -ForegroundColor DarkYellow
        exit 0
    }

    $resolvedRoot = (Resolve-Path $BuildOutputDir).Path
    $cert = Get-ChildItem -Path "Cert:\$StoreScope\My" -ErrorAction SilentlyContinue |
        Where-Object {
            $_.HasPrivateKey -and $_.NotBefore -le (Get-Date) -and $_.NotAfter -ge (Get-Date) -and
            ($_.Subject -like "*$SubjectLike*" -or $_.FriendlyName -like "*$SubjectLike*") -and
            @($_.EnhancedKeyUsageList | Where-Object { $_.ObjectId -eq '1.3.6.1.5.5.7.3.3' }).Count -gt 0
        } |
        Sort-Object NotAfter -Descending |
        Select-Object -First 1

    if (-not $cert) {
        Write-Host "No local test signing certificate found. Auto-sign skipped." -ForegroundColor DarkYellow
        exit 0
    }

    $signtool = Find-SignTool
    if (-not $signtool) {
        Write-Host "signtool.exe not found. Auto-sign skipped." -ForegroundColor DarkYellow
        exit 0
    }

    $files = Get-ChildItem -Path $resolvedRoot -Recurse -File -Include *.exe,*.dll -ErrorAction SilentlyContinue |
        Sort-Object FullName -Unique

    if (-not $files) {
        Write-Host "No signable files found. Auto-sign skipped." -ForegroundColor DarkYellow
        exit 0
    }

    foreach ($file in $files) {
        $existing = Get-AuthenticodeSignature -LiteralPath $file.FullName
        if ($existing.Status -eq 'Valid') {
            Write-Host "Preserving existing valid signature: $($file.FullName)"
            continue
        }
        if ($existing.Status -ne 'NotSigned') {
            Write-Warning "Existing signature is not valid; optional auto-sign will not replace it: $($file.FullName)"
            continue
        }
        Write-Host "Auto-signing $($file.FullName)" -ForegroundColor Cyan
        $signArgs = @('sign','/fd','SHA256','/sha1',$cert.Thumbprint,'/s','My')
        if ($StoreScope -eq 'LocalMachine') { $signArgs += '/sm' }
        $signArgs += $file.FullName
        try {
            [void](Invoke-HairSystemNativeProcess -FilePath $signtool -Arguments $signArgs `
                -Label ("Auto-sign " + $file.Name) -EvidenceRoot (Join-Path $env:TEMP 'HairSystemAutoSigning') -TimeoutSeconds 300)
            $signature = Get-AuthenticodeSignature -LiteralPath $file.FullName
            if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $cert.Thumbprint) { throw "Signature status or signer mismatch: $($signature.Status)" }
        } catch {
            Write-Warning ("Optional auto-sign failed for " + $file.FullName + ": " + $_.Exception.Message)
        }
    }
}
catch {
    Write-Host "Auto-sign skipped: $($_.Exception.Message)" -ForegroundColor DarkYellow
}

exit 0
