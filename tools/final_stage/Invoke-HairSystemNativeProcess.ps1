# Shared Windows PowerShell 5.1 native process runner.
# Do not pipe native stderr through the PowerShell error stream.
# Keep original output bytes and explicit process exit codes.
. (Join-Path $PSScriptRoot 'Read-CodeIntegrityEvidence.ps1')
function ConvertTo-HairSystemNativeArgument {
    param([AllowEmptyString()][string]$Value)
    # Windows CRT quoting: escape backslashes before quotes and at the end.
    $quoted = [regex]::Replace($Value, '(\\*)"', '$1$1\"')
    $quoted = [regex]::Replace($quoted, '(\\+)$', '$1$1')
    return '"' + $quoted + '"'
}

function Invoke-HairSystemNativeProcess {
    param(
        [Parameter(Mandatory=$true)][string]$FilePath,
        [Parameter(Mandatory=$true)][AllowEmptyCollection()][AllowEmptyString()][string[]]$Arguments,
        [Parameter(Mandatory=$true)][string]$Label,
        [Parameter(Mandatory=$true)][string]$EvidenceRoot,
        [string]$WorkingDirectory = "",
        [ValidateRange(0,86400)][int]$TimeoutSeconds = 0
    )
    if (-not $WorkingDirectory) { $WorkingDirectory = (Get-Location).ProviderPath }
    $slug = ($Label -replace '[^A-Za-z0-9_.-]', '_')
    if ($slug.Length -gt 70) { $slug = $slug.Substring(0,70) }
    $dir = Join-Path $EvidenceRoot ("{0}_{1}_{2}" -f (Get-Date -Format 'yyyyMMdd_HHmmss_fff'), $slug, [guid]::NewGuid().ToString('N').Substring(0,8))
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $outPath = Join-Path $dir 'stdout.log'
    $errPath = Join-Path $dir 'stderr.log'
    $recordPath = Join-Path $dir 'process.json'
    $record = [ordered]@{
        schema = 'hairsystem-native-process-v1'
        label = $Label; executable = $FilePath; arguments = @($Arguments)
        workingDirectory = $WorkingDirectory; startedAtUtc = [DateTime]::UtcNow.ToString('o')
        status = 'RUNNING'; pid = $null; exitCode = $null; timedOut = $false
        nativeErrorCode = $null; exceptionType = $null; message = $null; scriptStackTrace = $null
        stdout = $outPath; stderr = $errPath
        processStarted = $false; failureKind = $null
        executableSha256 = $null; signatureStatus = $null; signerThumbprint = $null
        codeIntegrityEvents = @(); codeIntegrityReadStatus = 'NOT_REQUESTED'
        codeIntegrityCorrelation = 'NOT_REQUESTED'
        rootFailureKind = $null; rootNativeErrorCode = $null; rootBlockedExecutable = $null; rootEvidencePath = $null; policyIds = @()
    }
    $process = $null; $outStream = $null; $errStream = $null
    $started = $false
    $failure = $null
    $timer = [Diagnostics.Stopwatch]::StartNew()
    Write-Host ("[RUN] {0} | evidence: {1}" -f $Label,$dir)
    try {
        [IO.File]::WriteAllText($recordPath,($record | ConvertTo-Json -Depth 10),(New-Object Text.UTF8Encoding($false)))
        $exe = (Get-Command $FilePath -CommandType Application -ErrorAction Stop).Source
        $record.executable = $exe
        $psi = New-Object Diagnostics.ProcessStartInfo
        $psi.FileName = $exe
        $psi.Arguments = (@($Arguments | ForEach-Object { ConvertTo-HairSystemNativeArgument $_ }) -join ' ')
        $psi.WorkingDirectory = $WorkingDirectory
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.CreateNoWindow = $false
        $outStream = [IO.File]::Open($outPath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
        $errStream = [IO.File]::Open($errPath,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read)
        $process = New-Object Diagnostics.Process
        $process.StartInfo = $psi
        if (-not $process.Start()) { throw 'Native process did not start.' }
        $started = $true
        $record.processStarted = $true
        $record.pid = $process.Id
        # Drain both streams concurrently to avoid deadlock and preserve raw bytes.
        $outTask = $process.StandardOutput.BaseStream.CopyToAsync($outStream)
        $errTask = $process.StandardError.BaseStream.CopyToAsync($errStream)
        $nextHeartbeat = 30
        while (-not $process.WaitForExit(1000)) {
            if ($TimeoutSeconds -gt 0 -and $timer.Elapsed.TotalSeconds -ge $TimeoutSeconds) {
                $record.timedOut = $true
                $process.Kill()
                [void]$process.WaitForExit(10000)
                throw "$Label timed out after $TimeoutSeconds seconds."
            }
            if ($timer.Elapsed.TotalSeconds -ge $nextHeartbeat) {
                Write-Host ("[RUNNING] {0} elapsed={1:N0}s logs={2}" -f $Label,$timer.Elapsed.TotalSeconds,$dir)
                $nextHeartbeat += 30
            }
        }
        $record.exitCode = $process.ExitCode
        if (-not [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($outTask,$errTask),30000)) {
            throw "$Label output streams did not close after exit."
        }
        if ($record.exitCode -ne 0) { throw "$Label failed. ExitCode=$($record.exitCode)" }
        $record.status = 'PASS'
    }
    catch {
        $failure = $_
        $record.status = 'FAIL'
        $record.exceptionType = $_.Exception.GetType().FullName
        $record.message = $_.Exception.Message
        $record.scriptStackTrace = $_.ScriptStackTrace
        $cursor = $_.Exception
        while ($null -ne $cursor) {
            if ($null -ne $cursor.PSObject.Properties['NativeErrorCode']) {
                $record.nativeErrorCode = $cursor.NativeErrorCode
                break
            }
            $cursor = $cursor.InnerException
        }
        # Diagnose only; do not change Windows trust, policy or the executable.
        if (-not $started -and ($record.nativeErrorCode -in @(4551,1260) -or $record.message -match '(?i)application control policy|blocked by (?:group )?policy|code integrity')) {
            $record.failureKind = 'EXECUTION_POLICY_BLOCKED'
        } elseif (-not $started) {
            $record.failureKind = 'PROCESS_START_FAILED'
        } elseif ($record.timedOut) {
            $record.failureKind = 'TIMEOUT'
        } elseif ($null -ne $record.exitCode -and $record.exitCode -ne 0) {
            $record.failureKind = 'NONZERO_EXIT'
        } else {
            $record.failureKind = 'PROCESS_IO_FAILED'
        }
        if (-not $started) {
            try {
                if (Test-Path -LiteralPath $record.executable -PathType Leaf) {
                    $record.executableSha256 = (Get-FileHash -LiteralPath $record.executable -Algorithm SHA256).Hash.ToLowerInvariant()
                    $sig = Get-AuthenticodeSignature -LiteralPath $record.executable
                    $record.signatureStatus = [string]$sig.Status
                    if ($null -ne $sig.SignerCertificate) { $record.signerThumbprint = $sig.SignerCertificate.Thumbprint }
                }
            } catch { $record['signatureDiagnosticError'] = $_.Exception.Message }
            # Best-effort read-only evidence. An unreadable or empty event log
            # must never overwrite the original native launch failure.
            if ($record.failureKind -eq 'EXECUTION_POLICY_BLOCKED') {
                try {
                    $name = [IO.Path]::GetFileName([string]$record.executable)
                    $since = [DateTime]::Parse($record.startedAtUtc).ToLocalTime().AddSeconds(-10)
                    $matched=@()
                    for ($attempt=0;$attempt -lt 4;$attempt++) {
                        $events=@(Get-WinEvent -FilterHashtable @{LogName='Microsoft-Windows-CodeIntegrity/Operational'; Id=3033,3077,3089,3118; StartTime=$since} -MaxEvents 100 -ErrorAction SilentlyContinue)
                        $matched=@($events | Where-Object {
                            $body=''
                            try { $body=$_.ToXml() } catch {}
                            ($body -and $body.IndexOf($name,[StringComparison]::OrdinalIgnoreCase) -ge 0) -or
                            ($_.Message -and $_.Message.IndexOf($name,[StringComparison]::OrdinalIgnoreCase) -ge 0)
                        })
                        if ($matched.Count) { break }
                        if ($attempt -lt 3) { Start-Sleep -Milliseconds 300 }
                    }
                    # Include signature-detail events linked by ActivityID, even without a filename.
                    $activities=@($matched | ForEach-Object {
                        try{[xml]$x=$_.ToXml();$c=$x.SelectSingleNode("//*[local-name()='System']/*[local-name()='Correlation']");if($c){$c.GetAttribute('ActivityID')}}catch{}
                    } | Where-Object {$_ -and $_ -ne '{00000000-0000-0000-0000-000000000000}'} | Sort-Object -Unique)
                    $matched=@($events | Where-Object {
                        if($matched -contains $_){$true}else{
                            try{[xml]$x=$_.ToXml();$c=$x.SelectSingleNode("//*[local-name()='System']/*[local-name()='Correlation']");$null -ne $c -and $activities -contains $c.GetAttribute('ActivityID')}catch{$false}
                        }
                    })
                    $record.codeIntegrityEvents = @($matched | ForEach-Object {
                        $ev=$_
                        $ids=@(); $rawXml=$null; $activityId=$null; $eventData=@()
                        try {
                            $rawXml=$ev.ToXml()
                            [xml]$xml=$rawXml
                            $ids=@($xml.SelectNodes("//*[local-name()='Data']") | Where-Object { $_.GetAttribute('Name') -match '^(PolicyID|PolicyId|PolicyGUID|PolicyGuid)$' } | ForEach-Object { $_.InnerText } | Where-Object { $_ -match '^\{?[0-9a-fA-F-]{36}\}?$' })
                            $correlation=$xml.SelectSingleNode("//*[local-name()='System']/*[local-name()='Correlation']")
                            if($null -ne $correlation){$activityId=$correlation.GetAttribute('ActivityID')}
                            $eventData=@($xml.SelectNodes("//*[local-name()='EventData']/*[local-name()='Data']") | ForEach-Object {
                                [ordered]@{name=$_.GetAttribute('Name');value=$_.InnerText}
                            })
                        } catch {}
                        [ordered]@{id=$ev.Id; recordId=$ev.RecordId; timeCreated=$ev.TimeCreated.ToUniversalTime().ToString('o'); message=$ev.Message;policyIds=$ids;activityId=$activityId;eventData=$eventData;rawXml=$rawXml}
                    })
                    $record.policyIds=@($record.codeIntegrityEvents | ForEach-Object { $_.policyIds } | Sort-Object -Unique)
                    $record.codeIntegrityReadStatus = if ($matched.Count) { 'MATCHING_EVENTS' } else { 'UNAVAILABLE_OR_EMPTY' }
                    $record.codeIntegrityCorrelation = 'RECENT_BASENAME_AND_ACTIVITY_MATCH_NOT_POLICY_CERTIFICATION'
                    $parsed=@(foreach($entry in $record.codeIntegrityEvents){if($entry.rawXml){try{ConvertFrom-HairSystemCodeIntegrityXml -RawXml $entry.rawXml}catch{}}})
                    $record['denialClassification']=@(Get-HairSystemCodeIntegritySummary -Events $parsed -Sha256 ([string]$record.executableSha256))
                    $record['smartAppControlRelated']=(@($record.codeIntegrityEvents | Where-Object {$_.id -eq 3118 -or $_.policyIds -contains '{0283ac0f-fff1-49ae-ada1-8a933130cad6}' -or @($_.eventData | Where-Object {$_.name -eq 'PolicyName' -and $_.value -eq 'VerifiedAndReputableDesktop'}).Count -gt 0}).Count -gt 0)
                    if($record.smartAppControlRelated){Write-Host 'SMART_APP_CONTROL_RELATED_DENIAL: Code Integrity correlation found; inspect process.json. This is not execution permission.'}
                } catch { $record.codeIntegrityReadStatus = 'UNAVAILABLE_OR_EMPTY'; $record['codeIntegrityReadError'] = $_.Exception.Message }
            }
        }
    }
    finally {
        if ($null -ne $process) {
            try {
                if ($started -and -not $process.HasExited) {
                    $process.Kill()
                    [void]$process.WaitForExit(10000)
                }
                if ($started -and $process.HasExited -and $null -eq $record.exitCode) {
                    $record.exitCode = $process.ExitCode
                }
            } catch { Write-Warning ("Process cleanup: " + $_.Exception.Message) }
            $process.Dispose()
        }
        if ($null -ne $outStream) { $outStream.Dispose() }
        if ($null -ne $errStream) { $errStream.Dispose() }
        # Inspect child diagnostics only after the raw output streams are closed.
        if ($record.failureKind -eq 'EXECUTION_POLICY_BLOCKED') {
            $record.rootFailureKind=$record.failureKind
            $record.rootNativeErrorCode=$record.nativeErrorCode
            $record.rootBlockedExecutable=$record.executable
            $record.rootEvidencePath=$recordPath
        } elseif ($record.failureKind -eq 'NONZERO_EXIT' -and [IO.File]::Exists($errPath)) {
            try {
                $marker=@(Get-Content -LiteralPath $errPath -Encoding UTF8 -Tail 200 | Where-Object { $_ -like 'HAIRSYSTEM_POLICY_DENIAL *' } | Select-Object -Last 1)
                if ($marker.Count -eq 1) {
                    $nested=$marker[0].Substring('HAIRSYSTEM_POLICY_DENIAL '.Length) | ConvertFrom-Json
                    if ($nested.kind -eq 'EXECUTION_POLICY_BLOCKED' -and $nested.nativeErrorCode -in @(4551,1260)) {
                        $record.rootFailureKind=$nested.kind
                        $record.rootNativeErrorCode=$nested.nativeErrorCode
                        $record.rootBlockedExecutable=$nested.executable
                        $record.rootEvidencePath=$nested.evidence
                        $record.policyIds=@($nested.policyIds)
                    }
                }
            } catch { $record['nestedDiagnosticError']=$_.Exception.Message }
        }
        if ($record.status -eq 'RUNNING') { $record.status = 'INTERRUPTED' }
        $record['finishedAtUtc'] = [DateTime]::UtcNow.ToString('o')
        $record['elapsedSeconds'] = [math]::Round($timer.Elapsed.TotalSeconds,3)
        try {
            [IO.File]::WriteAllText($recordPath,($record | ConvertTo-Json -Depth 10),(New-Object Text.UTF8Encoding($false)))
        } catch {
            if ($null -eq $failure) { throw }
            Write-Warning ("Could not save process metadata: " + $_.Exception.Message)
        }
        # Console is only a preview. The two files retain the original bytes.
        foreach ($p in @($outPath,$errPath)) {
            if (Test-Path -LiteralPath $p -PathType Leaf) {
                Write-Host ("--- {0} (last 60 lines) ---" -f $p)
                Get-Content -LiteralPath $p -Encoding UTF8 -Tail 60 -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_ }
            }
        }
    }
    if ($null -ne $failure) {
        if ($record.rootFailureKind -eq 'EXECUTION_POLICY_BLOCKED') {
            $marker=[ordered]@{kind=$record.rootFailureKind;nativeErrorCode=$record.rootNativeErrorCode;executable=$record.rootBlockedExecutable;evidence=$record.rootEvidencePath;policyIds=@($record.policyIds)}
            [Console]::Error.WriteLine('HAIRSYSTEM_POLICY_DENIAL '+($marker | ConvertTo-Json -Compress -Depth 5))
        }
        $rootDetail=''
        if ($record.rootFailureKind -eq 'EXECUTION_POLICY_BLOCKED') {
            $rootDetail=" RootFailureKind=$($record.rootFailureKind) RootNativeErrorCode=$($record.rootNativeErrorCode) RootBlockedExecutable=$($record.rootBlockedExecutable) RootEvidence=$($record.rootEvidencePath) PolicyIds=$($record.policyIds -join ',')"
        }
        throw "$Label failed. FailureKind=$($record.failureKind) ExitCode=$($record.exitCode) NativeErrorCode=$($record.nativeErrorCode) Message=$($record.message) Evidence=$recordPath$rootDetail"
    }
    Write-Host ("[PASS] {0} ExitCode={1}" -f $Label,$record.exitCode) -ForegroundColor Green
    return [pscustomobject]$record
}
