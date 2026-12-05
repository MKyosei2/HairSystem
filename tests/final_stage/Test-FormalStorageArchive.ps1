param([Parameter(Mandatory=$true)][string]$Repo)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $Repo 'tools\final_stage\FormalStorage.ps1')
. (Join-Path $Repo 'tools\final_stage\FormalArchive.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('native_archive_fixture_'+[guid]::NewGuid().ToString('N'))
try{
    $source=Join-Path $root 'session'
    [IO.Directory]::CreateDirectory($source)|Out-Null
    [IO.File]::WriteAllText((Join-Path $source 'fixture_case.json'),'{"measurement_frames":6000}')
    [IO.File]::WriteAllText((Join-Path $source 'payload.txt'),'synthetic test, not measurement')
    $estimate=Get-FormalStorageEstimate -QualificationRoot $source
    if($estimate.qualificationFrames -ne 6000 -or $estimate.requiredFreeBytes -lt 20GB){throw 'Storage estimate regression'}
    $zip=Join-Path $root 'archive.zip'
    New-VerifiedFormalArchive -SessionDirectory $source -Destination $zip
    if(-not(Test-Path -LiteralPath $zip -PathType Leaf)){throw 'Archive fixture failed'}
    $rejected=$false;try{New-VerifiedFormalArchive -SessionDirectory $source -Destination $zip}catch{$rejected=$true}
    if(-not $rejected){throw 'Archive overwrite accepted'}
    Write-Host 'FORMAL_STORAGE_ARCHIVE_PASS'
}finally{Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue}
exit 0
