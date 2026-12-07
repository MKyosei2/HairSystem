param([string]$NativeExe = "")
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).ProviderPath
$tools = Join-Path $root 'tools\final_stage'
if (-not $NativeExe) { $NativeExe = Join-Path $root 'bin\Release\HairSystem\HairSystem.exe' }
$NativeExe = (Resolve-Path -LiteralPath $NativeExe).ProviderPath
function Read-Source([string]$p) { [IO.File]::ReadAllText($p,[Text.Encoding]::UTF8).Replace([string][char]13,'') }
function Require([bool]$condition,[string]$message) { if (-not $condition) { throw $message } }
function Has([string]$source,[string]$token) { Require ($source.Contains($token)) ("Missing contract: " + $token) }
function Lacks([string]$source,[string]$token) { Require (-not $source.Contains($token)) ("Forbidden contract: " + $token) }
Require (-not (Test-Path -LiteralPath (Join-Path $tools 'Run_Thesis_B0_P_Formal_7032_All.ps1'))) 'Retired public entry must remain removed'
$fixed = Read-Source (Join-Path $tools 'Run_Thesis_B0_P_Formal_7032_FIXED.ps1')
$doc = Read-Source (Join-Path $root 'docs\experiments\NOVELTY01_FORMAL_7032_ORCHESTRATION.md')
Has $doc 'formal revision 70.32'
foreach ($token in @('$FormalRevision = "70.32"','Run_Thesis_B0_P_Formal_7032.ps1','8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c','Get-ActivePowerSchemeGuid','powerPlanGuid','formal_window_guard_7032.json','fixed-client-window-guard-v2','viewerExit92RemainsFatal','FORMAL_COMPLETE_VALID','FinalGate did not PASS','Get-FileHash -LiteralPath $archivePath -Algorithm SHA256','Window Guard evidence: PASS','Assert-FinalEvidence','Real formal execution requires -ExpectedCommit','[switch]$ValidateOnly','[switch]$NativeDevelopment','Invoke-NativeMigrationEntry.ps1','Refusing automatic checkout of main.')) { Has $fixed $token }
$nativeSource=Read-Source (Join-Path $tools 'Run_Thesis_B0_P_Native.ps1')
foreach($marker in @("'PrepareOnly'","'CheckPrepared'","'RunAll'","--verify-development-host","--check-development-ready","Test-NativePreparationContracts.ps1")){Has $nativeSource $marker}
Lacks $nativeSource 'Resolve-LegacyPython'
$prepSource=Read-Source (Join-Path $tools 'Test-NativePreparationContracts.ps1')
Has $prepSource '--source-contract-tests'
Has $prepSource '--self-test'
Lacks $prepSource 'Get-PythonCommand'
foreach ($token in @('Invoke-FormalStage -Stage "Smoke"','[ScriptBlock]::Create','$DriverScript','$FullDriverSource','ExecutionPolicy','Activate High Performance power scheme')) { Lacks $fixed $token }
Require ($fixed -cnotmatch 'powerPlan\s+-notmatch\s+.*High performance') 'Localized power name check'
Require ($fixed -cmatch 'ExpectedCommit.*40-character') 'Commit validation missing'
$last = -1
foreach ($stage in @('Prepare','Asset','Pilot','Quality','Performance','Determinism','Soak','Report','VerifyBranches','FinalGate','Archive')) {
    $token = 'Invoke-FormalStage -Stage "'+$stage+'"'
    Require ([regex]::Matches($fixed,[regex]::Escape($token)).Count -eq 1) ('Stage multiplicity: '+$stage)
    $position = $fixed.IndexOf($token,[StringComparison]::Ordinal)
    Require ($position -gt $last) ('Stage order: '+$stage)
    $last = $position
}
foreach ($n in @(0,10,46,82,86,90)) { Has $fixed ("Assert-WindowGuardCount -ExpectedCount "+$n) }
$v = $fixed.IndexOf('if ($ValidateOnly) {')
$h = $fixed.IndexOf(('Assert-FormalHost'+[char]10),$v)
Require ($v -ge 0 -and $h -gt $v) 'ValidateOnly order'
$block = $fixed.Substring($v,$h-$v)
Has $block '-ValidateTransformOnly'
Has $block 'Formal 70.32 parser/runtime validation: PASS'
$oneStep=$fixed.IndexOf('if ($PrepareOnly -and -not $QualificationBoundaryOnly) {')
$storage=$fixed.IndexOf('Assert-FormalStorageCapacity',$oneStep)
Require ($oneStep -ge 0 -and $storage -gt $oneStep) 'Single-command preparation must record qualification before storage'
Has ($fixed.Substring($oneStep,$storage-$oneStep)) 'Save-OrVerifyQualificationBoundary -Identity $boundary -Path $checkpointPath -Create'
foreach ($token in @('$raw = @(& $exe "--query-gpu=$Query" "--format=csv,noheader,nounits" 2>&1)','$code = $LASTEXITCODE','[switch]$PrepareOnly','[switch]$ResumePrepared','Invoke-FormalStage -Stage "Qualification"','READY_FOR_FORMAL','Prepare,Asset','qualificationSha256','medianLimitPercent = 5; peakLimitPercent = 20','formalEvidence = $false')) { Has $fixed $token }
Require ($fixed -cnotmatch 'nvidiaSmi\.Source[^\n]*Select-Object -First') 'Unsafe NVIDIA executable extraction'
$b = $fixed.IndexOf('if ($PrepareOnly) {')
$p = $fixed.IndexOf('Invoke-FormalStage -Stage "Pilot"',$b)
Require ($b -ge 0 -and $p -gt $b) 'Preparation boundary'
Has ($fixed.Substring($b,$p-$b)) 'return'
Has $fixed ('Assert-IdleMeasurementHost -Label "qualification"'+[char]10+'Invoke-FormalStage -Stage "Qualification"')
Has $fixed ('Assert-IdleMeasurementHost -Label "formal"'+[char]10+'Invoke-FormalStage -Stage "Pilot"')
foreach ($token in @('[switch]$QualificationOnly','[switch]$FinalizePreparation','qualification_complete.json','QUALIFICATION_COMPLETE','-QualificationBoundaryOnly:$QualificationOnly','Previously completed qualification is damaged')) { Has $fixed $token }
$boundaryStart=$fixed.IndexOf('if ($QualificationBoundaryOnly) {')
$storageStart=$fixed.IndexOf('Assert-FormalStorageCapacity',$boundaryStart)
Require ($boundaryStart -ge 0 -and $storageStart -gt $boundaryStart) 'Qualification must stop before storage/readiness'
Has ($fixed.Substring($boundaryStart,$storageStart-$boundaryStart)) 'return'
Has $fixed ('if ($FinalizePreparation) {'+[char]10+'    # Revalidate existing qualification; never run Prepare, Asset, Qualification or Pilot here.'+[char]10+'    Assert-PreparedReadiness'+[char]10+'    return')
# Synthetic metadata only; real signature and OS checks remain mandatory.
. (Join-Path $tools 'FormalApprovedArtifacts.ps1')
$mockCommit='a'*40;$mockTree='b'*40;$mockSigner='c'*40
$mock=[pscustomobject]@{schema='hairsystem-approved-artifacts-v2';executableTopology='single-image-v1';commit=$mockCommit;sourceTreeSha=$mockTree;formalRevision='70.32';configuration='Release';platform='x64';signerThumbprint=$mockSigner;formalBuild=$true;step0ProfileEnabled=$false;buildLogSha256=('d'*64);approvalReference='SYNTHETIC_NOT_APPROVED'}
Assert-ApprovedArtifactMetadata -Manifest $mock -Commit $mockCommit -Tree $mockTree -Revision '70.32' -Signer $mockSigner
foreach ($field in @('schema','executableTopology','commit','sourceTreeSha','formalRevision','configuration','platform','signerThumbprint','buildLogSha256','approvalReference','formalBuild','step0ProfileEnabled')) {
    $old=$mock.$field
    if ($field -in @('formalBuild','step0ProfileEnabled')) { $mock.$field=-not $old } else { $mock.$field='invalid'; if ($field -eq 'approvalReference') {$mock.$field=''} }
    $rejected=$false
    try { Assert-ApprovedArtifactMetadata -Manifest $mock -Commit $mockCommit -Tree $mockTree -Revision '70.32' -Signer $mockSigner } catch { $rejected=$true }
    $mock.$field=$old
    Require $rejected "Approved metadata mismatch accepted: $field"
}
$producer=Read-Source (Join-Path $root 'tools\signing\New-FormalSignedRelease.ps1')
$producerTokens=$null;$producerErrors=$null
$null=[System.Management.Automation.Language.Parser]::ParseInput($producer,[ref]$producerTokens,[ref]$producerErrors)
Require (@($producerErrors).Count -eq 0) 'Release producer parse failure'
foreach ($token in @('CertificateStore','ExternalSignTool','/dlib','/dmdf','/tr','/td','/p:HairGpuFormalBuild=true','/p:HairGpuStep0ProfileEnabled=false','/p:BuildProjectReferences=false','/p:HairGpuFormalSelfTest=false','Get-FormalApprovedArtifacts','SIGNED_RELEASE_READY_FOR_OWNER_REVIEW','single-image-v1')) { Has $producer $token }
foreach ($token in @('New-SelfSignedCertificate','Import-Certificate','Set-ExecutionPolicy','--self-test','--native-self-test','--shader-self-test','/S SCHEME_MIN')) { Lacks $producer $token }
$admissionDiagnostic=Read-Source (Join-Path $tools 'Test-ExecutableAdmission.ps1')
$diagnosticTokens=$null;$diagnosticErrors=$null
$null=[System.Management.Automation.Language.Parser]::ParseInput($admissionDiagnostic,[ref]$diagnosticTokens,[ref]$diagnosticErrors)
Require (@($diagnosticErrors).Count -eq 0) 'Independent executable diagnostic parser failure'
foreach($token in @('HistoricalSessionDirectory','21e206250d902912fc429c0c024dcc992f522466','10.0.26200','formalEvidence=$false','sourceIdentityVerified=$false','/t:Build','/p:BuildProjectReferences=false','--native-self-test','--self-test','OS_EXECUTION_BLOCKED')){Has $admissionDiagnostic $token}
foreach($token in @('/t:Rebuild','Set-ExecutionPolicy','New-SelfSignedCertificate','Unblock-File','-ResumePrepared')){Lacks $admissionDiagnostic $token}
$packaging=Read-Source (Join-Path $root 'tests\final_stage\Test-WindowsExecutablePackaging.ps1')
Has $packaging "[ValidateSet('Both','Viewer','Experiment','IntegratedViewer')]"
Has $packaging '$names=@(''HairSystem'')'
Has $packaging 'unexpected PE subsystem'
$integratedCheck=Read-Source (Join-Path $tools 'Test-IntegratedExperimentHost.ps1')
Has $integratedCheck '-Target IntegratedViewer'
Has $integratedCheck 'INTEGRATED_PACKAGING_VALIDATED'
Has $integratedCheck '[switch]$PackagingOnly'
$historicalAdmission=Read-Source (Join-Path $tools 'Read-HistoricalAdmissionEvidence.ps1')
$historyTokens=$null;$historyErrors=$null
$null=[System.Management.Automation.Language.Parser]::ParseInput($historicalAdmission,[ref]$historyTokens,[ref]$historyErrors)
Require (@($historyErrors).Count -eq 0) 'Historical admission evidence parser failure'
foreach($token in @('OpenRead','ExpectedArchiveSha256','RECORDED_IDENTITIES_CONSISTENT','signingEvidenceSha256','currentPolicyApprovalCertified=$false')){Has $historicalAdmission $token}
foreach($token in @('ExtractToDirectory','Expand-Archive','Set-ExecutionPolicy','Import-Certificate')){Lacks $historicalAdmission $token}
Has $admissionDiagnostic 'HistoricalArchive'
Has $admissionDiagnostic 'historicalSignerComparison'
$buildResolver=Read-Source (Join-Path $tools 'Resolve-HairSystemMSBuild.ps1')
$buildReceipt=Read-Source (Join-Path $tools 'Read-HairSystemBuildReceipt.ps1')
foreach($sourceText in @($buildResolver,$buildReceipt)){
    $buildTokens=$null;$buildErrors=$null
    $null=[System.Management.Automation.Language.Parser]::ParseInput($sourceText,[ref]$buildTokens,[ref]$buildErrors)
    Require (@($buildErrors).Count -eq 0) 'Build comparison helper parser failure'
}
foreach($token in @('Resolve-HairSystemMSBuild','-CommandType Application','Microsoft.VisualStudio.Component.VC.Tools.x86.x64')){Has $buildResolver $token}
foreach($token in @('Read-HairSystemBuildReceipt','BUILD_OUTPUT_HASH_MATCH','BYTES_CHANGED_SINCE_BUILD','sourceIdentityVerified=$false','executionPermissionVerified=$false')){Has $buildReceipt $token}
foreach($token in @('KnownWorkingExecutable','KnownWorkingSha256','IDENTICAL_BYTES','DIFFERENT_BYTES','Read-HairSystemBuildReceipt','Resolve-HairSystemMSBuild')){Has $admissionDiagnostic $token}
$buildTargets=[xml](Read-Source (Join-Path $root 'Directory.Build.targets'))
$receiptNode=$buildTargets.SelectSingleNode("//*[local-name()='Target' and @Name='HairGpuRecordBuildOutput']")
Require ($null -ne $receiptNode) 'Build output receipt target missing'
Require ($null -ne $receiptNode.SelectSingleNode("*[local-name()='GetFileHash' and @Algorithm='SHA256']")) 'Build output SHA-256 task missing'
Require ($null -eq $receiptNode.SelectSingleNode(".//*[local-name()='Exec']")) 'Build receipt must not launch a process'
$offline=Read-Source (Join-Path $tools 'Review-HistoricalFormalResults.ps1')
$reviewTokens=$null;$reviewErrors=$null
$null=[System.Management.Automation.Language.Parser]::ParseInput($offline,[ref]$reviewTokens,[ref]$reviewErrors)
Require (@($reviewErrors).Count -eq 0) 'Historical review parser failure'
foreach ($token in @('HISTORICAL_INVENTORY_ONLY','rawTelemetryVerified=$false','formalGateReexecuted=$false','Paired input hash mismatch','currentCommitMatch')) { Has $offline $token }
foreach ($token in @('Invoke-HairSystemNativeProcess','Build-NativeExperimentForTests','Start-Process','Set-ExecutionPolicy')) { Lacks $offline $token }
Has $offline '[switch]$RecalculatePerformanceCsv'
Has $offline 'RAW_CSV_RECALCULATION_ONLY'
Has $offline 'Non-contiguous performance source frames.'
Has $fixed '[switch]$ScreeningOnly'
Has $fixed '[switch]$ScreeningFollowup'
Has $fixed "Invoke-FormalStage -Stage 'ScreeningPair'"
Has $fixed "Invoke-FormalStage -Stage 'ScreeningThree'"
$legacy=Read-Source (Join-Path $tools 'Run_Thesis_B0_P_Formal.ps1')
Has $legacy '-Scenarios "S14" -SeedList "1" -RepeatCount 1'
Has $legacy '-Scenarios "S01,S11,S14" -SeedList "1" -RepeatCount 1'
foreach ($entry in @($legacy,$fixed)) { Has $entry "'LocalResearch'" }
Has $legacy 'ordinary native execution admission for all artifact modes.'
Has $legacy '-NoBuild -ExpectedSha256 $admitted.sha256'
Has $legacy '-AfterPreparationTests -ExpectedSha256 $admitted.sha256'
Has $prepSource 'Native image changed during preparation tests.'
$nativeOnly=Read-Source (Join-Path $tools 'Test-NativeOnlyContracts.ps1')
Has $nativeOnly 'if(-not $AfterPreparationTests)'
Has $nativeOnly 'Pinned preparation identity required.'
Has $legacy 'Approved Viewer changed before execution probes.'
Has $legacy 'Source identity changed during preparation.'
Has $legacy "'-SignOnly','-FirstPartyExecutable','HairSystem.exe'"
Has $legacy 'single-image-v1'
Has $legacy '--experiment-image-info'
Has $legacy 'hashRecordedAfterExecutionProbe = $true'
Has $legacy 'LocalResearch requires a fresh unsigned Viewer.'
Has $fixed 'Cannot change artifact mode for a prepared session.'
$runtimeSource=Read-Source (Join-Path $tools 'native\RuntimeCase.cpp')
$gateSource=Read-Source (Join-Path $tools 'native\FormalFinalGate.cpp')
Has $runtimeSource 'if(!localResearch)'
Has $runtimeSource 'applicationControlExecutionProbe'
Has $gateSource 'E_LOCAL_RESEARCH_EVIDENCE'
Has $gateSource 'E_LOCAL_RESEARCH_SIGNER'
foreach ($marker in @('prepareNativeSha256','prepareNativeSignerThumbprint','Get-FormalNativeIdentity','prepareBuildLogSha256','-Repo $Repo -Rebuild','Viewer changed during post-sign execution probes.')) { Has $legacy $marker }
$buildStart=$legacy.IndexOf('function Build-FormalRelease {')
$buildEnd=$legacy.IndexOf('function Assert-FrozenInputs {',$buildStart)
Require ($buildStart -ge 0 -and $buildEnd -gt $buildStart) 'Formal build ownership missing'
$assetBuild=$legacy.Substring($buildStart,$buildEnd-$buildStart)
Lacks $assetBuild 'HairSystem.sln'
Lacks $assetBuild 'HairSystemExperiment.vcxproj'
Lacks $assetBuild 'Sign native formal tool'
Has $assetBuild '-ExpectedSha256 $preparedNative.sha256'
Has $assetBuild '$nativeFinal.sha256'
Has $assetBuild 'Prepare build log changed.'
Has $assetBuild 'Single image role hash mismatch.'
Lacks $assetBuild '/t:Rebuild'
Lacks $assetBuild '-SignOnly'
Has $legacy 'SIGNING_MATERIAL_READY (execution permission not certified)'
$prepareStart=$legacy.IndexOf('switch ($Stage) {')
$prepareCheck=$legacy.IndexOf('Session already exists. Refusing overwrite:',$prepareStart)
$prepareBuild=$legacy.IndexOf('Invoke-StaticContractChecks -PreparedNative',$prepareStart)
Require ($prepareStart -ge 0 -and $prepareCheck -gt $prepareStart -and $prepareBuild -gt $prepareCheck) 'Duplicate session must fail before native build'
Has $fixed " -Label 'Native qualification evidence verification' -TimeoutSeconds 900"
Has $fixed 'Pinned native executable changed during qualification verification.'
$project=[xml](Read-Source (Join-Path $root 'HairSystem.vcxproj'))
$reference=$project.SelectSingleNode("//*[local-name()='ProjectReference' and @Include='HairSystemExperiment.vcxproj']")
Require ($null -eq $reference) 'Retired native project reference remains'
Require (-not (Test-Path -LiteralPath (Join-Path $root 'HairSystemExperiment.vcxproj'))) 'Retired project remains'
Has $legacy 'Historical split-image sessions cannot be resumed'
Has $fixed 'Single-image session identity required'
Has $runtimeSource 'eq(identity,"nativeFormalToolSha256",field(identity,"viewerSha256"))'
Has $gateSource 'E_SINGLE_IMAGE_ROLE_HASH'
Has $gateSource 'E_SINGLE_IMAGE_SIGNING_HASH'
foreach ($token in @('Enable-HairSystemCrashDumpCapture','Restore-HairSystemCrashDumpCapture','New-ItemProperty','Remove-ItemProperty','/S SCHEME_MIN')) { Lacks $legacy $token }
Lacks $fixed 'Activate High Performance power scheme'
Has $fixed 'High Performance GUID mismatch.'
$temp = Join-Path ([IO.Path]::GetTempPath()) ('hair process '+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($temp)
try {
    $tokens=$null;$errors=$null
    $ast=[System.Management.Automation.Language.Parser]::ParseInput($legacy,[ref]$tokens,[ref]$errors)
    Require (@($errors).Count -eq 0) 'Base runner parse failure'
    $writer=$ast.Find({param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Write-JsonFile'},$true)
    Require ($null -ne $writer) 'JSON writer missing'
    . ([scriptblock]::Create($writer.Extent.Text))
    $jsonPath=Join-Path $temp 'atomic.json'
    Write-JsonFile -Value @{status='FIRST'} -Path $jsonPath
    Write-JsonFile -Value @{status='SECOND'} -Path $jsonPath
    Require (((Get-Content -LiteralPath $jsonPath -Raw | ConvertFrom-Json).status) -eq 'SECOND') 'Atomic JSON replacement failed'
    $tokens=$null;$errors=$null
    $fixedAst=[System.Management.Automation.Language.Parser]::ParseInput($fixed,[ref]$tokens,[ref]$errors)
    Require (@($errors).Count -eq 0) 'FIXED runner parse failure'
    $checkpointFn=$fixedAst.Find({param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -eq 'Save-OrVerifyQualificationBoundary'},$true)
    Require ($null -ne $checkpointFn) 'Qualification checkpoint function missing'
    . ([scriptblock]::Create($checkpointFn.Extent.Text))
    $checkpointPath=Join-Path $temp 'synthetic_qualification_complete.json'
    $identity=[ordered]@{schema='hairsystem-qualification-complete-v1';status='QUALIFICATION_COMPLETE';formalEvidence=$false;formalRunCountAtQualification=0;commit=('a'*40);sessionId='synthetic';sessionSha256=('b'*64);nativeSha256=('c'*64);qualificationSha256=('d'*64);qualificationGuardCount=32}
    $rejected=$false
    try { Save-OrVerifyQualificationBoundary -Identity $identity -Path $checkpointPath } catch { $rejected=$true }
    Require $rejected 'Missing qualification checkpoint was accepted'
    Save-OrVerifyQualificationBoundary -Identity $identity -Path $checkpointPath -Create
    $original=(Get-FileHash -LiteralPath $checkpointPath -Algorithm SHA256).Hash
    Save-OrVerifyQualificationBoundary -Identity $identity -Path $checkpointPath -Create
    foreach ($field in @('commit','nativeSha256','qualificationSha256','qualificationGuardCount','formalEvidence','sessionSha256')) {
        $old=$identity[$field];$identity[$field]='mismatch';$rejected=$false
        try { Save-OrVerifyQualificationBoundary -Identity $identity -Path $checkpointPath -Create } catch { $rejected=$true }
        $identity[$field]=$old
        Require $rejected "Qualification checkpoint accepted mismatch: $field"
    }
    Require ((Get-FileHash -LiteralPath $checkpointPath -Algorithm SHA256).Hash -ceq $original) 'Qualification checkpoint overwritten'
    Require (-not (Test-Path -LiteralPath (Join-Path $temp 'preparation_ready.json'))) 'Qualification checkpoint created readiness'
    $fixture = Join-Path $temp 'fake-nvidia.cmd'
    [IO.File]::WriteAllText($fixture,@'
@echo off
if "%HAIRGPU_TEST_GPU_MODE%"=="fail" (
 echo synthetic failure 1>&2
 exit /b 9
)
if "%HAIRGPU_TEST_GPU_MODE%"=="empty" exit /b 0
echo NVIDIA GeForce RTX 4070 Ti SUPER, 16376
echo second row, 1024
exit /b 0
'@,[Text.Encoding]::ASCII)
    $env:HAIRGPU_TEST_GPU_CMD = $fixture
    $queryScript = @'

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$tokens = $null
$errors = $null
# Match the actual 70.30 loader: explicit UTF-8, independent of the
# Windows ANSI code page (the legacy runner contains Japanese text).
$source = [IO.File]::ReadAllText($env:HAIRGPU_TEST_RUNNER, [Text.Encoding]::UTF8)
$ast = [System.Management.Automation.Language.Parser]::ParseInput(
    $source, [ref]$tokens, [ref]$errors)
if (@($errors).Count -ne 0) {
    throw ("Parser failed: " + (($errors | ForEach-Object { $_.Message }) -join ' | '))
}
$func = $ast.Find({
    param($node)
    $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
        $node.Name -eq 'Get-NvidiaQueryRows'
}, $true)
if ($null -eq $func) { throw 'Native query function missing' }
. ([scriptblock]::Create($func.Extent.Text))
function Get-Command {
    param([string]$Name)
    if ($Name -ne 'nvidia-smi.exe') { throw 'Unexpected command lookup' }
    [pscustomobject]@{ Source = $env:HAIRGPU_TEST_GPU_CMD }
}
function Start-Sleep { param([int]$Seconds) }
$env:HAIRGPU_TEST_GPU_MODE = 'ok'
$rows = @(Get-NvidiaQueryRows -Query 'name,memory.total')
if ($rows.Count -ne 2 -or $rows[0] -ne 'NVIDIA GeForce RTX 4070 Ti SUPER, 16376') {
    throw 'Native output was not completely drained'
}
foreach ($mode in @('fail','empty')) {
    $env:HAIRGPU_TEST_GPU_MODE = $mode
    $caught = $false
    try { $null = @(Get-NvidiaQueryRows -Query 'name,memory.total') }
    catch {
        if ($_.Exception.Message -notmatch 'query failed after 3 attempts') { throw }
        if ($mode -eq 'fail' -and $_.Exception.Message -notmatch 'ExitCode=9') { throw }
        $caught = $true
    }
    if (-not $caught) { throw "Invalid native result accepted: $mode" }
}
Write-Output 'NATIVE_QUERY_TEST_PASS'

'@
    foreach ($name in @('Run_Thesis_B0_P_Formal_7032_FIXED.ps1','Run_Thesis_B0_P_Formal.ps1')) {
        $env:HAIRGPU_TEST_RUNNER = Join-Path $tools $name
        & ([scriptblock]::Create($queryScript))
    }
    $env:HAIRGPU_TEST_NATIVE_HELPER = Join-Path $tools 'Invoke-HairSystemNativeProcess.ps1'
    $env:HAIRGPU_TEST_NATIVE_EXE = $NativeExe
    $env:HAIRGPU_TEST_NATIVE_ROOT = Join-Path $temp 'evidence'
    $processScript = @'

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. $env:HAIRGPU_TEST_NATIVE_HELPER
foreach ($mode in @('ok','fail','timeout','missing')) {
    $exe = $env:HAIRGPU_TEST_NATIVE_EXE
    $timeout = 10
    if ($mode -eq 'timeout') { $timeout = 1 }
    if ($mode -eq 'missing') { $exe = 'missing-hairgpu-native-fixture.exe' }
    $caught = $false
    try {
        $r = Invoke-HairSystemNativeProcess -FilePath $exe -Label $mode -EvidenceRoot $env:HAIRGPU_TEST_NATIVE_ROOT -TimeoutSeconds $timeout -Arguments @(
            '--test-child-process', $mode, 'space here', 'quote"here', 'ends\', '')
        if ($r.exitCode -ne 0) { throw 'wrong success result' }
    }
    catch {
        if ($mode -eq 'ok') { throw }
        $caught = $true
        if ($mode -eq 'fail' -and $_.Exception.Message -notmatch 'ExitCode=9') { throw }
    }
    if ($mode -ne 'ok' -and -not $caught) { throw "Invalid success: $mode" }
}

'@
    & ([scriptblock]::Create($processScript))
    $records = @{}
    foreach ($file in Get-ChildItem -LiteralPath $env:HAIRGPU_TEST_NATIVE_ROOT -Filter process.json -Recurse) {
        $record = (Read-Source $file.FullName) | ConvertFrom-Json
        $records[$record.label] = $record
    }
    Require ($records.Count -eq 4) 'Native process evidence count'
    foreach ($mode in @('ok','fail')) {
        $item = $records[$mode]
        $expectedCode = if ($mode -eq 'ok') { 0 } else { 9 }
        $expectedStatus = if ($mode -eq 'ok') { 'PASS' } else { 'FAIL' }
        Require ($item.status -eq $expectedStatus -and $item.exitCode -eq $expectedCode) 'Native process result'
        $argsRead = ConvertFrom-Json (Read-Source $item.stdout)
        $expected = @('space here','quote"here','ends\','')
        Require ($argsRead.Count -eq 4) 'Native argument count'
        for ($i=0;$i -lt 4;$i++) { Require ($argsRead[$i] -ceq $expected[$i]) "Native argument mismatch $i" }
        Require ((Read-Source $item.stderr) -ceq 'warning on stderr') 'Native stderr bytes'
    }
    Require ($records.timeout.timedOut -and $records.timeout.status -eq 'FAIL') 'Timeout accepted'
    Require ($records.missing.status -eq 'FAIL' -and $null -eq $records.missing.exitCode) 'Missing executable accepted'
    # Synthetic nested failure verifies metadata propagation, not OS permission.
    . (Join-Path $tools 'Invoke-HairSystemNativeProcess.ps1')
    $nestedRoot=Join-Path $temp 'nested_diagnostic'
    $child=Join-Path $temp 'synthetic_denial.ps1'
    [IO.File]::WriteAllText($child,@'
[Console]::Error.WriteLine('HAIRSYSTEM_POLICY_DENIAL {"kind":"EXECUTION_POLICY_BLOCKED","nativeErrorCode":4551,"executable":"synthetic.exe","evidence":"synthetic.json","policyIds":["synthetic-policy"]}')
exit 1
'@,[Text.Encoding]::ASCII)
    $caught=$false
    try {
        $null=Invoke-HairSystemNativeProcess -FilePath (Join-Path $PSHOME 'powershell.exe') -Arguments @('-NoProfile','-NonInteractive','-File',$child) -Label 'Synthetic nested denial' -EvidenceRoot $nestedRoot -TimeoutSeconds 30
    } catch {
        $caught=$true
        Require ($_.Exception.Message -match 'RootNativeErrorCode=4551') 'Nested denial not propagated'
    }
    Require $caught 'Synthetic failed process accepted'
    $nestedFile=Get-ChildItem -LiteralPath $nestedRoot -Filter process.json -Recurse
    $nestedRecord=(Read-Source $nestedFile.FullName)|ConvertFrom-Json
    Require ($nestedRecord.status -eq 'FAIL' -and $nestedRecord.exitCode -eq 1 -and $nestedRecord.rootNativeErrorCode -eq 4551 -and $nestedRecord.rootBlockedExecutable -eq 'synthetic.exe') 'Nested failure evidence mismatch'
    Write-Host 'FORMAL_ORCHESTRATOR_7032_CONTRACT: PASS'
} finally {
    Remove-Item -LiteralPath $temp -Recurse -Force
}

# Trust checks must remain before the build; the fixture tests are read-only.
$policyBase=Read-Source (Join-Path $tools 'Run_Thesis_B0_P_Formal.ps1')
Has $fixed 'Get-HairSystemFormalPolicyAssessment'
Has $policyBase 'Assert-HairSystemFormalPolicyAssessment'
Has $policyBase '($cert.Subject -eq $cert.Issuer)'
Has $buildReceipt 'SIGNING_OBSERVATION_MATCH'
Has $buildReceipt 'INVALID_OR_STALE'
