# Read-only verification of artifacts already deployed by the authorized release owner.
# The manifest digest and signer must be supplied independently by that owner.
function Assert-ApprovedArtifactMetadata {
    param($Manifest,[string]$Commit,[string]$Tree,[string]$Revision,[string]$Signer)
    if ($Commit -notmatch '^[0-9a-fA-F]{40}$' -or $Tree -notmatch '^[0-9a-fA-F]{40}$' -or $Signer -notmatch '^[0-9a-fA-F]{40}$') { throw 'Explicit commit/tree/signer required.' }
    if ($Manifest.schema -cne 'hairsystem-approved-artifacts-v2' -or $Manifest.executableTopology -cne 'single-image-v1' -or $Manifest.commit -ine $Commit -or $Manifest.sourceTreeSha -ine $Tree -or $Manifest.formalRevision -cne $Revision -or $Manifest.configuration -cne 'Release' -or $Manifest.platform -cne 'x64' -or $Manifest.signerThumbprint -ine $Signer -or $Manifest.formalBuild -isnot [bool] -or -not $Manifest.formalBuild -or $Manifest.step0ProfileEnabled -isnot [bool] -or $Manifest.step0ProfileEnabled) { throw 'Approved artifact metadata mismatch.' }
    if ([string]$Manifest.buildLogSha256 -notmatch '^[0-9a-fA-F]{64}$' -or [string]::IsNullOrWhiteSpace([string]$Manifest.approvalReference)) { throw 'Approved build log hash and authorization reference required.' }
}
function Get-FormalApprovedArtifacts {
    param([string]$Repo,[string]$ManifestPath,[string]$ManifestSha256,[string]$Commit,[string]$Tree,[string]$Revision,[string]$Signer,[string]$BuildLogPath='')
    if ($ManifestSha256 -notmatch '^[0-9a-fA-F]{64}$') { throw 'Independently supplied approved manifest SHA-256 required.' }
    $manifestFile=(Resolve-Path -LiteralPath $ManifestPath -ErrorAction Stop).ProviderPath
    $manifestItem=Get-Item -LiteralPath $manifestFile -Force
    if (($manifestItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $manifestItem.Length -gt 16MB) { throw 'Invalid approved manifest file.' }
    $bytes=[IO.File]::ReadAllBytes($manifestFile)
    if ($bytes.Length -gt 16MB) { throw 'Approved manifest exceeded size limit.' }
    $sha=[Security.Cryptography.SHA256]::Create()
    try { $actual=([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
    if ($actual -ine $ManifestSha256) { throw 'Approved manifest SHA-256 mismatch.' }
    $manifest=([Text.Encoding]::UTF8.GetString($bytes).TrimStart([char]0xFEFF) | ConvertFrom-Json)
    Assert-ApprovedArtifactMetadata -Manifest $manifest -Commit $Commit -Tree $Tree -Revision $Revision -Signer $Signer
    if (-not $BuildLogPath) { $BuildLogPath=Join-Path (Split-Path -Parent $manifestFile) 'formal_release_build.log' }
    if ((Get-FileHash -LiteralPath $BuildLogPath -Algorithm SHA256 -ErrorAction Stop).Hash -ine $manifest.buildLogSha256) { throw 'Approved build log hash mismatch.' }
    $viewerRel='bin/Release/HairSystem/HairSystem.exe'
    $expected=@{}
    foreach ($entry in @($manifest.files)) {
        $relative=[string]$entry.path
        if ($relative -notmatch '^bin/Release/HairSystem/[A-Za-z0-9_. /-]+$' -or $relative -match '(^|/)\.{1,2}(/|$)|//|[. ](/|$)' -or $relative -notmatch '\.(exe|dll|cso|hlsl)$' -or [string]$entry.sha256 -notmatch '^[0-9a-fA-F]{64}$' -or $expected.ContainsKey($relative)) { throw "Invalid or duplicate approved runtime path: $relative" }
        $expected[$relative]=([string]$entry.sha256).ToLowerInvariant()
    }
    if (-not $expected.ContainsKey($viewerRel) -or @($expected.Keys | Where-Object { $_ -match '\.exe$' }).Count -ne 1) { throw 'Approved manifest must pin exactly one HairSystem.exe.' }
    $root=[IO.Path]::GetFullPath($Repo).TrimEnd('\')
    $actualFiles=@{}
    foreach ($folder in @('bin\Release\HairSystem')) {
        $directory=Join-Path $root $folder
        $cursor=Get-Item -LiteralPath $directory -Force -ErrorAction Stop
        while ($null -ne $cursor) {
            if ($cursor.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point in approved deployment path: $($cursor.FullName)" }
            if ($cursor.FullName -ieq $root) { break }
            $cursor=$cursor.Parent
        }
        $pending=New-Object 'System.Collections.Generic.Queue[string]'
        $pending.Enqueue($directory)
        while ($pending.Count) {
            foreach ($item in @(Get-ChildItem -LiteralPath ($pending.Dequeue()) -Force -ErrorAction Stop)) {
                if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point in approved runtime: $($item.FullName)" }
                if ($item.PSIsContainer) { $pending.Enqueue($item.FullName); continue }
                if ($item.Extension -notin @('.exe','.dll','.cso','.hlsl')) { continue }
                $relative=$item.FullName.Substring($root.Length+1).Replace('\','/')
                if (-not $expected.ContainsKey($relative)) { throw "Unlisted runtime file: $relative" }
                if ((Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash -ine $expected[$relative]) { throw "Approved runtime hash mismatch: $relative" }
                $actualFiles[$relative]=$true
            }
        }
    }
    if ($actualFiles.Count -ne $expected.Count) { throw 'Approved runtime inventory incomplete.' }
    . (Join-Path $root 'tools\final_stage\Read-HairSystemBuildReceipt.ps1')
    $signatureEvidence=$null
    foreach ($relative in @($viewerRel)) {
        $signature=Get-AuthenticodeSignature -LiteralPath (Join-Path $root $relative)
        if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $Signer) { throw "Approved signer mismatch or invalid signature: $relative" }
        if($signature.SignerCertificate.Subject -eq $signature.SignerCertificate.Issuer -or $null -eq $signature.TimeStamperCertificate){throw 'ApprovedArtifact requires non-self-issued publisher signing and an Authenticode timestamp.'}
        $signatureEvidence=[pscustomobject]@{signer=(Get-HairSystemCertificateObservation -Certificate $signature.SignerCertificate);timestampSigner=(Get-HairSystemCertificateObservation -Certificate $signature.TimeStamperCertificate -Purpose Timestamp);authenticodeStatus=[string]$signature.Status;executionPermissionVerified=$false}
        if($manifest.PSObject.Properties['publisherSubject'] -and $manifest.publisherSubject -cne $signatureEvidence.signer.subject){throw 'Approved publisher subject mismatch.'}
        if($manifest.PSObject.Properties['publisherIssuer'] -and $manifest.publisherIssuer -cne $signatureEvidence.signer.issuer){throw 'Approved publisher issuer mismatch.'}
        if($manifest.PSObject.Properties['timestampSignerThumbprint'] -and $manifest.timestampSignerThumbprint -ine $signatureEvidence.timestampSigner.thumbprint){throw 'Approved timestamp signer mismatch.'}
        if ((Get-FileHash -LiteralPath (Join-Path $root $relative) -Algorithm SHA256).Hash -ine $expected[$relative]) { throw "Approved executable changed during signature verification: $relative" }
    }
    if ((Get-FileHash -LiteralPath $manifestFile -Algorithm SHA256).Hash -ine $actual -or (Get-FileHash -LiteralPath $BuildLogPath -Algorithm SHA256).Hash -ine $manifest.buildLogSha256) { throw 'Approved provenance changed during verification.' }
    return [pscustomobject]@{manifest=$manifest;manifestSha256=$actual;manifestBytes=$bytes;signatureEvidence=$signatureEvidence;buildLogPath=$BuildLogPath;viewerSha256=$expected[$viewerRel];nativeSha256=$expected[$viewerRel];signerThumbprint=$Signer.ToUpperInvariant()}
}
