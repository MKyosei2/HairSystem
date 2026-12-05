# Shared Windows PowerShell 5.1 native process runner.
# Do not pipe native stderr through the PowerShell error stream.
# Keep original output bytes and explicit process exit codes.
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
        throw "$Label failed. ExitCode=$($record.exitCode) NativeErrorCode=$($record.nativeErrorCode) Message=$($record.message) Evidence=$recordPath"
    }
    Write-Host ("[PASS] {0} ExitCode={1}" -f $Label,$record.exitCode) -ForegroundColor Green
    return [pscustomobject]$record
}
