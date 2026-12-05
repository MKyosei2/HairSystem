# Dot-source only. No I/O except the explicitly invoked archive operation.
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
    if(Get-Process -Name HairSystem,HairSystemExperiment -ErrorAction SilentlyContinue){throw 'Viewer/native experiment still running.'}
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
