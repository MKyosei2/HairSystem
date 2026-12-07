# Run only by an authorized release owner in a permitted signing environment.
# This produces signed Release artifacts, not a Windows execution-policy approval.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Repo,
    [Parameter(Mandatory=$true)][string]$ExpectedCommit,
    [Parameter(Mandatory=$true)][string]$EvidenceDirectory,
    [Parameter(Mandatory=$true)][ValidateSet('CertificateStore','ExternalSignTool','SignPathPrepare','SignPathFinalize')][string]$SigningMode,
    [string]$SigningThumbprint,
    [ValidateSet('CurrentUser','LocalMachine')][string]$SigningStoreScope='CurrentUser',
    [string]$SigningProviderDll,
    [string]$SigningMetadata,
    [string]$TimestampServer,
    [string]$ApprovalReference,
    [string]$SignedExecutable
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
if ($PSVersionTable.PSEdition -ne 'Desktop' -or $PSVersionTable.PSVersion.Major -ne 5 -or $PSVersionTable.PSVersion.Minor -ne 1 -or -not [Environment]::Is64BitProcess) { throw 'Use x64 Windows PowerShell 5.1.' }
if ($ExpectedCommit -notmatch '^[0-9a-fA-F]{40}$') { throw 'Exact commit required.' }
$isSignPath=$SigningMode -in @('SignPathPrepare','SignPathFinalize')
if ($isSignPath) {
    if ($SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$' -or $SigningProviderDll -or $SigningMetadata -or $TimestampServer) { throw 'SignPath requires the independently confirmed publisher thumbprint and no local signing provider.' }
    if ($SigningMode -eq 'SignPathFinalize' -and (-not $SignedExecutable -or $ApprovalReference -notmatch '^signpath:[A-Za-z0-9_-]{1,128}$')) { throw 'Completed signing request ID and returned executable required.' }
    if ($SigningMode -eq 'SignPathPrepare' -and ($SignedExecutable -or $ApprovalReference)) { throw 'SignPathPrepare creates unsigned input only.' }
} elseif ([string]::IsNullOrWhiteSpace($ApprovalReference) -or $SignedExecutable) { throw 'Genuine release authorization reference required; returned image is SignPath-only.' }
$timestampUri=$null
if (-not $isSignPath -and (-not [Uri]::TryCreate($TimestampServer,[UriKind]::Absolute,[ref]$timestampUri) -or $timestampUri.Scheme -notin @('http','https'))) { throw 'Specify the signing provider RFC3161 timestamp endpoint.' }
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath.TrimEnd('\')
$EvidenceDirectory=[IO.Path]::GetFullPath($EvidenceDirectory)
if ($EvidenceDirectory.StartsWith($Repo+'\',[StringComparison]::OrdinalIgnoreCase) -or $EvidenceDirectory -ieq $Repo) { throw 'Release evidence must be outside the source worktree.' }
if ($SigningMode -eq 'SignPathFinalize') {
    if (-not [IO.Directory]::Exists($EvidenceDirectory) -or (Test-Path -LiteralPath (Join-Path $EvidenceDirectory 'approved_artifacts.json')) -or (Test-Path -LiteralPath (Join-Path $EvidenceDirectory 'release_candidate'))) { throw 'Finalize requires an existing unsigned preparation, without a finalized release.' }
} elseif (Test-Path -LiteralPath $EvidenceDirectory) { throw 'Use a new release evidence directory; never overwrite an existing release.' }
. (Join-Path $Repo 'tools\final_stage\Invoke-HairSystemNativeProcess.ps1')
. (Join-Path $Repo 'tools\final_stage\FormalApprovedArtifacts.ps1')
. (Join-Path $Repo 'tools\final_stage\Read-HairSystemBuildReceipt.ps1')
. (Join-Path $Repo 'tools\final_stage\Resolve-HairSystemMSBuild.ps1')
function Get-ReleaseGitText {
    param([string[]]$Arguments)
    $result=@(& git.exe -C $Repo @Arguments)
    if ($LASTEXITCODE -ne 0) { throw "Git failed: $($Arguments -join ' ')" }
    return ($result -join "`n").Trim()
}
function Assert-ReleaseSource {
    if ((Get-ReleaseGitText @('branch','--show-current')) -cne 'main' -or
        (Get-ReleaseGitText @('rev-parse','HEAD')) -ine $ExpectedCommit -or
        (Get-ReleaseGitText @('rev-parse','origin/main')) -ine $ExpectedCommit -or
        (Get-ReleaseGitText @('status','--porcelain=v1','--untracked-files=all'))) {
        throw 'Release requires clean main at the exact current origin/main commit.'
    }
}
function Find-ReleaseTool {
    param([string]$Name)
    $direct=Get-Command $Name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($null -ne $direct) { return [string]$direct.Source }
    if ($Name -eq 'msbuild.exe') { return (Resolve-HairSystemMSBuild) } else {
        $sdk=Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
        if ([IO.Directory]::Exists($sdk)) {
            $tool=Get-ChildItem -LiteralPath $sdk -Recurse -File -Filter signtool.exe -ErrorAction SilentlyContinue | Where-Object {$_.FullName -match '\\x64\\signtool\.exe$'} | Sort-Object FullName -Descending | Select-Object -First 1
            if ($null -ne $tool) { return $tool.FullName }
        }
    }
    throw "Required build/signing tool unavailable: $Name"
}
function Get-ReleaseInventory {
    param([string]$Root)
    $rootPath=[IO.Path]::GetFullPath($Root).TrimEnd('\')
    foreach ($folder in @('bin\Release\HairSystem')) {
        $pending=New-Object 'System.Collections.Generic.Queue[string]'
        $directory=Join-Path $rootPath $folder
        $cursor=Get-Item -LiteralPath $directory -Force -ErrorAction Stop
        while ($null -ne $cursor) {
            if ($cursor.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point in release path: $($cursor.FullName)" }
            if ($cursor.FullName -ieq $rootPath) { break }
            $cursor=$cursor.Parent
        }
        $pending.Enqueue($directory)
        while ($pending.Count) {
            foreach ($item in @(Get-ChildItem -LiteralPath ($pending.Dequeue()) -Force -ErrorAction Stop)) {
                if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point in release: $($item.FullName)" }
                if ($item.PSIsContainer) { $pending.Enqueue($item.FullName); continue }
                if ($item.Extension -notin @('.exe','.dll','.cso','.hlsl')) { continue }
                [pscustomobject]@{path=$item.FullName.Substring($rootPath.Length+1).Replace('\','/');sha256=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
            }
        }
    }
}
Assert-ReleaseSource
$tree=Get-ReleaseGitText @('rev-parse','HEAD^{tree}')
$signtool=$null
if ($SigningMode -ne 'SignPathPrepare') { $signtool=Find-ReleaseTool 'signtool.exe' }
$signArgs=@('sign','/fd','SHA256','/tr',$TimestampServer,'/td','SHA256')
if ($SigningMode -eq 'CertificateStore') {
    if ($SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$' -or $SigningProviderDll -or $SigningMetadata) { throw 'Specify the exact authorized store certificate, not provider metadata.' }
    $cert=Get-Item -LiteralPath "Cert:\$SigningStoreScope\My\$SigningThumbprint" -ErrorAction Stop
    if (-not $cert.HasPrivateKey -or (Get-Date) -lt $cert.NotBefore -or (Get-Date) -gt $cert.NotAfter -or $cert.Subject -eq $cert.Issuer) { throw 'An existing valid non-self-issued release code-signing certificate is required.' }
    $signArgs+=@('/sha1',$SigningThumbprint,'/s','My')
    if ($SigningStoreScope -eq 'LocalMachine') { $signArgs+='/sm' }
} elseif ($SigningMode -eq 'ExternalSignTool') {
    if ($SigningThumbprint -or -not $SigningProviderDll -or -not $SigningMetadata) { throw 'Specify the installed authorized SignTool provider DLL and provider metadata, not a local thumbprint.' }
    $dll=(Resolve-Path -LiteralPath $SigningProviderDll -ErrorAction Stop).ProviderPath
    $metadata=(Resolve-Path -LiteralPath $SigningMetadata -ErrorAction Stop).ProviderPath
    if ((Get-AuthenticodeSignature -LiteralPath $dll).Status -ne 'Valid') { throw 'Signing provider DLL must have a valid publisher signature.' }
    $signArgs+=@('/dlib',$dll,'/dmdf',$metadata)
}
$processRoot=Join-Path $EvidenceDirectory 'process_logs'
$buildLog=Join-Path $EvidenceDirectory 'formal_release_build.log'
$viewer=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
if ($SigningMode -ne 'SignPathFinalize') {
$msbuild=Resolve-HairSystemMSBuild
# Build in a fresh release checkout. Do not delete or overwrite prior binaries.
foreach ($folder in @('bin\Release\HairSystem')) {
    if (Test-Path -LiteralPath (Join-Path $Repo $folder)) { throw 'Use a fresh clean release checkout without previous Release outputs.' }
}
[void][IO.Directory]::CreateDirectory($EvidenceDirectory)
$common=@('/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64','/p:HairGpuFormalBuild=true','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalSelfTest=false','/fl')
[void](Invoke-HairSystemNativeProcess -FilePath $msbuild -Arguments (@((Join-Path $Repo 'HairSystem.vcxproj'))+$common+@("/p:SolutionDir=$Repo\",'/p:BuildProjectReferences=false',"/flp:logfile=$buildLog;verbosity=normal;encoding=UTF-8")) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label 'Authorized single-image release build' -TimeoutSeconds 1800)
Assert-ReleaseSource
# Inspect the exact standard image and deployed shaders without launching it.
& (Join-Path $Repo 'tests\final_stage\Test-WindowsExecutablePackaging.ps1') -Repo $Repo -Configuration Release -Target Both
# Only sign the single first-party EXE. Never re-sign third-party dependencies.
foreach ($exe in @($viewer)) {
    if ((Get-AuthenticodeSignature -LiteralPath $exe).Status -ne 'NotSigned') { throw "Unexpected pre-existing signature: $exe" }
}
$preHash=(Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash
$receiptHash=(Get-FileHash -LiteralPath ($viewer+'.build-info.txt') -Algorithm SHA256).Hash
if ($SigningMode -eq 'SignPathPrepare') {
    $inputRoot=Join-Path $EvidenceDirectory 'signpath_input'
    [void][IO.Directory]::CreateDirectory($inputRoot)
    Copy-Item -LiteralPath $viewer -Destination (Join-Path $inputRoot 'HairSystem.exe') -ErrorAction Stop
    if ((Get-FileHash -LiteralPath (Join-Path $inputRoot 'HairSystem.exe') -Algorithm SHA256).Hash -ine $preHash) { throw 'Unsigned upload copy mismatch.' }
    $prep=[ordered]@{schema='hairsystem-signpath-unsigned-v1';commit=$ExpectedCommit;tree=$tree;expectedSigner=$SigningThumbprint;unsignedSha256=$preHash;buildReceiptSha256=$receiptHash;buildLogSha256=(Get-FileHash -LiteralPath $buildLog -Algorithm SHA256).Hash;files=@(Get-ReleaseInventory -Root $Repo | Sort-Object path);formalEvidence=$false}
    [IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'signpath_unsigned.json'),($prep|ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
    Write-Host 'SIGNPATH_UNSIGNED_INPUT_READY (not signed, not OS approval)'
    return
}
[void](Invoke-HairSystemNativeProcess -FilePath $signtool -Arguments ($signArgs+@($viewer)) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label 'Authorized publisher signing' -TimeoutSeconds 900)
} else {
    $prep=Get-Content -LiteralPath (Join-Path $EvidenceDirectory 'signpath_unsigned.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $preHash=(Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash
    $receiptHash=(Get-FileHash -LiteralPath ($viewer+'.build-info.txt') -Algorithm SHA256).Hash
    if ($prep.schema -cne 'hairsystem-signpath-unsigned-v1' -or $prep.commit -ine $ExpectedCommit -or $prep.tree -ine $tree -or $prep.expectedSigner -ine $SigningThumbprint -or $prep.unsignedSha256 -ine $preHash -or $prep.buildReceiptSha256 -ine $receiptHash -or $prep.buildLogSha256 -ine (Get-FileHash -LiteralPath $buildLog -Algorithm SHA256).Hash -or $prep.formalEvidence -ne $false) { throw 'SignPath unsigned preparation provenance mismatch.' }
    $current=@(Get-ReleaseInventory -Root $Repo | Sort-Object path)
    if ($current.Count -ne @($prep.files).Count) { throw 'Unsigned runtime inventory count mismatch.' }
    for ($i=0;$i -lt $current.Count;$i++) {
        if ($current[$i].path -cne $prep.files[$i].path -or $current[$i].sha256 -ine $prep.files[$i].sha256) { throw 'Unsigned runtime inventory changed.' }
    }
    $returned=(Resolve-Path -LiteralPath $SignedExecutable -ErrorAction Stop).ProviderPath
    $expectedReturn=Join-Path $EvidenceDirectory 'signed_return\HairSystem.exe'
    if ($returned -ine $expectedReturn -or ((Get-Item -LiteralPath $returned -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -or ((Get-Item -LiteralPath (Split-Path -Parent $returned) -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected returned executable path.' }
    $returnedHash=(Get-FileHash -LiteralPath $returned -Algorithm SHA256).Hash
    $sig=Get-AuthenticodeSignature -LiteralPath $returned
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $null -eq $sig.TimeStamperCertificate -or $sig.SignerCertificate.Subject -eq $sig.SignerCertificate.Issuer -or $sig.SignerCertificate.Thumbprint -ine $SigningThumbprint) { throw 'SignPath return did not match the independently authorized publisher/timestamp.' }
    Assert-HairSystemSignedPeMatchesUnsigned -Unsigned $viewer -Signed $returned
    if ((Get-FileHash -LiteralPath $returned -Algorithm SHA256).Hash -ine $returnedHash -or (Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash -ine $preHash) { throw 'Signing input or return changed during verification.' }
    Copy-Item -LiteralPath $returned -Destination $viewer -Force -ErrorAction Stop
    if ((Get-FileHash -LiteralPath $viewer -Algorithm SHA256).Hash -ine $returnedHash) { throw 'Signed executable deployment mismatch.' }
}
$observedSigners=@()
foreach ($exe in @($viewer)) {
    [void](Invoke-HairSystemNativeProcess -FilePath $signtool -Arguments @('verify','/pa','/v',$exe) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label ('Verify '+[IO.Path]::GetFileName($exe)) -TimeoutSeconds 120)
    $sig=Get-AuthenticodeSignature -LiteralPath $exe
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $null -eq $sig.TimeStamperCertificate -or $sig.SignerCertificate.Subject -eq $sig.SignerCertificate.Issuer) { throw "Invalid release publisher signature or timestamp: $exe" }
    $observedSigners+=([string]$sig.SignerCertificate.Thumbprint).ToUpperInvariant()
}
$observation=Write-HairSystemSigningObservation -Executable $viewer -BeforeSha256 $preHash -BeforeSignatureStatus NotSigned -BuildReceiptSha256 $receiptHash
[IO.File]::WriteAllText((Join-Path $EvidenceDirectory 'formal_release_signing.json'),($observation|ConvertTo-Json -Depth 10),(New-Object Text.UTF8Encoding($false)))
$signer=$observedSigners[0]
if ($SigningMode -in @('CertificateStore','SignPathFinalize') -and $signer -ine $SigningThumbprint) { throw 'Unexpected release signing certificate.' }
Assert-ReleaseSource
$manifestPath=Join-Path $EvidenceDirectory 'approved_artifacts.json'
$inventory=@(Get-ReleaseInventory -Root $Repo | Sort-Object path)
$manifest=[ordered]@{
    schema='hairsystem-approved-artifacts-v2'
    executableTopology='single-image-v1'
    commit=$ExpectedCommit.ToLowerInvariant()
    sourceTreeSha=$tree.ToLowerInvariant()
    formalRevision='70.32'
    configuration='Release'
    platform='x64'
    formalBuild=$true
    step0ProfileEnabled=$false
    signerThumbprint=$signer
    signingProviderMode=$(if($SigningMode -eq 'SignPathFinalize'){'SignPath'}else{$SigningMode})
    publisherSubject=$observation.signer.subject
    publisherIssuer=$observation.signer.issuer
    timestampSignerThumbprint=$observation.timestampSigner.thumbprint
    unsignedExecutableSha256=$observation.beforeSha256
    approvalReference=$ApprovalReference
    buildLogSha256=(Get-FileHash -LiteralPath $buildLog -Algorithm SHA256).Hash.ToLowerInvariant()
    files=$inventory
}
if ($SigningMode -eq 'SignPathFinalize') {
    $manifest['signingRequestId']=$ApprovalReference.Substring(9)
    $manifest['signingInputVerification']='PE_PAYLOAD_UNCHANGED_V1'
    $manifest['unsignedPreparationSha256']=(Get-FileHash -LiteralPath (Join-Path $EvidenceDirectory 'signpath_unsigned.json') -Algorithm SHA256).Hash.ToLowerInvariant()
}
$draft=Join-Path $EvidenceDirectory 'manifest.pending.json'
[IO.File]::WriteAllText($draft,($manifest|ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
$manifestHash=(Get-FileHash -LiteralPath $draft -Algorithm SHA256).Hash.ToLowerInvariant()
$null=Get-FormalApprovedArtifacts -Repo $Repo -ManifestPath $draft -ManifestSha256 $manifestHash -Commit $ExpectedCommit -Tree $tree -Revision '70.32' -Signer $signer
[IO.File]::Move($draft,$manifestPath)
Write-Host 'SIGNED_RELEASE_READY_FOR_OWNER_REVIEW (not OS execution approval; not formal evidence)'
Write-Host "Manifest: $manifestPath"
Write-Host "Manifest SHA256: $manifestHash"
Write-Host "Signer: $signer"
Write-Host 'Release owner must independently review and communicate the digest and signer. Actual execution admission remains mandatory on the measurement host.'

if ($SigningMode -eq 'SignPathFinalize') {
    $package=Join-Path $EvidenceDirectory 'release_candidate'
    [void][IO.Directory]::CreateDirectory($package)
    foreach ($entry in $inventory) {
        $dest=Join-Path $package $entry.path
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $dest))
        Copy-Item -LiteralPath (Join-Path $Repo $entry.path) -Destination $dest
        if ((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -ine $entry.sha256) { throw 'Candidate copy mismatch.' }
    }
    foreach ($name in @('approved_artifacts.json','formal_release_build.log','formal_release_signing.json','signpath_unsigned.json')) {
        Copy-Item -LiteralPath (Join-Path $EvidenceDirectory $name) -Destination (Join-Path $package $name)
    }
    if ((Get-FileHash -LiteralPath (Join-Path $package 'approved_artifacts.json') -Algorithm SHA256).Hash -ine $manifestHash -or (Get-FileHash -LiteralPath (Join-Path $package 'formal_release_build.log') -Algorithm SHA256).Hash -ine $manifest.buildLogSha256 -or (Get-FileHash -LiteralPath (Join-Path $package 'signpath_unsigned.json') -Algorithm SHA256).Hash -ine $manifest.unsignedPreparationSha256) { throw 'Candidate provenance copy mismatch.' }
    $review=[ordered]@{status='CANDIDATE_REQUIRES_INDEPENDENT_OWNER_REVIEW';commit=$ExpectedCommit;manifestSha256=$manifestHash;signerThumbprint=$signer;signingRequestId=$manifest.signingRequestId;executionPermissionVerified=$false;formalEvidence=$false}
    [IO.File]::WriteAllText((Join-Path $package 'owner_review_candidate.json'),($review|ConvertTo-Json -Depth 5),(New-Object Text.UTF8Encoding($false)))
    Write-Host "SIGNPATH_RELEASE_CANDIDATE: $package"
}
