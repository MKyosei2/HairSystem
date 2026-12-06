[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,[switch]$AfterPreparationTests,[string]$ExpectedSha256='')
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
$exe=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
$testedHash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if($AfterPreparationTests -and ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $testedHash -ine $ExpectedSha256)){throw 'Pinned preparation identity required.'}
if($ExpectedSha256 -and -not $AfterPreparationTests){throw 'ExpectedSha256 requires AfterPreparationTests.'}
$git=(Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$files=@(& $git -C $Repo ls-files)
if($LASTEXITCODE -ne 0){throw 'Cannot enumerate tracked sources.'}
$forbidden=@($files|Where-Object {$_ -match '(?i)\.(py|pyw|pyc|pyo|ipynb)$' -or $_ -match '(?i)(^|/)(Pipfile(\.lock)?|poetry\.lock|requirements[^/]*\.txt)$'})
if($forbidden.Count){throw ('Retired source/dependency files remain: '+($forbidden -join ', '))}
foreach($file in $files){
    if($file -eq 'tools/final_stage/Test-NativeOnlyContracts.ps1' -or $file -notmatch '(?i)\.(ps1|bat|cmd|yml|yaml|cpp|h|inl|vcxproj|props|targets|cmake|sh)$'){continue}
    $body=[IO.File]::ReadAllText((Join-Path $Repo $file))
    if($body -match '(?im)^\s*(?:&\s*)?(?:python(?:3|\.exe)?|py\.exe)\s+[-"\x27]' -or $body -match '(?im)actions/setup-python@|shell:\s*python\s*$|legacy_interpreter\b|runProcess\(\{python,|ProcessSpec\s+\w+\{python,'){throw "Interpreter launch dependency: $file"}
}
foreach($script in @('FormalRecovery.ps1','FormalStorage.ps1','FormalArchive.ps1','Run_Thesis_B0_P_Native.ps1','Run_Thesis_B0_P_Formal_7032_FIXED.ps1')){
    $tokens=$null;$parseErrors=$null
    $null=[System.Management.Automation.Language.Parser]::ParseFile((Join-Path $Repo ('tools/final_stage/'+$script)),[ref]$tokens,[ref]$parseErrors)
    if($parseErrors.Count){throw ($parseErrors|Out-String)}
}
if(-not $AfterPreparationTests){
    & $exe --self-test
    if($LASTEXITCODE -ne 0){throw 'Native self-test failed.'}
    & $exe --source-contract-tests $Repo
    if($LASTEXITCODE -ne 0){throw 'Native source regression failed.'}
    & $exe --native-formal-plan-self-test $Repo
    if($LASTEXITCODE -ne 0){throw 'Formal plan regression failed.'}
}
$scenario=(1..18|ForEach-Object {'S{0:D2}' -f $_}) -join ','
foreach($rev in @('70.30','70.31','70.32')){
    $total=0;$methods=@{B0=0;P=0}
    foreach($p in @(@('pilot','S01,S07,S13,S16,S17',1,10),@('formal','all',1,36),@('performance','all',1,36),@('determinism','S01',2,4),@('soak','S01,S13',1,4))){
        $json=& $exe --native-formal-plan $Repo $p[0] $p[1] '1' $p[2] $rev
        if($LASTEXITCODE -ne 0){throw "Native plan failed: $rev $($p[0])"}
        $plan=$json|Out-String|ConvertFrom-Json
        $rows=@($plan.runs)
        if($rows.Count -ne $p[3] -or $plan.formalEvidence -ne $false){throw 'Plan count or classification mismatch'}
        foreach($row in $rows){$methods[$row.variant]++;$total++}
        $pairs=@($rows|Group-Object scenario,seed,repetition)
        foreach($pair in $pairs){if($pair.Count -ne 2 -or (@($pair.Group.variant|Sort-Object) -join ',') -ne 'B0,P'){throw 'Missing paired comparison'}}
    }
    if($total -ne 90 -or $methods.B0 -ne 45 -or $methods.P -ne 45){throw "90-run design mismatch: $rev"}
}
foreach($method in @('B0','P')){
    $raw=& $exe --method-settings $method
    if($LASTEXITCODE -ne 0){throw 'Method settings failed'}
    $settings=$raw|Out-String|ConvertFrom-Json
    if($method -eq 'B0' -and ($settings.enableNoNoveltyBaseline -ne $true -or $settings.enableSegmentGroupSleep -ne $false)){throw 'Baseline flags invalid'}
    if($method -eq 'P' -and ($settings.enableNoNoveltyBaseline -ne $false -or $settings.enableSegmentGroupIntegratedState -ne $true)){throw 'Proposal flags invalid'}
}
if((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $testedHash){throw 'Native image changed during dependency and plan checks.'}
if($AfterPreparationTests){Write-Host 'NATIVE_DEPENDENCY_AND_PLAN_CHECKS_PASS (self-tests owned by preceding preparation suite)'}else{Write-Host 'NATIVE_ONLY_CONTRACTS_PASS'}
