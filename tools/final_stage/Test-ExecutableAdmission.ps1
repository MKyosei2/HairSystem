# Diagnostics for the two logical roles of one normal executable. No formal session,
# signing, policy change, alternate loader or automatic rebuild/retry.
[CmdletBinding()]
param(
    [string]$Repo=(Join-Path $PSScriptRoot '..\..'),
    [ValidateSet('Viewer','Experiment','Both')][string]$Target='Both',
    [ValidateSet('Debug','Release')][string]$Configuration='Release',
    [string]$OutputRoot=(Join-Path $env:LOCALAPPDATA 'HairSystemAdmissionDiagnostics'),
    [switch]$Build,
    [switch]$Probe,
    [string]$KnownWorkingExecutable='',
    [string]$KnownWorkingSha256='',
    [string]$HistoricalSessionDirectory='',
    [string]$HistoricalArchive='',
    [string]$ExpectedHistoricalArchiveSha256='0427f5ff361740fc00c966569b7d927b0bab518760d3e236922c7f61d1b7dfe9'
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
. (Join-Path $PSScriptRoot 'Invoke-HairSystemNativeProcess.ps1')
. (Join-Path $PSScriptRoot 'Read-HistoricalAdmissionEvidence.ps1')
. (Join-Path $PSScriptRoot 'Resolve-HairSystemMSBuild.ps1')
. (Join-Path $PSScriptRoot 'Read-HairSystemBuildReceipt.ps1')
. (Join-Path $PSScriptRoot 'Read-CodeIntegrityEvidence.ps1')
if($HistoricalArchive -and $HistoricalSessionDirectory){throw 'Specify either a historical ZIP or directory, not both.'}
function GitText([string[]]$Arguments){
    $value=@(& git.exe -C $Repo @Arguments)
    if($LASTEXITCODE -ne 0){throw "git failed: $($Arguments -join ' ')"}
    return ($value -join [Environment]::NewLine).Trim()
}
function Write-NewJson($Data,[string]$Path){
    if(Test-Path -LiteralPath $Path){throw "Evidence exists: $Path"}
    [IO.File]::WriteAllText($Path,($Data | ConvertTo-Json -Depth 20),(New-Object Text.UTF8Encoding($false)))
}
function Get-Sha([string]$Path){return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()}
$head=GitText @('rev-parse','HEAD')
$tree=GitText @('rev-parse','HEAD^{tree}')
$dirty=GitText @('status','--porcelain=v1','--untracked-files=all')
if($Build -and $dirty){throw 'Local source changes exist. No build performed.'}
if($Build -or $Probe){
    if(@(Get-Process -Name HairSystem -ErrorAction SilentlyContinue).Count){throw 'Close existing HairSystem processes before diagnostic build/probe.'}
}
$root=Join-Path $OutputRoot ((Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N').Substring(0,8))
$fullRoot=[IO.Path]::GetFullPath($root)
if($fullRoot.StartsWith($Repo.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Use an evidence directory outside the source repository.'}
[void][IO.Directory]::CreateDirectory($fullRoot)
$hostInfo=[ordered]@{os=(Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber);computer=$env:COMPUTERNAME;powerShell=$PSVersionTable.PSVersion.ToString();smartAppControl=$null;smartAppControlReadError=$null}
try{$hostInfo.smartAppControl=(Get-MpComputerStatus -ErrorAction Stop).SmartAppControlState.ToString()}catch{$hostInfo.smartAppControlReadError=$_.Exception.Message}
$history=[ordered]@{
    referenceCommit='21e206250d902912fc429c0c024dcc992f522466'
    referenceSession='thesis_7032_20260919_195059_703'
    recordedOsBuild='10.0.26200'
    recordedFormalRevision='70.31'
    referenceNativeExperimentProjectPresent=$false
    referenceSignerNotIndependentlyVerified=$true
    source='Historical thesis appendix I.1 and pilot B0 S13 environment record; repository comparison'
    historicalSession=$null;historicalSigning=$null;readError=$null;comparison=$null
}
if($HistoricalSessionDirectory -or $HistoricalArchive){
    try{
        $history.comparison=Read-HistoricalAdmissionEvidence -SessionDirectory $HistoricalSessionDirectory -Archive $HistoricalArchive -ExpectedArchiveSha256 $ExpectedHistoricalArchiveSha256
        $history.historicalSession=$history.comparison.session
        $history.historicalSigning=$history.comparison.signing
    }catch{$history.readError=$_.Exception.Message;Write-Warning "Historical evidence: $($history.readError)"}
}
# One binary; separate logical modes. A failed probe stops subsequent probes.
$names=@('HairSystem')
$workingReference=$null
if($KnownWorkingExecutable -or $KnownWorkingSha256){
    if(-not $KnownWorkingExecutable -or $KnownWorkingSha256 -notmatch '^[0-9a-fA-F]{64}$'){throw 'Supply the actual normally launched executable path and its separately captured SHA-256 together.'}
    if($Build){throw 'Working artifact comparison is inspection-only; do not rebuild the reference.'}
    $workingPath=(Resolve-Path -LiteralPath $KnownWorkingExecutable).ProviderPath
    if((Get-Sha $workingPath) -ine $KnownWorkingSha256){throw 'Known-working reference has changed.'}
    $workingReference=[ordered]@{path=$workingPath;sha256=$KnownWorkingSha256.ToLowerInvariant();executionReportedByOperator=$true;executionIndependentlyVerified=$false;receipt=(Read-HairSystemBuildReceipt -Executable $workingPath)}
    Write-NewJson $workingReference (Join-Path $fullRoot 'operator_working_reference.json')
}
$rows=@()
foreach($name in $names){
    $selection=$Target
    $path=Join-Path $Repo ("bin\$Configuration\$name\$name.exe")
    $targetRoot=Join-Path $fullRoot $name
    [void][IO.Directory]::CreateDirectory($targetRoot)
    $row=[ordered]@{target=$selection;path=$path;buildStatus='NOT_REQUESTED';packagingStatus='NOT_CHECKED';probeStatus='NOT_REQUESTED';sha256=$null;signatureStatus=$null;signerSubject=$null;signerThumbprint=$null;historicalSignerComparison='NOT_AVAILABLE';historicalViewerHashComparison='NOT_AVAILABLE';nativeErrorCode=$null;failureKind=$null;processEvidence=$null;sourceIdentityVerified=$false;buildReceipt=$null;msbuildPath=$null;workingReferenceComparison='NOT_SUPPLIED';error=$null}
    try{
        if($Build){
            $row.buildStatus='FAILED'
            $buildArgs=@((Join-Path $Repo ($name+'.vcxproj')),'/m','/t:Build','/nologo',"/p:Configuration=$Configuration",'/p:Platform=x64','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalBuild=false','/p:HairGpuFormalSelfTest=false')
            # Diagnostic build only, no execution.
            $buildArgs+=@('/p:BuildProjectReferences=false')
            $row.msbuildPath=Resolve-HairSystemMSBuild
            $null=Invoke-HairSystemNativeProcess -FilePath $row.msbuildPath -Arguments $buildArgs -Label 'Incremental project build' -EvidenceRoot (Join-Path $targetRoot 'build') -WorkingDirectory $Repo -TimeoutSeconds 1800
            $row.buildStatus='PASS'
        }
        if(-not (Test-Path -LiteralPath $path -PathType Leaf)){throw "Executable absent: $path"}
        $row.sha256=Get-Sha $path
        $row.buildReceipt=Read-HairSystemBuildReceipt -Executable $path -ExpectedProject $name -ExpectedConfiguration $Configuration
        if($null -ne $workingReference){$row.workingReferenceComparison=if($row.sha256 -ieq $workingReference.sha256){'IDENTICAL_BYTES'}else{'DIFFERENT_BYTES'}}
        $signature=Get-AuthenticodeSignature -LiteralPath $path
        $row.signatureStatus=[string]$signature.Status
        if($null -ne $signature.SignerCertificate){
            $row.signerSubject=$signature.SignerCertificate.Subject
            $row.signerThumbprint=$signature.SignerCertificate.Thumbprint
        }
        if($null -ne $history.comparison -and $history.comparison.status -eq 'RECORDED_IDENTITIES_CONSISTENT'){
            $row.historicalSignerComparison=if($row.signerThumbprint -and $row.signerThumbprint -ieq $history.comparison.recordedSignerThumbprint){'MATCH'}elseif($row.signerThumbprint){'DIFFERENT'}else{'CURRENT_SIGNER_ABSENT'}
            $row.historicalViewerHashComparison=if($row.sha256 -ieq $history.comparison.recordedViewerSha256){'MATCH'}else{'DIFFERENT'}
        }
        $row['historicalDenials']=@()
        $row['historicalDenialReadStatus']='NOT_READ'
        $row['executionPermissionVerified']=$false
        try{
            $ciEvents=@(Get-WinEvent -FilterHashtable @{LogName='Microsoft-Windows-CodeIntegrity/Operational';Id=@(3033,3077,3089,3118);StartTime=(Get-Date).AddDays(-7)} -MaxEvents 2000 -ErrorAction Stop | ForEach-Object {ConvertFrom-HairSystemCodeIntegrityXml -RawXml ($_.ToXml())})
            $row.historicalDenials=@(Get-HairSystemCodeIntegritySummary -Events $ciEvents -Sha256 $row.sha256)
            $row.historicalDenialReadStatus='READ'
        }catch{$row.historicalDenialReadStatus='UNAVAILABLE_OR_EMPTY'}
        $row.packagingStatus='FAILED'
        & (Join-Path $Repo 'tests\final_stage\Test-WindowsExecutablePackaging.ps1') -Repo $Repo -Configuration $Configuration -Target $selection
        $row.packagingStatus='PASS'
        if((Get-Sha $path) -cne $row.sha256){throw 'Executable changed during inspection.'}
        if($Probe){
            $row.probeStatus='FAILED'
            $arguments=switch($selection){'Viewer'{'--native-self-test'} 'Experiment'{'--self-test'} default{'--native-self-test';'--self-test'}}
            foreach($argument in $arguments){
                $probeRoot=Join-Path (Join-Path $targetRoot 'probe') ($argument.TrimStart('-'))
                try{
                    $result=Invoke-HairSystemNativeProcess -FilePath $path -Arguments @($argument) -Label "Ordinary single-image self-test $argument" -EvidenceRoot $probeRoot -WorkingDirectory (Split-Path -Parent $path) -TimeoutSeconds 300
                    if($result.status -ne 'PASS' -or -not $result.processStarted -or $result.exitCode -ne 0 -or (Get-Sha $path) -cne $row.sha256){throw 'Probe evidence or executable identity mismatch.'}
                }finally{
                    if(Test-Path -LiteralPath $probeRoot){
                        $files=@(Get-ChildItem -LiteralPath $probeRoot -Filter process.json -File -Recurse)
                        if($files.Count -eq 1){
                            $record=Get-Content -LiteralPath $files[0].FullName -Raw -Encoding UTF8 | ConvertFrom-Json
                            $row.processEvidence=$files[0].FullName
                            $row.nativeErrorCode=$record.nativeErrorCode
                            $row.failureKind=$record.failureKind
                            if($record.failureKind -eq 'EXECUTION_POLICY_BLOCKED'){$row.probeStatus='OS_EXECUTION_BLOCKED'}
                        }
                    }
                }
            }
            $row.probeStatus='PASS'
            $row.executionPermissionVerified=$true
        }
    }catch{$row.error=$_.Exception.Message;Write-Warning "$selection : $($row.error)"}
    # Existing binaries and incremental builds are not independently pinned
    # to the source tree by this diagnostic; never certify formal provenance.
    Write-NewJson $row (Join-Path $targetRoot 'result.json')
    $rows+=[pscustomobject]$row
}
if($null -ne $workingReference -and (Get-Sha $workingReference.path) -ine $workingReference.sha256){throw 'Working reference changed during comparison.'}
$allGood=@($rows | Where-Object {$_.error -or $_.packagingStatus -ne 'PASS' -or ($Probe -and $_.probeStatus -ne 'PASS')}).Count -eq 0
$unchanged=(GitText @('rev-parse','HEAD')) -ceq $head -and (GitText @('status','--porcelain=v1','--untracked-files=all')) -ceq $dirty
$status=if(-not $unchanged){'SOURCE_STATE_CHANGED'}elseif(-not $allGood){'DIAGNOSTIC_INCOMPLETE'}elseif($Probe){'SELECTED_SELF_TESTS_PASSED'}else{'INSPECTION_COMPLETE'}
Write-NewJson ([ordered]@{schema='hairsystem-executable-admission-diagnostics-v1';status=$status;commit=$head;sourceTree=$tree;sourceStateUnchanged=$unchanged;host=$hostInfo;historicalReference=$history;workingReference=$workingReference;target=$Target;configuration=$Configuration;buildRequested=[bool]$Build;probeRequested=[bool]$Probe;formalEvidence=$false;formalMeasurements=0;rows=$rows}) (Join-Path $fullRoot 'admission_diagnostics.json')
$rows | Select-Object target,buildStatus,packagingStatus,probeStatus,nativeErrorCode,error | Format-Table -AutoSize | Out-Host
Write-Host "DIAGNOSTIC STATUS: $status"
Write-Host "Evidence: $fullRoot"
if(-not $allGood -or -not $unchanged){throw 'One or more requested diagnostics did not pass. No formal readiness asserted.'}
