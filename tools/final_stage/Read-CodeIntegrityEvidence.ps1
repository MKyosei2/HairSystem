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
