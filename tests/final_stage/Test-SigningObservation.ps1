# Synthetic files and signature fixture only. No certificate creation,
# signing, OS policy mutation, or executable launch.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\..\tools\final_stage\Read-HairSystemBuildReceipt.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('HairSigningFixture_'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($root)
try{
    $exe=Join-Path $root 'synthetic.bin'
    [IO.File]::WriteAllText($exe,'unsigned fixture bytes')
    $pre=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $receipt=$exe+'.build-info.txt'
    [IO.File]::WriteAllLines($receipt,@('schema=hairsystem-build-output-v1','project=HairSystem',"targetPath=$exe",'configuration=Release','platform=x64',"sha256=$pre",'formalEvidence=false'))
    $initial=Read-HairSystemBuildReceipt -Executable $exe -ExpectedProject HairSystem -ExpectedConfiguration Release
    if($initial.status -ne 'BUILD_OUTPUT_HASH_MATCH'){throw 'Initial build receipt fixture failed.'}
    [IO.File]::WriteAllText($exe,'different synthetic bytes')
    $unknown=Read-HairSystemBuildReceipt -Executable $exe
    if($unknown.status -ne 'BYTES_CHANGED_SINCE_BUILD'){throw 'Unexplained change fixture failed.'}
    # Scoped mock of signature metadata, only for this synthetic non-EXE fixture.
    function Get-AuthenticodeSignature {
        param([string]$LiteralPath)
        if($LiteralPath -ine $exe){throw 'Unexpected signature fixture path.'}
        [pscustomobject]@{Status='Valid';SignerCertificate=[pscustomobject]@{Thumbprint=('A'*40)}}
    }
    $post=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $record=[ordered]@{schema='hairsystem-signing-observation-v1';executable=$exe;beforeSha256=$pre;afterSha256=$post;beforeSignatureStatus='NotSigned';afterSignatureStatus='Valid';buildReceiptSha256=(Get-FileHash -LiteralPath $receipt -Algorithm SHA256).Hash;signer=@{thumbprint=('A'*40)};executionPermissionVerified=$false;formalEvidence=$false}
    $signPath=$exe+'.signing-info.json'
    [IO.File]::WriteAllText($signPath,($record|ConvertTo-Json -Depth 5))
    $matched=Read-HairSystemBuildReceipt -Executable $exe
    if($matched.status -ne 'SIGNING_OBSERVATION_MATCH' -or $matched.executionPermissionVerified -or $matched.formalEvidence){throw 'Signing observation match fixture failed.'}
    $record.afterSha256='B'*64
    [IO.File]::WriteAllText($signPath,($record|ConvertTo-Json -Depth 5))
    $stale=Read-HairSystemBuildReceipt -Executable $exe
    if($stale.status -ne 'BYTES_CHANGED_SINCE_BUILD' -or $stale.signingReceiptStatus -ne 'INVALID_OR_STALE'){throw 'Stale signing observation fixture failed.'}
    Write-Host 'Signing observation fixtures PASS (synthetic, not OS admission)'
}finally{Remove-Item -LiteralPath $root -Recurse -Force}
