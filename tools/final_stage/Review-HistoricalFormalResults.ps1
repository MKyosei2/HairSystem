# Read-only historical evidence inventory. No HairSystem executable, build or signing.
[CmdletBinding()]
param(
    [string[]]$SearchRoots=@((Join-Path $env:LOCALAPPDATA 'HairSystemFormalResults'),'C:\HairSystemFormalResults'),
    [string]$OutputDirectory=(Join-Path $env:LOCALAPPDATA ('HairSystemThesisReview\'+(Get-Date -Format 'yyyyMMdd_HHmmss_fff'))),
    [string]$CurrentCommit='',
    [switch]$RecalculatePerformanceCsv
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if ($CurrentCommit -and $CurrentCommit -notmatch '^[0-9a-fA-F]{40}$') { throw 'CurrentCommit must be an exact SHA.' }
function Read-RecordedJson([string]$Path) {
    $before=(Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    $value=Get-Content -LiteralPath $Path -Raw -Encoding UTF8 | ConvertFrom-Json
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -cne $before) { throw "File changed during review: $Path" }
    [pscustomobject]@{value=$value;sha256=$before}
}
function Value($Object,[string]$Name) {
    if ($null -ne $Object -and $Object.PSObject.Properties[$Name]) { return $Object.PSObject.Properties[$Name].Value }
    return $null
}
function Is-True($Value) { return ($Value -is [bool] -and $Value) }
function ValidHash($Value) { return ([string]$Value -match '^[0-9a-fA-F]{64}$') }
function Read-Metric($Object,[string]$Name) {
    $v=Value $Object $Name
    if ($null -eq $v -or $v -is [bool] -or $v -is [string]) { return $null }
    $n=[double]$v
    if ([double]::IsNaN($n) -or [double]::IsInfinity($n) -or $n -le 0) { return $null }
    return $n
}
function Get-Percentile([double[]]$Sorted,[double]$Q) {
    $rank=($Sorted.Length-1)*$Q
    $lo=[int][math]::Floor($rank);$hi=[int][math]::Ceiling($rank)
    return $Sorted[$lo]+($Sorted[$hi]-$Sorted[$lo])*($rank-$lo)
}
function Measure-RecordedPerformanceCsv([string]$Matrix,[string]$CaseId,[string]$Seed) {
    $caseDir=Join-Path (Split-Path -Parent $Matrix) $CaseId
    $path=Join-Path $caseDir ($CaseId+'_frames.csv')
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Raw performance CSV missing: $path" }
    foreach ($itemPath in @($caseDir,$path)) {
        if ((Get-Item -LiteralPath $itemPath -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Reparse point in raw CSV path.' }
    }
    $before=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    $rows=@(Import-Csv -LiteralPath $path -Encoding UTF8)
    if ($rows.Count -ne 6000) { throw "Performance frame count mismatch: $($rows.Count)" }
    $frames=New-Object 'System.Collections.Generic.List[double]'
    $first=$null;$index=0;$within=0;[double]$sum=0
    foreach ($row in $rows) {
        if ((Value $row 'caseId') -cne $CaseId -or [string](Value $row 'seed') -cne $Seed -or [string](Value $row 'totalStrandCount') -ne '100000') { throw 'CSV case/seed/workload identity mismatch.' }
        [long]$frameIndex=0
        if (-not [long]::TryParse([string](Value $row 'sourceFrameIndex'),[ref]$frameIndex) -or $frameIndex -lt 0) { throw 'Invalid source frame index.' }
        if ($null -eq $first) { $first=$frameIndex }
        if ($frameIndex -ne $first+$index) { throw 'Non-contiguous performance source frames.' }
        foreach ($field in @('syntheticMetricCount','sameFrameReadbackCount','nanStateCount','infiniteStateCount','fatalFailure','fatalFailureCode')) {
            if ([string](Value $row $field) -notin @('0','false')) { throw "Missing or nonzero fatal/invalid CSV counter: $field" }
        }
        [double]$v=0
        if (-not [double]::TryParse([string](Value $row 'frameMilliseconds'),[Globalization.NumberStyles]::Float,[Globalization.CultureInfo]::InvariantCulture,[ref]$v) -or [double]::IsNaN($v) -or [double]::IsInfinity($v) -or $v -le 0) { throw 'Invalid raw frame time.' }
        $frames.Add($v);$sum+=$v;$index++
        if ($v -le (1000.0/60.0)) { $within++ }
    }
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -cne $before) { throw 'Raw CSV changed during review.' }
    $sorted=$frames.ToArray();[Array]::Sort($sorted)
    return [pscustomobject]@{sha256=$before;path=$path;frameCount=$index;meanMs=$sum/$index;medianMs=Get-Percentile $sorted 0.5;p95Ms=Get-Percentile $sorted 0.95;p99Ms=Get-Percentile $sorted 0.99;maximumMs=$sorted[$sorted.Length-1];within60FpsPercent=100.0*$within/$index}
}
function Find-SessionManifests([string]$Root) {
    $queue=New-Object 'System.Collections.Generic.Queue[string]'
    $queue.Enqueue($Root)
    while ($queue.Count) {
        $dir=$queue.Dequeue()
        $manifest=Join-Path $dir 'formal_session.json'
        if (Test-Path -LiteralPath $manifest -PathType Leaf) {
            if (-not ((Get-Item -LiteralPath $manifest -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { $manifest }
            continue
        }
        foreach ($item in @(Get-ChildItem -LiteralPath $dir -Directory -Force -ErrorAction Stop)) {
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            if ($item.Name -in @('qualification','screening','process_logs','orchestrator_processes','qualification_execution_logs','session_locks','.git','bin','bin-int','node_modules')) { continue }
            $queue.Enqueue($item.FullName)
        }
    }
}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new review output directory.' }
$roots=@()
foreach ($root in $SearchRoots) {
    if (-not (Test-Path -LiteralPath $root -PathType Container)) { Write-Warning "Search root not found: $root"; continue }
    $full=(Resolve-Path -LiteralPath $root).ProviderPath.TrimEnd('\')
    if ((Get-Item -LiteralPath $full -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Search root is a reparse point.' }
    if ($OutputDirectory -ieq $full -or $OutputDirectory.StartsWith($full+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Review output must be outside input roots.' }
    $roots+=$full
}
[void][IO.Directory]::CreateDirectory($OutputDirectory)
$inventory=New-Object 'System.Collections.Generic.List[object]'
$pairs=New-Object 'System.Collections.Generic.List[object]'
$csvMetrics=New-Object 'System.Collections.Generic.List[object]'
$issues=New-Object 'System.Collections.Generic.List[object]'
$seen=@{}
$profiles=[ordered]@{pilot=10;formal=36;performance=36;determinism=4;soak=4}
$folders=@{pilot='pilot';formal='quality';performance='performance';determinism='determinism';soak='soak'}
foreach ($root in $roots) {
    try { $manifests=@(Find-SessionManifests $root) } catch { $issues.Add([pscustomobject]@{path=$root;reason=$_.Exception.Message}); continue }
    foreach ($manifest in $manifests) {
        if ($seen.ContainsKey($manifest)) { continue }; $seen[$manifest]=$true
        $dir=Split-Path -Parent $manifest
        try {
            $source=Read-RecordedJson $manifest; $m=$source.value
            $commit=[string](Value $m 'formalCommit'); $session=[string](Value $m 'sessionId')
            $revision=[string](Value $m 'formalRevision')
            if ($commit -notmatch '^[0-9a-fA-F]{40}$' -or -not $session) { throw 'Missing session identity.' }
            $gatePath=Join-Path $dir 'integrity\final_gate.json'
            $gateStatus='MISSING';$gateHash=''
            if (Test-Path -LiteralPath $gatePath -PathType Leaf) {
                $gate=Read-RecordedJson $gatePath;$gateHash=$gate.sha256
                $gateStatus=[string](Value $gate.value 'status')
                if ((Value $gate.value 'formalCommit') -ine $commit -or (Value $gate.value 'sessionId') -cne $session) { $gateStatus='IDENTITY_MISMATCH' }
            }
            $caseTotal=0;$pairTotal=0;$complete=$true
            foreach ($profile in $profiles.Keys) {
                $matrix=Join-Path $dir ($folders[$profile]+'\B0_vs_P\novelty01_matrix_summary.json')
                if (-not (Test-Path -LiteralPath $matrix -PathType Leaf)) { $complete=$false;continue }
                try {
                    $record=Read-RecordedJson $matrix;$summary=$record.value
                    if ((Value $summary 'profile') -cne $profile -or -not (Is-True (Value $summary 'passed')) -or (Value $summary 'dryRun') -ne $false -or (Value $summary 'aborted') -eq $true) { throw 'Matrix status or profile not eligible.' }
                    $rows=@(Value $summary 'results')
                    if ($rows.Count -ne $profiles[$profile] -or (Value $summary 'runCount') -ne $rows.Count) { throw 'Matrix count mismatch.' }
                    $group=@{};$ids=@{}
                    foreach ($row in $rows) {
                        $id=[string](Value $row 'caseId');$method=[string](Value $row 'variant');$scenario=[string](Value $row 'scenario')
                        $seed=[string](Value $row 'seed');$repeat=[string](Value $row 'repetition')
                        $timeline=[string](Value $row 'scenarioInputSha256');$physical=[string](Value $row 'physicalScenarioInputSha256')
                        if (-not (Is-True (Value $row 'ok')) -or $id -notmatch '^[A-Za-z0-9_-]+$' -or $ids.ContainsKey($id) -or $method -cnotin @('B0','P') -or $scenario -notmatch '^S(0[1-9]|1[0-8])$' -or $seed -notmatch '^\d+$' -or $repeat -notmatch '^\d+$' -or -not (ValidHash $timeline) -or -not (ValidHash $physical)) { throw 'Invalid or duplicate case identity.' }
                        $ids[$id]=$true
                        $key=$scenario+'|'+$seed+'|'+$repeat
                        if (-not $group.ContainsKey($key)) { $group[$key]=@{} }
                        if ($group[$key].ContainsKey($method)) { throw 'Duplicate method in pair.' }
                        $group[$key][$method]=$row
                    }
                    $local=New-Object 'System.Collections.Generic.List[object]'
                    foreach ($key in ($group.Keys | Sort-Object)) {
                        $members=$group[$key]
                        if ($members.Count -ne 2 -or -not $members.ContainsKey('B0') -or -not $members.ContainsKey('P')) { throw 'Incomplete pair.' }
                        $left=$members.B0;$right=$members.P
                        foreach ($field in @('scenarioInputSha256','physicalScenarioInputSha256')) {
                            if ((Value $left $field) -ine (Value $right $field)) { throw 'Paired input hash mismatch.' }
                        }
                        $l=Value (Value $left 'result') 'aggregate';$r=Value (Value $right 'result') 'aggregate'
                        $lp=Read-Metric $l 'p95FrameMilliseconds';$rp=Read-Metric $r 'p95FrameMilliseconds'
                        $local.Add([pscustomobject]@{sessionId=$session;commit=$commit;revision=$revision;profile=$profile;scenario=Value $left 'scenario';seed=Value $left 'seed';repetition=Value $left 'repetition';matrixSha256=$record.sha256;matrixPath=$matrix;B0MeanMs=Read-Metric $l 'averageFrameMilliseconds';PMeanMs=Read-Metric $r 'averageFrameMilliseconds';B0P95Ms=$lp;PP95Ms=$rp;P95DeltaMs=$(if ($null -ne $lp -and $null -ne $rp) {$rp-$lp});rawTelemetryVerified=$false;source='RECORDED_MATRIX_AGGREGATE_ONLY'})
                    }
                    if ($RecalculatePerformanceCsv -and $profile -eq 'performance') {
                        foreach ($row in $rows) {
                            try {
                                $raw=Measure-RecordedPerformanceCsv -Matrix $matrix -CaseId ([string](Value $row 'caseId')) -Seed ([string](Value $row 'seed'))
                                $aggregate=Value (Value $row 'result') 'aggregate'
                                $recordedP95=Read-Metric $aggregate 'p95FrameMilliseconds'
                                $csvMetrics.Add([pscustomobject]@{sessionId=$session;commit=$commit;revision=$revision;scenario=Value $row 'scenario';method=Value $row 'variant';seed=Value $row 'seed';repetition=Value $row 'repetition';caseId=Value $row 'caseId';csvPath=$raw.path;csvSha256=$raw.sha256;frameCount=$raw.frameCount;meanMs=$raw.meanMs;medianMs=$raw.medianMs;p95Ms=$raw.p95Ms;p99Ms=$raw.p99Ms;maximumMs=$raw.maximumMs;within60FpsPercent=$raw.within60FpsPercent;recordedP95Ms=$recordedP95;p95DifferenceMs=$(if ($null -ne $recordedP95) {$raw.p95Ms-$recordedP95});source='RAW_CSV_RECALCULATION_ONLY';fullTelemetryVerified=$false})
                            } catch { $issues.Add([pscustomobject]@{path=$matrix;reason=("CSV case "+[string](Value $row 'caseId')+": "+$_.Exception.Message)}) }
                        }
                    }
                    foreach ($item in $local) { $pairs.Add($item) }
                    $caseTotal+=$rows.Count;$pairTotal+=$local.Count
                } catch { $complete=$false;$issues.Add([pscustomobject]@{path=$matrix;reason=$_.Exception.Message}) }
            }
            $inventory.Add([pscustomobject]@{sessionId=$session;commit=$commit;revision=$revision;manifestPath=$manifest;manifestSha256=$source.sha256;gateRecordedStatus=$gateStatus;gateSha256=$gateHash;recordedCaseCount=$caseTotal;recordedPairCount=$pairTotal;complete90MatrixInventory=($revision -eq '70.32' -and $complete -and $caseTotal -eq 90 -and $pairTotal -eq 45);currentCommitMatch=$(if ($CurrentCommit) {$commit -ieq $CurrentCommit}else{$null});rawTelemetryVerified=$false;formalGateReexecuted=$false})
        } catch { $issues.Add([pscustomobject]@{path=$manifest;reason=$_.Exception.Message}) }
    }
}
$report=[ordered]@{schema='hairsystem-historical-review-v1';status='HISTORICAL_INVENTORY_ONLY';formalEvidence=$false;measurementExecuted=$false;rawTelemetryVerified=$false;formalGateReexecuted=$false;searchRoots=$roots;sessionCount=$inventory.Count;pairCount=$pairs.Count;recalculatedPerformanceCsvCount=$csvMetrics.Count;sessions=@($inventory.ToArray());issues=@($issues.ToArray())}
[IO.File]::WriteAllText((Join-Path $OutputDirectory 'historical_inventory.json'),($report | ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
if ($pairs.Count) { $pairs.ToArray() | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'recorded_pairs.csv') -Encoding UTF8 -NoTypeInformation }
if ($csvMetrics.Count) { $csvMetrics.ToArray() | Export-Csv -LiteralPath (Join-Path $OutputDirectory 'recalculated_performance.csv') -Encoding UTF8 -NoTypeInformation }
$inventory.ToArray() | Format-Table sessionId,revision,recordedCaseCount,recordedPairCount,gateRecordedStatus -AutoSize | Out-Host
Write-Host "Historical sessions: $($inventory.Count); paired records: $($pairs.Count); issues: $($issues.Count)"
Write-Host 'No new measurements. Recorded aggregates are not independently verified telemetry.'
Write-Host "Review: $OutputDirectory"
