$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\..\tools\final_stage\Read-CodeIntegrityEvidence.ps1')
$xml1='<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event"><System><EventID>3077</EventID><EventRecordID>1</EventRecordID><Correlation ActivityID="{12345678-1234-1234-1234-123456789abc}"/></System><EventData><Data Name="FileName">\Device\Volume1\HairSystem.exe</Data><Data Name="RequestedSigningLevel">12</Data></EventData></Event>'
$xml2='<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event"><System><EventID>3089</EventID><EventRecordID>2</EventRecordID><Correlation ActivityID="{12345678-1234-1234-1234-123456789ABC}"/></System><EventData><Data Name="VerificationError">7</Data></EventData></Event>'
$xml3='<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event"><System><EventID>3089</EventID><EventRecordID>3</EventRecordID></System><EventData><Data Name="VerificationError">8</Data></EventData></Event>'
$events=@(foreach($x in @($xml1,$xml2,$xml3)){ConvertFrom-HairSystemCodeIntegrityXml -RawXml $x})
$found=@(Select-HairSystemCodeIntegrityEvents -Events $events)
if($found.Count -ne 2 -or $found[0].match -ne 'IMAGE_NAME_CANDIDATE' -or $found[1].match -ne 'SAME_ACTIVITY_CANDIDATE'){throw 'Event correlation fixture failed.'}
if($found[0].eventData[1].value -ne '12' -or $found[1].eventData[0].value -ne '7'){throw 'Signing field preservation failed.'}
if(@(Select-HairSystemCodeIntegrityEvents -Events @()).Count -ne 0){throw 'Empty input fixture failed.'}
foreach($file in @('Read-CodeIntegrityEvidence.ps1','Get-WindowsPolicyPreflight.ps1')){
    $tokens=$null;$errors=$null
    [void][System.Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot ('..\..\tools\final_stage\'+$file)),[ref]$tokens,[ref]$errors)
    if(@($errors).Count){throw ($errors | Out-String)}
}
Write-Host 'Code Integrity read-only evidence fixtures PASS'

$hash='0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef'
$fixture='<Event><System><EventID>3077</EventID><EventRecordID>4</EventRecordID></System><EventData><Data Name="File Name">\Device\Volume1\HairSystem.exe</Data><Data Name="SHA256 Flat Hash">'+$hash+'</Data></EventData></Event>'
$im=@([pscustomobject]@{path='HairSystem.exe';sha256=$hash.ToUpperInvariant()})
$match=@(Get-HairSystemFlatHashDenials -Events @(ConvertFrom-HairSystemCodeIntegrityXml -RawXml $fixture) -Images $im)
if($match.Count -ne 1 -or $match[0].recordId -ne '4'){throw 'Flat hash identity fixture failed.'}
$nonflat=$fixture.Replace('SHA256 Flat Hash','SHA256 Hash')
if(@(Get-HairSystemFlatHashDenials -Events @(ConvertFrom-HairSystemCodeIntegrityXml -RawXml $nonflat) -Images $im).Count -ne 0){throw 'PE hash must not be treated as flat hash.'}

$xml4='<Event><System><EventID>3118</EventID><EventRecordID>5</EventRecordID><Correlation ActivityID="{12345678-1234-1234-1234-123456789abc}"/></System><EventData><Data Name="PolicyName">VerifiedAndReputableDesktop</Data></EventData></Event>'
$linked=@($events)+@(ConvertFrom-HairSystemCodeIntegrityXml -RawXml $xml4)
$summary=@(Get-HairSystemCodeIntegritySummary -Events $linked)
if(-not @($summary | Where-Object {$_.classification -eq 'SMART_APP_CONTROL_RELATED_DENIAL' -and $_.eventIds -contains 3089 -and $_.eventIds -contains 3118}).Count){throw 'SAC activity correlation fixture failed.'}
$a=Get-HairSystemFormalPolicyAssessment -ArtifactMode LocalBuild -SmartAppControlState On -SelfIssued $true -SignerKnown $true
if($a.status -ne 'PROJECT_PREFLIGHT_BLOCKED' -or $a.executionPermissionVerified){throw 'Self-issued SAC preflight failed.'}
foreach($mode in @('LocalBuild','ApprovedArtifact')){
    $a=Get-HairSystemFormalPolicyAssessment -ArtifactMode $mode -SmartAppControlState On -SignerKnown $true
    if($a.status -ne 'OS_ADMISSION_NOT_VERIFIED' -or $a.executionPermissionVerified){throw 'Preflight falsely certified or rejected a publisher.'}
}
if((Get-HairSystemFormalPolicyAssessment -ArtifactMode LocalResearch -SmartAppControlState On).status -ne 'PROJECT_PREFLIGHT_BLOCKED'){throw 'Unsigned SAC preflight failed.'}
if((Get-HairSystemFormalPolicyAssessment -ArtifactMode LocalBuild -SmartAppControlState Unknown -SelfIssued $true -SignerKnown $true).executionPermissionVerified){throw 'Unknown SAC state falsely certified.'}
Write-Host 'SAC evidence and conservative project preflight fixtures PASS'
