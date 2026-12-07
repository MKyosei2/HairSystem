# Read-only verification of artifacts already deployed by the authorized release owner.
# The manifest digest and signer must be supplied independently by that owner.
function Assert-ApprovedArtifactMetadata {
    param($Manifest,[string]$Commit,[string]$Tree,[string]$Revision,[string]$Signer)
    if ($Commit -notmatch '^[0-9a-fA-F]{40}$' -or $Tree -notmatch '^[0-9a-fA-F]{40}$' -or $Signer -notmatch '^[0-9a-fA-F]{40}$') { throw 'Explicit commit/tree/signer required.' }
    if ($Manifest.schema -cne 'hairsystem-approved-artifacts-v2' -or $Manifest.executableTopology -cne 'single-image-v1' -or $Manifest.commit -ine $Commit -or $Manifest.sourceTreeSha -ine $Tree -or $Manifest.formalRevision -cne $Revision -or $Manifest.configuration -cne 'Release' -or $Manifest.platform -cne 'x64' -or $Manifest.signerThumbprint -ine $Signer -or $Manifest.formalBuild -isnot [bool] -or -not $Manifest.formalBuild -or $Manifest.step0ProfileEnabled -isnot [bool] -or $Manifest.step0ProfileEnabled) { throw 'Approved artifact metadata mismatch.' }
    if ($Manifest.PSObject.Properties['signingProviderMode'] -and $Manifest.signingProviderMode -ceq 'SignPath') {
        foreach ($name in @('signingRequestId','signingInputVerification','unsignedPreparationSha256','unsignedExecutableSha256','publisherSubject','publisherIssuer','timestampSignerThumbprint')) {
            if (-not $Manifest.PSObject.Properties[$name]) { throw "Missing SignPath manifest field: $name" }
        }
        if ($Manifest.signingRequestId -notmatch '^[A-Za-z0-9_-]{1,128}$' -or $Manifest.approvalReference -cne ('signpath:'+ $Manifest.signingRequestId) -or $Manifest.signingInputVerification -cne 'PE_PAYLOAD_UNCHANGED_V1' -or $Manifest.unsignedPreparationSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $Manifest.unsignedExecutableSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $Manifest.timestampSignerThumbprint -notmatch '^[0-9a-fA-F]{40}$' -or [string]::IsNullOrWhiteSpace($Manifest.publisherSubject) -or [string]::IsNullOrWhiteSpace($Manifest.publisherIssuer)) { throw 'Invalid SignPath release provenance.' }
    }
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
    $signPathPreparationBytes=$null
    if ($manifest.PSObject.Properties['signingProviderMode'] -and $manifest.signingProviderMode -ceq 'SignPath') {
        $prepPath=Join-Path (Split-Path -Parent $manifestFile) 'signpath_unsigned.json'
        $prepItem=Get-Item -LiteralPath $prepPath -Force -ErrorAction Stop
        if ($prepItem.PSIsContainer -or ($prepItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $prepItem.Length -gt 16MB) { throw 'Invalid SignPath unsigned preparation file.' }
        $signPathPreparationBytes=[IO.File]::ReadAllBytes($prepPath)
        $sha=[Security.Cryptography.SHA256]::Create()
        try { $prepDigest=([BitConverter]::ToString($sha.ComputeHash($signPathPreparationBytes))).Replace('-','') } finally { $sha.Dispose() }
        if ($prepDigest -ine $manifest.unsignedPreparationSha256) { throw 'SignPath preparation digest mismatch.' }
        $prep=([Text.Encoding]::UTF8.GetString($signPathPreparationBytes).TrimStart([char]0xFEFF) | ConvertFrom-Json)
        if ($prep.schema -cne 'hairsystem-signpath-unsigned-v1' -or $prep.commit -ine $Commit -or $prep.tree -ine $Tree -or $prep.expectedSigner -ine $Signer -or $prep.unsignedSha256 -ine $manifest.unsignedExecutableSha256 -or $prep.buildLogSha256 -ine $manifest.buildLogSha256 -or $prep.formalEvidence -ne $false) { throw 'SignPath preparation metadata mismatch.' }
        $unsignedInventory=@{}
        foreach ($entry in @($prep.files)) {
            if ($unsignedInventory.ContainsKey([string]$entry.path) -or [string]$entry.sha256 -notmatch '^[0-9a-fA-F]{64}$') { throw 'Invalid unsigned inventory.' }
            $unsignedInventory[[string]$entry.path]=[string]$entry.sha256
        }
        if ($unsignedInventory.Count -ne @($manifest.files).Count -or $unsignedInventory['bin/Release/HairSystem/HairSystem.exe'] -ine $manifest.unsignedExecutableSha256) { throw 'SignPath unsigned inventory mismatch.' }
        foreach ($entry in @($manifest.files)) {
            if (-not $unsignedInventory.ContainsKey([string]$entry.path) -or ($entry.path -ine 'bin/Release/HairSystem/HairSystem.exe' -and $unsignedInventory[[string]$entry.path] -ine $entry.sha256)) { throw 'SignPath non-executable inventory mismatch.' }
        }
    }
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
    return [pscustomobject]@{manifest=$manifest;manifestSha256=$actual;manifestBytes=$bytes;signPathPreparationBytes=$signPathPreparationBytes;signatureEvidence=$signatureEvidence;buildLogPath=$BuildLogPath;viewerSha256=$expected[$viewerRel];nativeSha256=$expected[$viewerRel];signerThumbprint=$Signer.ToUpperInvariant()}
}

# Compare the unsigned PE to the publisher-signed PE, allowing only the
# checksum, security directory and appended certificate table/alignment.
function Assert-HairSystemSignedPeMatchesUnsigned {
    param([string]$Unsigned,[string]$Signed)
    function Get-PeSecurityLayout([byte[]]$Bytes) {
        if ($Bytes.Length -lt 256 -or [BitConverter]::ToUInt16($Bytes,0) -ne 0x5A4D) { throw 'Invalid DOS header.' }
        $pe=[long][BitConverter]::ToUInt32($Bytes,60)
        if ($pe -gt ($Bytes.Length-24) -or [BitConverter]::ToUInt32($Bytes,[int]$pe) -ne 0x4550) { throw 'Invalid PE header.' }
        $opt=$pe+24
        $size=[BitConverter]::ToUInt16($Bytes,[int]($pe+20))
        if ($size -lt 152 -or ($opt+$size) -gt $Bytes.Length -or [BitConverter]::ToUInt16($Bytes,[int]$opt) -ne 0x20B -or [BitConverter]::ToUInt32($Bytes,[int]($opt+108)) -lt 5) { throw 'Expected PE32+ security directory.' }
        $security=$opt+112+32
        [pscustomobject]@{checksum=[int]($opt+64);security=[int]$security;offset=[long][BitConverter]::ToUInt32($Bytes,[int]$security);size=[long][BitConverter]::ToUInt32($Bytes,[int]($security+4))}
    }
    foreach ($file in @($Unsigned,$Signed)) {
        $item=Get-Item -LiteralPath $file -Force -ErrorAction Stop
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -gt 128MB) { throw 'Invalid PE comparison input.' }
    }
    $u=[IO.File]::ReadAllBytes($Unsigned)
    $v=[IO.File]::ReadAllBytes($Signed)
    $a=Get-PeSecurityLayout $u
    $b=Get-PeSecurityLayout $v
    if ($a.offset -ne 0 -or $a.size -ne 0 -or $a.checksum -ne $b.checksum -or $a.security -ne $b.security -or $b.offset -lt $u.Length -or ($b.offset-$u.Length) -gt 7 -or ($b.offset % 8) -ne 0 -or $b.size -lt 8 -or ($b.offset+$b.size) -ne $v.Length) { throw 'Unexpected Authenticode PE layout change.' }
    for ($i=$u.Length;$i -lt $b.offset;$i++) { if ($v[$i] -ne 0) { throw 'Nonzero signing alignment bytes.' } }
    $prefix=New-Object byte[] $u.Length
    [Array]::Copy($v,0,$prefix,0,$u.Length)
    [Array]::Clear($u,$a.checksum,4)
    [Array]::Clear($u,$a.security,8)
    [Array]::Clear($prefix,$a.checksum,4)
    [Array]::Clear($prefix,$a.security,8)
    $sha=[Security.Cryptography.SHA256]::Create()
    try {
        $h1=[Convert]::ToBase64String($sha.ComputeHash($u))
        $h2=[Convert]::ToBase64String($sha.ComputeHash($prefix))
        if ($h1 -cne $h2) { throw 'Publisher-signed PE payload differs from the built executable.' }
    } finally { $sha.Dispose() }
}
