# A verified ZIP written by Windows tar; no Compress-Archive 2 GiB per-file limit.
function Get-FormalArchiveIndex {
    param([Parameter(Mandatory=$true)][string]$Root)
    $absolute=(Resolve-Path -LiteralPath $Root).ProviderPath.TrimEnd('\')
    $result=@{}
    foreach($item in (Get-ChildItem -LiteralPath $absolute -Recurse -Force -ErrorAction Stop)){
        if(($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0){throw "Reparse point in archive: $($item.FullName)"}
        if($item.PSIsContainer){continue}
        $relative=$item.FullName.Substring($absolute.Length+1).Replace('\','/')
        if($result.ContainsKey($relative)){throw 'Duplicate archive member'}
        $result[$relative]=@{bytes=$item.Length;sha256=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash}
    }
    return $result
}
function Assert-FormalArchiveIndex {
    param($Expected,$Observed)
    if($Expected.Count -ne $Observed.Count){throw 'Archive member count differs'}
    foreach($key in $Expected.Keys){
        if(-not $Observed.ContainsKey($key) -or $Expected[$key].bytes -ne $Observed[$key].bytes -or $Expected[$key].sha256 -cne $Observed[$key].sha256){throw "Archive member mismatch: $key"}
    }
}
function New-VerifiedFormalArchive {
    param([Parameter(Mandatory=$true)][string]$SessionDirectory,[Parameter(Mandatory=$true)][string]$Destination)
    $session=(Resolve-Path -LiteralPath $SessionDirectory).ProviderPath
    $Destination=[IO.Path]::GetFullPath($Destination)
    if($Destination.StartsWith($session.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Archive must be outside source tree'}
    if((Test-Path -LiteralPath $Destination) -or (Test-Path -LiteralPath "$Destination.sha256")){throw 'Archive output exists'}
    $parent=Split-Path -Parent $Destination
    [IO.Directory]::CreateDirectory($parent)|Out-Null
    $index=Get-FormalArchiveIndex -Root $session
    [double]$bytes=0;foreach($v in $index.Values){$bytes+=$v.bytes}
    $drive=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($Destination))
    if($drive.AvailableFreeSpace -lt [math]::Max(1GB,2.2*$bytes+64MB)){throw 'Insufficient space for ZIP and extraction verification'}
    $tar=(Get-Command tar.exe -CommandType Application -ErrorAction Stop|Select-Object -First 1).Source
    $scratch=Join-Path $parent ('archive_verify_'+[guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($scratch)|Out-Null
    $zip=Join-Path $scratch 'session.zip';$extract=Join-Path $scratch 'extracted'
    [IO.Directory]::CreateDirectory($extract)|Out-Null
    try{
        & $tar -a -cf $zip -C (Split-Path -Parent $session) (Split-Path -Leaf $session)
        if($LASTEXITCODE -ne 0){throw "Archive creation failed: $LASTEXITCODE"}
        & $tar -xf $zip -C $extract
        if($LASTEXITCODE -ne 0){throw "Archive extraction failed: $LASTEXITCODE"}
        $recovered=Join-Path $extract (Split-Path -Leaf $session)
        Assert-FormalArchiveIndex -Expected $index -Observed (Get-FormalArchiveIndex -Root $recovered)
        Assert-FormalArchiveIndex -Expected $index -Observed (Get-FormalArchiveIndex -Root $session)
        [IO.File]::Move($zip,$Destination)
    }finally{
        # Scratch contains only our temporary copy, never original measurements.
        Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
    }
}
