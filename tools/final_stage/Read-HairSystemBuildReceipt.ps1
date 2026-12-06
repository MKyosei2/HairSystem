# Read only a bounded build receipt. A receipt records bytes observed by
# MSBuild, not the source commit, a successful launch, or publisher trust.
function Read-HairSystemBuildReceipt {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$Executable,[string]$ExpectedProject='', [string]$ExpectedConfiguration='')
    $result=[ordered]@{status='RECEIPT_NOT_FOUND';path=($Executable+'.build-info.txt');currentSha256=$null;recordedSha256=$null;metadata=$null;error=$null;formalEvidence=$false;executionPermissionVerified=$false;sourceIdentityVerified=$false}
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
    }catch{$result.status='RECEIPT_INVALID';$result.error=$_.Exception.Message}
    return [pscustomobject]$result
}
