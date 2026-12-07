# Read only a bounded build receipt. A receipt records bytes observed by
# MSBuild, not the source commit, a successful launch, or publisher trust.
function Read-HairSystemBuildReceipt {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$Executable,[string]$ExpectedProject='', [string]$ExpectedConfiguration='')
    $result=[ordered]@{status='RECEIPT_NOT_FOUND';path=($Executable+'.build-info.txt');currentSha256=$null;recordedSha256=$null;metadata=$null;signingReceiptStatus='NOT_CHECKED';signingReceipt=$null;error=$null;formalEvidence=$false;executionPermissionVerified=$false;sourceIdentityVerified=$false}
    try{
        $exe=(Resolve-Path -LiteralPath $Executable).ProviderPath
        $result.currentSha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
        $result.path=$exe+'.build-info.txt'
        if(-not [IO.File]::Exists($result.path)){return [pscustomobject]$result}
        $info=Get-Item -LiteralPath $result.path -Force
        if(($info.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $info.Length -gt 64KB){throw 'Invalid build receipt file.'}
        $before=(Get-FileHash -LiteralPath $result.path -Algorithm SHA256).Hash
        $data=@{}
        foreach($line in [IO.File]::ReadAllLines($result.path,[Text.Encoding]::UTF8)){
            $i=$line.IndexOf('=')
            if($i -le 0){throw 'Invalid build receipt line.'}
            $key=$line.Substring(0,$i)
            if($data.ContainsKey($key)){throw "Duplicate build receipt key: $key"}
            $data[$key]=$line.Substring($i+1)
        }
        if($data['schema'] -cne 'hairsystem-build-output-v1' -or $data['sha256'] -notmatch '^[0-9a-fA-F]{64}$' -or $data['formalEvidence'] -cne 'false'){throw 'Invalid receipt contract.'}
        if([IO.Path]::GetFullPath($data['targetPath']) -ine $exe -or ($ExpectedProject -and $data['project'] -cne $ExpectedProject) -or ($ExpectedConfiguration -and $data['configuration'] -cne $ExpectedConfiguration) -or $data['platform'] -cne 'x64'){throw 'Receipt target or configuration mismatch.'}
        if((Get-FileHash -LiteralPath $result.path -Algorithm SHA256).Hash -cne $before -or (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $result.currentSha256){throw 'Build receipt or executable changed during inspection.'}
        $result.metadata=$data
        $result.recordedSha256=$data['sha256'].ToLowerInvariant()
        $result.status=if($result.currentSha256 -ceq $result.recordedSha256){'BUILD_OUTPUT_HASH_MATCH'}else{'BYTES_CHANGED_SINCE_BUILD'}
        $result.signingReceiptStatus='NOT_FOUND'
        $signPath=$exe+'.signing-info.json'
        if([IO.File]::Exists($signPath)){
            try{
                $si=Get-Item -LiteralPath $signPath -Force
                if(($si.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $si.Length -gt 256KB){throw 'Invalid signing receipt file.'}
                $sr=Get-Content -LiteralPath $signPath -Raw -Encoding UTF8 | ConvertFrom-Json
                $sig=Get-AuthenticodeSignature -LiteralPath $exe
                if($sr.schema -cne 'hairsystem-signing-observation-v1' -or $sr.executable -ine $exe -or $sr.beforeSha256 -ine $result.recordedSha256 -or $sr.afterSha256 -ine $result.currentSha256 -or $sr.buildReceiptSha256 -ine $before -or $sr.beforeSignatureStatus -cne 'NotSigned' -or $sr.afterSignatureStatus -cne 'Valid' -or $sr.executionPermissionVerified -ne $false -or $sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $sr.signer.thumbprint -ine $sig.SignerCertificate.Thumbprint -or (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $result.currentSha256){throw 'Signing observation is stale or inconsistent.'}
                $result.signingReceipt=$sr
                $result.signingReceiptStatus='CONSISTENT_LOCAL_OBSERVATION'
                if($result.status -eq 'BYTES_CHANGED_SINCE_BUILD'){$result.status='SIGNING_OBSERVATION_MATCH'}
            }catch{$result.signingReceiptStatus='INVALID_OR_STALE'}
        }
    }catch{$result.status='RECEIPT_INVALID';$result.error=$_.Exception.Message}
    return [pscustomobject]$result
}

# Local certificate-chain observation only; Authenticode validates timestamps
# separately. Current-time chain status is not a Smart App Control decision.
function Get-HairSystemCertificateObservation {
    param($Certificate,[string]$Purpose='CodeSigning')
    if($null -eq $Certificate){return $null}
    $chain=New-Object Security.Cryptography.X509Certificates.X509Chain
    try{
        $chain.ChainPolicy.RevocationMode=[Security.Cryptography.X509Certificates.X509RevocationMode]::Offline
        $oid=if($Purpose -eq 'Timestamp'){'1.3.6.1.5.5.7.3.8'}else{'1.3.6.1.5.5.7.3.3'}
        [void]$chain.ChainPolicy.ApplicationPolicy.Add((New-Object Security.Cryptography.Oid($oid)))
        $ok=$chain.Build($Certificate)
        [pscustomobject]@{subject=$Certificate.Subject;issuer=$Certificate.Issuer;thumbprint=$Certificate.Thumbprint;notBefore=$Certificate.NotBefore.ToUniversalTime().ToString('o');notAfter=$Certificate.NotAfter.ToUniversalTime().ToString('o');selfIssued=($Certificate.Subject -eq $Certificate.Issuer);chainBuilt=$ok;chainCheck='CURRENT_TIME_OFFLINE_REVOCATION';chainStatus=@($chain.ChainStatus | ForEach-Object {[string]$_.Status});chainElements=@($chain.ChainElements | ForEach-Object {[pscustomobject]@{subject=$_.Certificate.Subject;issuer=$_.Certificate.Issuer;thumbprint=$_.Certificate.Thumbprint}})}
    }finally{$chain.Dispose()}
}
function Write-HairSystemSigningObservation {
    param([string]$Executable,[string]$BeforeSha256,[string]$BeforeSignatureStatus,[string]$BuildReceiptSha256='')
    $exe=(Resolve-Path -LiteralPath $Executable).ProviderPath
    $hash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    $sig=Get-AuthenticodeSignature -LiteralPath $exe
    if($BeforeSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $BeforeSignatureStatus -ne 'NotSigned' -or $sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate){throw 'Cannot record a successful signing transition.'}
    $record=[ordered]@{schema='hairsystem-signing-observation-v1';executable=$exe;beforeSha256=$BeforeSha256.ToLowerInvariant();afterSha256=$hash;beforeSignatureStatus=$BeforeSignatureStatus;afterSignatureStatus=[string]$sig.Status;buildReceiptSha256=$BuildReceiptSha256;signer=(Get-HairSystemCertificateObservation -Certificate $sig.SignerCertificate);timestampSigner=(Get-HairSystemCertificateObservation -Certificate $sig.TimeStamperCertificate -Purpose Timestamp);executionPermissionVerified=$false;formalEvidence=$false;observedAtUtc=[DateTime]::UtcNow.ToString('o')}
    if((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $hash){throw 'Executable changed during signing observation.'}
    $dest=$exe+'.signing-info.json'
    $tmp=$dest+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    [IO.File]::WriteAllText($tmp,($record|ConvertTo-Json -Depth 10),(New-Object Text.UTF8Encoding($false)))
    try{
        if([IO.File]::Exists($dest)){
            $backup=$dest+'.previous.'+[guid]::NewGuid().ToString('N')
            [IO.File]::Replace($tmp,$dest,$backup)
        }else{[IO.File]::Move($tmp,$dest)}
    }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
    return [pscustomobject]$record
}
