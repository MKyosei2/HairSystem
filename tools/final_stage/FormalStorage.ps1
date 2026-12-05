# Shared helpers. No automatic deletion of measurement artifacts.
function Get-FormalTreeBytes {
    param([Parameter(Mandatory=$true)][string]$Root)
    [double]$total=0
    foreach($file in (Get-ChildItem -LiteralPath $Root -Recurse -Force -File -ErrorAction Stop)){
        if(($file.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw "Reparse-point file: $($file.FullName)"}
        $total += [double]$file.Length
    }
    return $total
}
function Get-FormalStorageEstimate {
    param([Parameter(Mandatory=$true)][string]$QualificationRoot)
    [double]$frames=0
    foreach($file in (Get-ChildItem -LiteralPath $QualificationRoot -Recurse -File -Filter '*_case.json')){
        $case=Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8|ConvertFrom-Json
        if([double]$case.measurement_frames -le 0){throw 'Invalid qualification frame count'}
        $frames += [double]$case.measurement_frames
    }
    if($frames -le 0){throw 'No qualification cases for disk estimate'}
    $bytes=Get-FormalTreeBytes -Root $QualificationRoot
    $formalBytes=[math]::Ceiling(906000*$bytes/$frames)
    # Source, ZIP, extraction scratch, and separate DB/XLSX exports. 25%
    # margin plus a 10 GiB fixed reserve; actual archive gets its own check.
    $required=[math]::Max(20GB,[math]::Ceiling(4*1.25*$formalBytes+10GB))
    [PSCustomObject]@{qualificationFrames=$frames;qualificationBytes=$bytes;estimatedFormalBytes=$formalBytes;requiredFreeBytes=$required}
}
function Assert-FormalStorageCapacity {
    param([Parameter(Mandatory=$true)][string]$OutputRoot,[Parameter(Mandatory=$true)][string]$QualificationRoot)
    $estimate=Get-FormalStorageEstimate -QualificationRoot $QualificationRoot
    $drive=[IO.DriveInfo]::new([IO.Path]::GetPathRoot([IO.Path]::GetFullPath($OutputRoot)))
    Write-Host ("Formal storage estimate: {0:N2} GiB free required; {1:N2} GiB available." -f ($estimate.requiredFreeBytes/1GB),($drive.AvailableFreeSpace/1GB))
    if($drive.AvailableFreeSpace -lt $estimate.requiredFreeBytes){throw 'Insufficient space for estimated formal evidence, verified archive and database exports.'}
    return $estimate
}
