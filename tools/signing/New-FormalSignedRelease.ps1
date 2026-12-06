# Run only by an authorized release owner in a permitted signing environment.
# This produces signed Release artifacts, not a Windows execution-policy approval.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Repo,
    [Parameter(Mandatory=$true)][string]$ExpectedCommit,
    [Parameter(Mandatory=$true)][string]$EvidenceDirectory,
    [Parameter(Mandatory=$true)][ValidateSet('CertificateStore','ExternalSignTool')][string]$SigningMode,
    [string]$SigningThumbprint,
    [ValidateSet('CurrentUser','LocalMachine')][string]$SigningStoreScope='CurrentUser',
    [string]$SigningProviderDll,
    [string]$SigningMetadata,
    [Parameter(Mandatory=$true)][string]$TimestampServer,
    [Parameter(Mandatory=$true)][string]$ApprovalReference
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
if ($PSVersionTable.PSEdition -ne 'Desktop' -or $PSVersionTable.PSVersion.Major -ne 5 -or $PSVersionTable.PSVersion.Minor -ne 1 -or -not [Environment]::Is64BitProcess) { throw 'Use x64 Windows PowerShell 5.1.' }
if ($ExpectedCommit -notmatch '^[0-9a-fA-F]{40}$' -or [string]::IsNullOrWhiteSpace($ApprovalReference)) { throw 'Exact commit and genuine release authorization reference are required.' }
$timestampUri=$null
if (-not [Uri]::TryCreate($TimestampServer,[UriKind]::Absolute,[ref]$timestampUri) -or $timestampUri.Scheme -notin @('http','https')) { throw 'Specify the signing provider RFC3161 timestamp endpoint.' }
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath.TrimEnd('\')
$EvidenceDirectory=[IO.Path]::GetFullPath($EvidenceDirectory)
if ($EvidenceDirectory.StartsWith($Repo+'\',[StringComparison]::OrdinalIgnoreCase) -or $EvidenceDirectory -ieq $Repo) { throw 'Release evidence must be outside the source worktree.' }
if (Test-Path -LiteralPath $EvidenceDirectory) { throw 'Use a new release evidence directory; never overwrite an existing release.' }
. (Join-Path $Repo 'tools\final_stage\Invoke-HairSystemNativeProcess.ps1')
. (Join-Path $Repo 'tools\final_stage\FormalApprovedArtifacts.ps1')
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
    if ($Name -eq 'msbuild.exe') {
        $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        if ([IO.File]::Exists($vswhere)) {
            $paths=@(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\MSBuild.exe')
            if ($LASTEXITCODE -eq 0 -and $paths.Count -gt 0) { return ([string]$paths[0]).Trim() }
        }
    } else {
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
    foreach ($folder in @('bin\Release\HairSystem','bin\Release\HairSystemExperiment')) {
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
$msbuild=Find-ReleaseTool 'msbuild.exe'
$signtool=Find-ReleaseTool 'signtool.exe'
$signArgs=@('sign','/fd','SHA256','/tr',$TimestampServer,'/td','SHA256')
if ($SigningMode -eq 'CertificateStore') {
    if ($SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$' -or $SigningProviderDll -or $SigningMetadata) { throw 'Specify the exact authorized store certificate, not provider metadata.' }
    $cert=Get-Item -LiteralPath "Cert:\$SigningStoreScope\My\$SigningThumbprint" -ErrorAction Stop
    if (-not $cert.HasPrivateKey -or (Get-Date) -lt $cert.NotBefore -or (Get-Date) -gt $cert.NotAfter -or $cert.Subject -eq $cert.Issuer) { throw 'An existing valid non-self-issued release code-signing certificate is required.' }
    $signArgs+=@('/sha1',$SigningThumbprint,'/s','My')
    if ($SigningStoreScope -eq 'LocalMachine') { $signArgs+='/sm' }
} else {
    if ($SigningThumbprint -or -not $SigningProviderDll -or -not $SigningMetadata) { throw 'Specify the installed authorized SignTool provider DLL and provider metadata, not a local thumbprint.' }
    $dll=(Resolve-Path -LiteralPath $SigningProviderDll -ErrorAction Stop).ProviderPath
    $metadata=(Resolve-Path -LiteralPath $SigningMetadata -ErrorAction Stop).ProviderPath
    if ((Get-AuthenticodeSignature -LiteralPath $dll).Status -ne 'Valid') { throw 'Signing provider DLL must have a valid publisher signature.' }
    $signArgs+=@('/dlib',$dll,'/dmdf',$metadata)
}
# Build in a fresh release checkout. Do not delete or overwrite prior binaries.
foreach ($folder in @('bin\Release\HairSystem','bin\Release\HairSystemExperiment')) {
    if (Test-Path -LiteralPath (Join-Path $Repo $folder)) { throw 'Use a fresh clean release checkout without previous Release outputs.' }
}
[void][IO.Directory]::CreateDirectory($EvidenceDirectory)
$processRoot=Join-Path $EvidenceDirectory 'process_logs'
$nativeLog=Join-Path $EvidenceDirectory 'native_build.log'
$viewerLog=Join-Path $EvidenceDirectory 'viewer_build.log'
$buildLog=Join-Path $EvidenceDirectory 'formal_release_build.log'
$native=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
$viewer=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
$common=@('/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64','/p:HairGpuFormalBuild=true','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalSelfTest=false','/fl')
[void](Invoke-HairSystemNativeProcess -FilePath $msbuild -Arguments (@((Join-Path $Repo 'HairSystemExperiment.vcxproj'))+$common+@("/flp:logfile=$nativeLog;verbosity=normal;encoding=UTF-8")) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label 'Authorized release native build' -TimeoutSeconds 1800)
$nativeBefore=(Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash
[void](Invoke-HairSystemNativeProcess -FilePath $msbuild -Arguments (@((Join-Path $Repo 'HairSystem.vcxproj'))+$common+@("/p:SolutionDir=$Repo\",'/p:HairGpuReusePreparedExperiment=true','/p:BuildProjectReferences=false',"/flp:logfile=$viewerLog;verbosity=normal;encoding=UTF-8")) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label 'Authorized release Viewer build' -TimeoutSeconds 1800)
if ((Get-FileHash -LiteralPath $native -Algorithm SHA256).Hash -cne $nativeBefore) { throw 'Viewer build replaced the native image.' }
Assert-ReleaseSource
[IO.File]::WriteAllText($buildLog,([IO.File]::ReadAllText($nativeLog)+[Environment]::NewLine+[IO.File]::ReadAllText($viewerLog)),(New-Object Text.UTF8Encoding($false)))
# Only sign the two first-party EXEs. Never re-sign third-party dependencies.
foreach ($exe in @($native,$viewer)) {
    if ((Get-AuthenticodeSignature -LiteralPath $exe).Status -ne 'NotSigned') { throw "Unexpected pre-existing signature: $exe" }
}
[void](Invoke-HairSystemNativeProcess -FilePath $signtool -Arguments ($signArgs+@($native,$viewer)) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label 'Authorized publisher signing' -TimeoutSeconds 900)
$observedSigners=@()
foreach ($exe in @($native,$viewer)) {
    [void](Invoke-HairSystemNativeProcess -FilePath $signtool -Arguments @('verify','/pa','/v',$exe) -WorkingDirectory $Repo -EvidenceRoot $processRoot -Label ('Verify '+[IO.Path]::GetFileName($exe)) -TimeoutSeconds 120)
    $sig=Get-AuthenticodeSignature -LiteralPath $exe
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $null -eq $sig.TimeStamperCertificate -or $sig.SignerCertificate.Subject -eq $sig.SignerCertificate.Issuer) { throw "Invalid release publisher signature or timestamp: $exe" }
    $observedSigners+=([string]$sig.SignerCertificate.Thumbprint).ToUpperInvariant()
}
if ($observedSigners[0] -cne $observedSigners[1]) { throw 'The current formal contract requires both EXEs to have the same signer certificate. Ask the release provider for a compatible signing batch; no manifest is issued.' }
$signer=$observedSigners[0]
if ($SigningMode -eq 'CertificateStore' -and $signer -ine $SigningThumbprint) { throw 'Unexpected release signing certificate.' }
Assert-ReleaseSource
$manifestPath=Join-Path $EvidenceDirectory 'approved_artifacts.json'
$inventory=@(Get-ReleaseInventory -Root $Repo | Sort-Object path)
$manifest=[ordered]@{
    schema='hairsystem-approved-artifacts-v1'
    commit=$ExpectedCommit.ToLowerInvariant()
    sourceTreeSha=$tree.ToLowerInvariant()
    formalRevision='70.32'
    configuration='Release'
    platform='x64'
    formalBuild=$true
    step0ProfileEnabled=$false
    signerThumbprint=$signer
    approvalReference=$ApprovalReference
    buildLogSha256=(Get-FileHash -LiteralPath $buildLog -Algorithm SHA256).Hash.ToLowerInvariant()
    files=$inventory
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
