# No build, signing, policy changes or HairSystem launch. Not a readiness gate.
[CmdletBinding()]
param(
    [string]$Repo=(Join-Path $PSScriptRoot '..\..'),
    [string]$OutputRoot=(Join-Path $env:LOCALAPPDATA 'HairSystemPolicyPreflight'),
    [ValidateRange(1,90)][int]$Days=7,
    [ValidateRange(100,50000)][int]$MaxEvents=10000
)
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
. (Join-Path $PSScriptRoot 'Read-CodeIntegrityEvidence.ps1')
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
$root=[IO.Path]::GetFullPath((Join-Path $OutputRoot ((Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N').Substring(0,8))))
if($root.StartsWith($Repo.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Use an output directory outside the source repository.'}
[void][IO.Directory]::CreateDirectory($root)
function Save-Record($Data,[string]$Name){
    [IO.File]::WriteAllText((Join-Path $root $Name),(ConvertTo-Json -InputObject $Data -Depth 25),(New-Object Text.UTF8Encoding($false)))
}
$issues=New-Object 'System.Collections.Generic.List[string]'
$hostInfo=[ordered]@{os=$null;registry=$null;security=$null;executionPolicy=$null;deviceGuard=$null;isElevated=$null}
try{$hostInfo.os=Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber}catch{$issues.Add("OS: $($_.Exception.Message)")}
try{$hostInfo.registry=Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion' | Select-Object DisplayVersion,CurrentBuild,UBR,BuildLabEx,EditionID}catch{$issues.Add("Registry: $($_.Exception.Message)")}
try{$hostInfo.security=Get-MpComputerStatus | Select-Object SmartAppControlState,AMRunningMode,AntivirusEnabled,RealTimeProtectionEnabled}catch{$issues.Add("Security: $($_.Exception.Message)")}
try{$hostInfo.executionPolicy=@(Get-ExecutionPolicy -List | Select-Object Scope,ExecutionPolicy)}catch{$issues.Add("PS policy: $($_.Exception.Message)")}
try{$hostInfo.deviceGuard=Get-CimInstance -Namespace root\Microsoft\Windows\DeviceGuard -ClassName Win32_DeviceGuard | Select-Object CodeIntegrityPolicyEnforcementStatus,UsermodeCodeIntegrityPolicyEnforcementStatus,SecurityServicesRunning}catch{$issues.Add("DeviceGuard: $($_.Exception.Message)")}
try{$principal=New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent());$hostInfo.isElevated=$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)}catch{$issues.Add("Elevation: $($_.Exception.Message)")}
Save-Record $hostInfo 'host.json'
Write-Host '[1/4] Windows environment recorded'
$policy=[ordered]@{status='NOT_AVAILABLE';exitCode=$null;output=$null;parsed=$null}
try{
    $ci=Join-Path $env:SystemRoot 'System32\CiTool.exe'
    if(Test-Path -LiteralPath $ci -PathType Leaf){
        $prev=$ErrorActionPreference
        try{$ErrorActionPreference='Continue';$raw=@(& $ci -lp -json 2>&1);$policy.exitCode=$LASTEXITCODE}finally{$ErrorActionPreference=$prev}
        $policy.output=($raw | ForEach-Object { [string]$_ }) -join [Environment]::NewLine
        if($policy.exitCode -eq 0){
            try{
                $policy.parsed=$policy.output | ConvertFrom-Json
                $op=$policy.parsed.PSObject.Properties['OperationResult']
                if($null -ne $op -and [long]$op.Value -in @(-2147024891,2147942405)){$policy.status='ACCESS_DENIED';$issues.Add('CiTool: 0x80070005')}
                elseif($null -ne $op -and [long]$op.Value -ne 0){$policy.status='LIST_FAILED';$issues.Add("CiTool operation result: $($op.Value)")}
                else{$policy.status='LIST_READ'}
            }catch{$policy.status='OUTPUT_NOT_JSON'}
        }else{ $policy.status=if($policy.exitCode -in @(5,-2147024891,2147942405) -or $policy.output -match '-2147024891|0x80070005'){'ACCESS_DENIED'}else{'LIST_FAILED'};$issues.Add("CiTool exit: $($policy.exitCode)")}
    }
}catch{$issues.Add("CiTool: $($_.Exception.Message)")}
Save-Record $policy 'active_policies.json'
Write-Host "[2/4] Policy enumeration: $($policy.status)"
$images=@()
# Include retired image locations for historical denial inspection only; never launch them.
foreach($relative in @('bin\Release\HairSystem\HairSystem.exe','bin\Release\HairSystemExperiment\HairSystemExperiment.exe','bin\Release\HairSystemIntegrated\HairSystem.exe')){
    $path=Join-Path $Repo $relative
    $row=[ordered]@{path=$path;exists=(Test-Path -LiteralPath $path -PathType Leaf);sha256=$null;signatureStatus=$null;signatureMessage=$null;signer=$null;timestampSigner=$null;error=$null}
    if($row.exists){
        try{
            $row.sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
            $sig=Get-AuthenticodeSignature -LiteralPath $path
            $row.signatureStatus=[string]$sig.Status
            $row.signatureMessage=$sig.StatusMessage
            if($sig.SignerCertificate){$row.signer=$sig.SignerCertificate | Select-Object Subject,Issuer,Thumbprint,NotBefore,NotAfter}
            if($sig.TimeStamperCertificate){$row.timestampSigner=$sig.TimeStamperCertificate | Select-Object Subject,Issuer,Thumbprint,NotBefore,NotAfter}
            if((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -cne $row.sha256){throw 'Image changed during inspection.'}
        }catch{$row.error=$_.Exception.Message;$issues.Add("Image: $path : $($row.error)")}
    }
    $images+=[pscustomobject]$row
}
$certs=@()
foreach($scope in @('CurrentUser','LocalMachine')){
    try{
        $certs+=@(Get-ChildItem -Path "Cert:\$scope\My" -CodeSigningCert | ForEach-Object {
            [pscustomobject]@{scope=$scope;subject=$_.Subject;issuer=$_.Issuer;thumbprint=$_.Thumbprint;hasPrivateKey=$_.HasPrivateKey;notBefore=$_.NotBefore;notAfter=$_.NotAfter;selfIssued=($_.Subject -ceq $_.Issuer)}
        })
    }catch{$issues.Add("Certificate store $scope : $($_.Exception.Message)")}
}
Save-Record $images 'images.json'
Save-Record $certs 'certificates.json'
Write-Host '[3/4] Existing images and public certificate metadata recorded'
$events=@()
$readStatus='READ_FAILED'
try{
    $rawEvents=@(Get-WinEvent -FilterHashtable @{LogName='Microsoft-Windows-CodeIntegrity/Operational';Id=@(3033,3076,3077,3089,3118);StartTime=(Get-Date).AddDays(-$Days)} -MaxEvents $MaxEvents -ErrorAction Stop)
    $readStatus=if($rawEvents.Count -ge $MaxEvents){'LIMIT_REACHED'}else{'READ'}
    foreach($ev in $rawEvents){
        try{$events+=ConvertFrom-HairSystemCodeIntegrityXml -RawXml ($ev.ToXml())}catch{$issues.Add("Event $($ev.RecordId): $($_.Exception.Message)")}
    }
}catch{
    if($_.FullyQualifiedErrorId -like 'NoMatchingEventsFound*'){$readStatus='NO_EVENTS'}else{$issues.Add("Code Integrity: $($_.Exception.Message)")}
}
$matched=@(Select-HairSystemCodeIntegrityEvents -Events $events)
$xmlDir=Join-Path $root 'event_xml'
[void][IO.Directory]::CreateDirectory($xmlDir)
foreach($ev in $matched){
    $name=($ev.recordId -replace '[^0-9]','')
    if(-not $name){$name=[guid]::NewGuid().ToString('N')}
    [IO.File]::WriteAllText((Join-Path $xmlDir ($name+'.xml')),$ev.rawXml,(New-Object Text.UTF8Encoding($false)))
}
$fields=@(foreach($ev in $matched){
    foreach($field in $ev.eventData){
        if($field.name -match '(?i)sign|policy|verif|publisher|issuer|hash|filename|filepath'){
            [pscustomobject]@{recordId=$ev.recordId;id=$ev.id;activityId=$ev.activityId;match=$ev.match;name=$field.name;value=$field.value}
        }
    }
})
Save-Record $matched 'correlated_events.json'
Save-Record $fields 'signing_fields.json'
$fields | Export-Csv -LiteralPath (Join-Path $root 'signing_fields.csv') -NoTypeInformation -Encoding UTF8
$denials=@($matched | Where-Object {$_.match -eq 'IMAGE_NAME_CANDIDATE' -and $_.id -in @(3033,3077,3118)})
Save-Record @(Get-HairSystemCodeIntegritySummary -Events $events) 'denial_classification.json'
# Prior local captures remain evidence when the rolling event log loses entries.
$prior=@()
$priorReadErrors=@()
foreach($dir in @(Get-ChildItem -LiteralPath $OutputRoot -Directory -ErrorAction SilentlyContinue | Where-Object {$_.FullName -ne $root} | Sort-Object Name -Descending | Select-Object -First 20)){
    $file=Join-Path $dir.FullName 'correlated_events.json'
    if(-not (Test-Path -LiteralPath $file -PathType Leaf)){continue}
    try{
        if((Get-Item -LiteralPath $file).Length -gt 32MB){throw 'Prior event record exceeds inspection limit.'}
        $saved=@(Get-Content -LiteralPath $file -Raw -Encoding UTF8 | ConvertFrom-Json)
        foreach($item in $saved){
            if($null -ne $item -and $item.rawXml){
                $prior+=ConvertFrom-HairSystemCodeIntegrityXml -RawXml $item.rawXml
            }
        }
    }catch{$priorReadErrors+= "$file : $($_.Exception.Message)"}
}
$priorMatched=@(Select-HairSystemCodeIntegrityEvents -Events $prior)
$flatNow=@(Get-HairSystemFlatHashDenials -Events $matched -Images $images)
$flatPrior=@(Get-HairSystemFlatHashDenials -Events $priorMatched -Images $images)
Save-Record ([ordered]@{currentEventLog=$flatNow;previousLocalCaptures=$flatPrior;previousCaptureReadErrors=$priorReadErrors;currentAdmissionVerified=$false}) 'identical_image_denials.json'
Write-Host "Identical byte denial records: current=$($flatNow.Count), previous=$($flatPrior.Count)"

$status=if($denials.Count){'HISTORICAL_DENIAL_EVIDENCE_FOUND'}elseif($flatPrior.Count){'PRIOR_IDENTICAL_IMAGE_DENIAL_FOUND'}elseif($readStatus -in @('READ','NO_EVENTS','LIMIT_REACHED')){'NO_MATCHING_DENIAL_IN_CURRENT_LOG_NOT_PERMISSION'}else{'EVENT_LOG_UNAVAILABLE'}
Save-Record ([ordered]@{schema='hairsystem-policy-preflight-v1';status=$status;eventReadStatus=$readStatus;parsedEvents=$events.Count;candidateEvents=$matched.Count;candidateDenials=$denials.Count;currentIdenticalImageDenials=$flatNow.Count;priorIdenticalImageDenials=$flatPrior.Count;policyListStatus=$policy.status;issues=@($issues.ToArray());formalEvidence=$false;readyForFormal=$false;executionAdmissionVerified=$false;formalMeasurements=0;buildRequested=$false;signingRequested=$false;policyChangesRequested=$false;capturedAtUtc=[DateTime]::UtcNow.ToString('o')}) 'result.json'
Write-Host "[4/4] Code Integrity: $readStatus; candidate denials=$($denials.Count)"
$zip="$root.zip"
try{Compress-Archive -LiteralPath $root -DestinationPath $zip -CompressionLevel Optimal -ErrorAction Stop;Write-Host "RESULT ZIP: $zip"}catch{Write-Warning "ZIP failed; evidence directory preserved: $($_.Exception.Message)"}
Write-Host "FINAL STATUS: $status"
Write-Host 'READY_FOR_FORMAL: FALSE (inspection only)'
Write-Host "EVIDENCE: $root"
