# Read the exact September reference evidence. Never extract or execute an
# archive, install a certificate, or treat recorded PASS as current approval.
function Read-HistoricalAdmissionEvidence {
    [CmdletBinding()]
    param([string]$SessionDirectory='', [string]$Archive='', [string]$ExpectedArchiveSha256='')
    if([bool]$SessionDirectory -eq [bool]$Archive){throw 'Exactly one historical source is required.'}
    $expectedSession='thesis_7032_20260919_195059_703'
    $expectedCommit='21e206250d902912fc429c0c024dcc992f522466'
    $limit=4MB
    function Field($Object,[string]$Name){
        if($null -ne $Object -and $null -ne $Object.PSObject.Properties[$Name]){return $Object.PSObject.Properties[$Name].Value}
        return $null
    }
    function Read-BoundedRecord([IO.Stream]$Stream,[string]$Label){
        $buffer=New-Object byte[] 8192
        $memory=New-Object IO.MemoryStream
        $sha=[Security.Cryptography.SHA256]::Create()
        try{
            while(($n=$Stream.Read($buffer,0,$buffer.Length)) -gt 0){
                if($memory.Length+$n -gt $limit){throw "Historical JSON exceeds limit: $Label"}
                $memory.Write($buffer,0,$n)
            }
            $bytes=$memory.ToArray()
            $hash=[BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-','').ToLowerInvariant()
            $data=[Text.Encoding]::UTF8.GetString($bytes).TrimStart([char]0xfeff) | ConvertFrom-Json -ErrorAction Stop
            return [pscustomobject]@{source=$Label;sha256=$hash;recorded=$data}
        }finally{$sha.Dispose();$memory.Dispose()}
    }
    $records=@{}
    $archiveHash=$null
    $wanted=@('formal_session.json','integrity/formal_signing.json')
    if($Archive){
        if($ExpectedArchiveSha256 -notmatch '^[0-9a-fA-F]{64}$'){throw 'Expected historical ZIP SHA-256 required.'}
        $path=(Resolve-Path -LiteralPath $Archive).ProviderPath
        if((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Historical ZIP reparse point rejected.'}
        $archiveHash=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        if($archiveHash -ine $ExpectedArchiveSha256){throw 'Historical ZIP SHA-256 mismatch.'}
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        $zip=[IO.Compression.ZipFile]::OpenRead($path)
        try{
            foreach($name in $wanted){
                $matches=@($zip.Entries | Where-Object {
                    $entryName=$_.FullName.Replace('\','/')
                    $entryName -ceq $name -or $entryName -ceq ($expectedSession+'/'+$name)
                })
                if($matches.Count -ne 1){throw "Historical ZIP must contain exactly one $name."}
                if($matches[0].Length -gt $limit){throw "Historical JSON exceeds limit: $name"}
                $stream=$matches[0].Open()
                try{$records[$name]=Read-BoundedRecord $stream ($path+'::'+$matches[0].FullName)}finally{$stream.Dispose()}
            }
        }finally{$zip.Dispose()}
        if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ine $archiveHash){throw 'Historical ZIP changed during review.'}
    }else{
        $root=(Resolve-Path -LiteralPath $SessionDirectory).ProviderPath
        foreach($dir in @($root,(Join-Path $root 'integrity'))){
            if((Get-Item -LiteralPath $dir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Historical directory reparse point rejected.'}
        }
        foreach($name in $wanted){
            $path=Join-Path $root ($name.Replace('/','\'))
            if((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Historical file reparse point rejected.'}
            $stream=[IO.File]::OpenRead($path)
            try{$records[$name]=Read-BoundedRecord $stream $path}finally{$stream.Dispose()}
            if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ine $records[$name].sha256){throw 'Historical JSON changed during review.'}
        }
    }
    $session=$records[$wanted[0]].recorded
    $signing=$records[$wanted[1]].recorded
    $thumb=[string](Field $signing 'signerThumbprint')
    $viewerHash=[string](Field $signing 'viewerSha256')
    $consistent=(
        (Field $session 'sessionId') -ceq $expectedSession -and
        (Field $session 'formalCommit') -ieq $expectedCommit -and
        (Field $session 'formalRevision') -ceq '70.31' -and
        (Field $session 'status') -ceq 'FORMAL_COMPLETE_VALID' -and
        (Field $signing 'schema') -ceq 'hairgpu-formal-signing-evidence-v1' -and
        (Field $signing 'status') -ceq 'PASS' -and
        (Field $signing 'signatureStatus') -ceq 'Valid' -and
        (Field $signing 'applicationControlExecutionProbe') -ceq 'PASS' -and
        (Field $signing 'hashRecordedAfterSigning') -eq $true -and
        $thumb -match '^[0-9a-fA-F]{40}$' -and $viewerHash -match '^[0-9a-fA-F]{64}$' -and
        (Field $session 'viewerSignatureThumbprint') -ieq $thumb -and
        (Field $session 'viewerSha256') -ieq $viewerHash -and
        (Field $session 'signingEvidenceSha256') -ieq $records[$wanted[1]].sha256
    )
    return [pscustomobject]@{
        status=if($consistent){'RECORDED_IDENTITIES_CONSISTENT'}else{'RECORDED_IDENTITIES_INCOMPLETE_OR_MISMATCH'}
        archiveSha256=$archiveHash;session=$records[$wanted[0]];signing=$records[$wanted[1]]
        recordedSignerThumbprint=if($consistent){$thumb}else{$null}
        recordedViewerSha256=if($consistent){$viewerHash}else{$null}
        historicalExecutableVerified=$false;currentPolicyApprovalCertified=$false;formalEvidence=$false
    }
}
