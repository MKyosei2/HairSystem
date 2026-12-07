# Read-only Code Integrity evidence. Compatible with Windows PowerShell 5.1.
function ConvertFrom-HairSystemCodeIntegrityXml {
    param([Parameter(Mandatory=$true)][string]$RawXml)
    [xml]$xml=$RawXml
    $sys=$xml.SelectSingleNode("/*[local-name()='Event']/*[local-name()='System']")
    if($null -eq $sys){throw 'Missing event System element.'}
    $cor=$sys.SelectSingleNode("*[local-name()='Correlation']")
    $activity=if($null -ne $cor){$cor.GetAttribute('ActivityID')}else{''}
    $guid=[guid]::Empty
    if([guid]::TryParse($activity,[ref]$guid) -and $guid -ne [guid]::Empty){$activity=$guid.ToString('D')}else{$activity=''}
    $data=@($xml.SelectNodes("//*[local-name()='EventData']/*[local-name()='Data']") | ForEach-Object {
        [pscustomobject]@{name=$_.GetAttribute('Name');value=$_.InnerText}
    })
    $id=$sys.SelectSingleNode("*[local-name()='EventID']")
    $rid=$sys.SelectSingleNode("*[local-name()='EventRecordID']")
    $time=$sys.SelectSingleNode("*[local-name()='TimeCreated']")
    [pscustomobject]@{
        id=if($id){[int]$id.InnerText}else{0}
        recordId=if($rid){$rid.InnerText}else{''}
        timeUtc=if($time){$time.GetAttribute('SystemTime')}else{''}
        activityId=$activity
        eventData=$data
        rawXml=$RawXml
    }
}
function Select-HairSystemCodeIntegrityEvents {
    param([AllowEmptyCollection()][object[]]$Events)
    # Filename matches identify candidates, not exact image hashes or policy approval.
    $direct=@($Events | Where-Object {
        @($_.eventData | Where-Object {$_.value -match '(?i)(?:^|[\\/])HairSystem(?:Experiment)?\.exe(?:$|["\s])'}).Count -gt 0
    })
    $activities=@($direct | ForEach-Object {$_.activityId} | Where-Object {$_} | Sort-Object -Unique)
    foreach($event in $Events){
        $match=if($direct -contains $event){'IMAGE_NAME_CANDIDATE'}elseif($event.activityId -and $activities -contains $event.activityId){'SAME_ACTIVITY_CANDIDATE'}else{''}
        if($match){
            [pscustomobject]@{match=$match;id=$event.id;recordId=$event.recordId;timeUtc=$event.timeUtc;activityId=$event.activityId;eventData=$event.eventData;rawXml=$event.rawXml}
        }
    }
}

# Only a 3077 flat SHA-256 is comparable to Get-FileHash.
function Get-HairSystemFlatHashDenials {
    param([AllowEmptyCollection()][object[]]$Events,[AllowEmptyCollection()][object[]]$Images)
    foreach($ev in @($Events | Where-Object {$_.id -eq 3077})){
        $hashes=@($ev.eventData | Where-Object {($_.name -replace '\s','') -ieq 'SHA256FlatHash'} | ForEach-Object {$_.value} | Where-Object {$_ -match '^[0-9a-fA-F]{64}$'} | Sort-Object -Unique)
        if($hashes.Count -ne 1){continue}
        foreach($image in @($Images | Where-Object {$_.sha256 -and $_.sha256 -ieq $hashes[0]})){
            [pscustomobject]@{path=$image.path;sha256=$hashes[0];recordId=$ev.recordId;timeUtc=$ev.timeUtc;activityId=$ev.activityId;eventData=$ev.eventData;meaning='PRIOR_DENIAL_OF_IDENTICAL_BYTES_NOT_CURRENT_ADMISSION_TEST'}
        }
    }
}

# Evidence classification is deliberately distinct from OS admission.
function Get-HairSystemCodeIntegritySummary {
    param([AllowEmptyCollection()][object[]]$Events,[string]$Sha256='')
    $rows=@(Select-HairSystemCodeIntegrityEvents -Events $Events)
    $result=@(foreach($denial in @($rows | Where-Object {$_.id -in @(3033,3077,3118)})){
        $related=@($rows | Where-Object {$_ -eq $denial -or ($denial.activityId -and $_.activityId -eq $denial.activityId)})
        $fields=@($related | ForEach-Object {$_.eventData})
        $policies=@($fields | Where-Object {($_.name -replace '\s','') -match '^(PolicyName|PolicyID|PolicyGUID)$'} | ForEach-Object {$_.value} | Sort-Object -Unique)
        $flat=@($related | Where-Object {$_.id -eq 3077} | ForEach-Object {$_.eventData} | Where-Object {($_.name -replace '\s','') -ieq 'SHA256FlatHash'} | ForEach-Object {$_.value} | Where-Object {$_ -match '^[0-9a-fA-F]{64}$'} | Sort-Object -Unique)
        $sac=($policies -contains 'VerifiedAndReputableDesktop' -or $policies -contains '{0283ac0f-fff1-49ae-ada1-8a933130cad6}' -or $policies -contains '0283ac0f-fff1-49ae-ada1-8a933130cad6' -or @($related | Where-Object {$_.id -eq 3118}).Count -gt 0)
        [pscustomobject]@{recordId=$denial.recordId;activityId=$denial.activityId;eventIds=@($related | ForEach-Object {$_.id} | Sort-Object -Unique);policyNamesOrIds=$policies;classification=if($sac){'SMART_APP_CONTROL_RELATED_DENIAL'}else{'CODE_INTEGRITY_DENIAL_CANDIDATE'};exactFlatHashMatch=($Sha256 -match '^[0-9a-fA-F]{64}$' -and $flat.Count -eq 1 -and $flat[0] -ieq $Sha256);signingFields=@($fields | Where-Object {$_.name -match '(?i)sign|verif|publisher|issuer|root|status'});executionPermissionVerified=$false}
    })
    return $result
}
function Get-HairSystemSmartAppControlState {
    try {
        $state=(Get-MpComputerStatus -ErrorAction Stop).SmartAppControlState
        if ($null -eq $state) { return 'Unknown' }
        return [string]$state
    } catch { return 'Unknown' }
}
# Conservative project preflight, not a replacement for the Windows decision.
function Get-HairSystemFormalPolicyAssessment {
    param([ValidateSet('LocalBuild','LocalResearch','ApprovedArtifact')][string]$ArtifactMode,[string]$SmartAppControlState,[bool]$SelfIssued=$false,[bool]$SignerKnown=$false)
    $blocked=$SmartAppControlState -ieq 'On' -and (($ArtifactMode -eq 'LocalBuild' -and $SignerKnown -and $SelfIssued) -or $ArtifactMode -eq 'LocalResearch')
    [pscustomobject]@{artifactMode=$ArtifactMode;smartAppControlState=$SmartAppControlState;signerKnown=$SignerKnown;selfIssued=$SelfIssued;status=if($blocked){'PROJECT_PREFLIGHT_BLOCKED'}else{'OS_ADMISSION_NOT_VERIFIED'};executionPermissionVerified=$false}
}
function Assert-HairSystemFormalPolicyAssessment {
    param($Assessment)
    Write-Host "Execution preflight: $($Assessment.status); SAC=$($Assessment.smartAppControlState); mode=$($Assessment.artifactMode)"
    if($Assessment.status -eq 'PROJECT_PREFLIGHT_BLOCKED'){
        throw 'FORMAL_POLICY_PREFLIGHT_BLOCKED: Smart App Control is On. This project refuses unsigned research or self-issued local formal signing on this host. No rebuild or execution retry. Obtain authorized publisher-signed artifacts or use an independently permitted measurement host. No Windows settings changed.'
    }
}
