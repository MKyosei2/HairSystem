# Dot-source only. No I/O except the explicitly invoked archive operation.
function Assert-FormalRecoveryImageIdentity {
    param([Parameter(Mandatory=$true)]$State)
    if (-not $State.PSObject.Properties['executableTopology'] -or
        -not $State.PSObject.Properties['viewerSha256'] -or
        -not $State.PSObject.Properties['nativeFormalToolSha256'] -or
        $State.executableTopology -cne 'single-image-v1' -or
        [string]$State.viewerSha256 -notmatch '^[0-9a-fA-F]{64}$' -or
        $State.viewerSha256 -ine $State.nativeFormalToolSha256) {
        throw 'Recovery requires an intact single-image identity; historical or mismatched sessions are not resumable.'
    }
}
function Get-InterruptedFormalStage {
    param([Parameter(Mandatory=$true)][string[]]$Completed)
    $order=@('Prepare','Asset','Pilot','Quality','Performance','Determinism','Soak')
    if($Completed.Count -lt 2 -or $Completed.Count -gt $order.Count){throw 'Resume requires a prepared session and a canonical measurement stage prefix.'}
    for($i=0;$i -lt $Completed.Count;$i++){if($Completed[$i] -cne $order[$i]){throw 'Completed stage prefix is invalid.'}}
    if($Completed.Count -eq $order.Count){throw 'All measurements finished; downstream Report/FinalGate recovery is a separate operation.'}
    return $order[$Completed.Count]
}
function Get-FormalCompletedRunCount {
    param([string[]]$Completed)
    $counts=@{Pilot=10;Quality=36;Performance=36;Determinism=4;Soak=4}
    $total=0
    foreach($stage in $Completed){if($counts.ContainsKey($stage)){$total+=$counts[$stage]}}
    return $total
}
function Move-InterruptedFormalStage {
    param([string]$SessionDirectory,[string]$OutputRoot,[string]$SessionId,[string]$Stage)
    if($Stage -notin @('Pilot','Quality','Performance','Determinism','Soak')){throw 'Invalid interrupted stage.'}
    $state=Get-Content -LiteralPath (Join-Path $SessionDirectory 'formal_session.json') -Raw -Encoding UTF8|ConvertFrom-Json
    Assert-FormalRecoveryImageIdentity -State $state
    if ((Get-InterruptedFormalStage -Completed @($state.completedStages)) -cne $Stage) { throw 'Recovery stage does not match the recorded prefix.' }
    $matrix=Join-Path $SessionDirectory ($Stage.ToLowerInvariant()+'\B0_vs_P')
    $conditioning=Join-Path (Join-Path $OutputRoot 'pre_soak_conditioning') $SessionId
    $candidates=@($matrix)
    if($Stage -eq 'Soak'){$candidates+= $conditioning}
    $existing=@($candidates|Where-Object {Test-Path -LiteralPath $_})
    if(-not $existing.Count){return}
    # An observed fatal/invalid case is not an interruption and may not be
    # discarded to make the formal comparison pass.
    foreach($root in $existing){
        foreach($file in @(Get-ChildItem -LiteralPath $root -Recurse -File -Filter 'run_result.json')){
            $r=Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8|ConvertFrom-Json
            if($r.status -ne 'NATIVE_FORMAL_CASE_VALID'){throw "Prior case failed; resolve the actual failure, not a resume: $($file.FullName)"}
        }
        foreach($file in @(Get-ChildItem -LiteralPath $root -Recurse -File -Filter 'novelty01_matrix_summary.json')){
            $r=Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8|ConvertFrom-Json
            if($r.passed -ne $true){throw "Prior matrix failed; cannot discard invalid evidence: $($file.FullName)"}
        }
    }
    if(Get-Process -Name HairSystem -ErrorAction SilentlyContinue){throw 'Viewer/native experiment still running.'}
    $archive=Join-Path (Join-Path (Join-Path $OutputRoot 'interrupted_attempts') $SessionId) ($Stage+'_'+(Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $archive -Force|Out-Null
    foreach($root in $existing){
        $dest=Join-Path $archive $(if($root -eq $matrix){'matrix'}else{'conditioning'})
        Move-Item -LiteralPath $root -Destination $dest -ErrorAction Stop
    }
    $record=@{status='INTERRUPTED_STAGE_PRESERVED';formalEvidence=$false;stage=$Stage;sessionId=$SessionId;originalPaths=$existing;preservedAtUtc=[DateTime]::UtcNow.ToString('o')}
    [IO.File]::WriteAllText((Join-Path $archive 'recovery.json'),($record|ConvertTo-Json -Depth 6),(New-Object Text.UTF8Encoding($false)))
    return $archive
}

function Reset-InterruptedFormalPostprocessing {
    param([string]$SessionDirectory,[string]$OutputRoot,[string]$SessionId)
    $manifest=Join-Path $SessionDirectory 'formal_session.json'
    $state=Get-Content -LiteralPath $manifest -Raw -Encoding UTF8|ConvertFrom-Json
    Assert-FormalRecoveryImageIdentity -State $state
    if(Get-Process -Name HairSystem -ErrorAction SilentlyContinue){throw 'Viewer/native experiment still running.'}
    $order=@('Prepare','Asset','Pilot','Quality','Performance','Determinism','Soak','Report','VerifyBranches','FinalGate','Archive')
    $completed=@($state.completedStages)
    if($completed.Count -lt 7 -or $completed.Count -ge $order.Count -or $state.status -notin @('ASSET_FROZEN','FORMAL_COMPLETE_VALID')){throw 'Postprocessing recovery requires a valid incomplete session with all 90 measurements.'}
    for($i=0;$i -lt $completed.Count;$i++){if($completed[$i] -cne $order[$i]){throw 'Invalid completed stage prefix'}}
    $gate=Join-Path $SessionDirectory 'integrity\final_gate.json'
    if(Test-Path -LiteralPath $gate){$g=Get-Content -LiteralPath $gate -Raw -Encoding UTF8|ConvertFrom-Json;if($g.status -ne 'PASS'){throw 'A recorded failed final gate cannot be reset.'}}
    $branchFailure=Join-Path $SessionDirectory 'integrity\LOCAL_BRANCH_CHANGE_DETECTED.txt'
    if(Test-Path -LiteralPath $branchFailure){throw 'Recorded branch change invalidates evidence.'}
    $branch=Join-Path $SessionDirectory 'integrity\branch_integrity_result.json'
    if(Test-Path -LiteralPath $branch){$b=Get-Content -LiteralPath $branch -Raw -Encoding UTF8|ConvertFrom-Json;if($b.status -ne 'PASS'){throw 'Recorded branch verification failed.'}}
    $archive=Join-Path (Join-Path $OutputRoot 'postprocessing_attempts') ($SessionId+'_'+[guid]::NewGuid().ToString('N'))
    [IO.Directory]::CreateDirectory($archive)|Out-Null
    Copy-Item -LiteralPath $manifest -Destination (Join-Path $archive 'prior_formal_session.json')
    $zip=Join-Path (Join-Path $OutputRoot 'archives') ($SessionId+'.zip')
    $candidates=@(@{source=(Join-Path $SessionDirectory 'report');name='report'},@{source=$gate;name='final_gate.json'},@{source=$branch;name='branch_integrity_result.json'},@{source=(Join-Path $SessionDirectory 'integrity\local_branches_after.txt');name='local_branches_after.txt'},@{source=$zip;name='archive.zip'},@{source=($zip+'.sha256');name='archive.zip.sha256'})
    foreach($entry in $candidates){if(Test-Path -LiteralPath $entry.source){Move-Item -LiteralPath $entry.source -Destination (Join-Path $archive $entry.name) -ErrorAction Stop}}
    $state.completedStages=@($order[0..6]);$state.status='ASSET_FROZEN'
    foreach($property in @('archivePath','archiveSha256')){if($state.PSObject.Properties.Name -contains $property){$state.PSObject.Properties.Remove($property)}}
    $tmp=$manifest+'.recovery.'+[guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText($tmp,($state|ConvertTo-Json -Depth 100),(New-Object Text.UTF8Encoding($false)))
    # PowerShell 5.1 binds $null to an empty System.String here. Use a real backup path.
    $backup=Join-Path $archive 'replaced_formal_session.json'
    [IO.File]::Replace($tmp,$manifest,$backup)
    Write-Host "Postprocessing artifacts retained: $archive. No measurement was moved."
}
