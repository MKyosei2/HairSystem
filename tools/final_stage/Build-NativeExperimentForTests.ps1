# Build the native dependency before legacy compatibility regression tests.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,[switch]$VerifyOnly,[switch]$Rebuild,[string]$ExpectedSha256,[string]$ExpectedSigner,[string]$EvidenceRoot,[switch]$FormalBuild,[string]$BuildLogPath)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Repo = (Resolve-Path -LiteralPath $Repo).ProviderPath
if ($VerifyOnly) {
    if ($Rebuild) { throw 'VerifyOnly and Rebuild are mutually exclusive.' }
    $exe=Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    if ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $ExpectedSigner -notmatch '^[0-9a-fA-F]{40}$') { throw 'Explicit expected hash and signer required.' }
    if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $ExpectedSha256) { throw 'Pre-deployed native tool hash mismatch.' }
    $sig=Get-AuthenticodeSignature -LiteralPath $exe
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $sig.SignerCertificate.Thumbprint -ine $ExpectedSigner) { throw 'Pre-deployed native tool signer mismatch.' }
    if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $ExpectedSha256) { throw 'Pre-deployed native tool changed during signature verification.' }
    Write-Host 'PREDEPLOYED_NATIVE_VERIFIED: no build, no signing, no launch.'
    return
}
$project = Join-Path $Repo 'HairSystem.vcxproj'
if (-not [IO.File]::Exists($project)) { throw 'Single-image project missing.' }
. (Join-Path $Repo 'tools\final_stage\Resolve-HairSystemMSBuild.ps1')
$msbuild = Resolve-HairSystemMSBuild
Write-Host "MSBuild: $msbuild"
$formalFlag=([bool]$FormalBuild).ToString().ToLowerInvariant()
$buildArgs=@($project,'/m','/p:Configuration=Release','/p:Platform=x64','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalSelfTest=false',"/p:HairGpuFormalBuild=$formalFlag")
if ($Rebuild) { $buildArgs += '/t:Rebuild' }
if (-not $EvidenceRoot) { $EvidenceRoot=Join-Path $env:TEMP 'HairSystemNativeBuildLogs' }
[void][IO.Directory]::CreateDirectory($EvidenceRoot)
$buildLog=if($BuildLogPath){[IO.Path]::GetFullPath($BuildLogPath)}else{Join-Path $EvidenceRoot ('native_build_'+[guid]::NewGuid().ToString('N')+'.log')}
if (Test-Path -LiteralPath $buildLog) { throw 'Build evidence already exists.' }
$buildArgs += @('/p:BuildProjectReferences=false',('/p:SolutionDir='+$Repo.TrimEnd('\')+'\'),'/fl',"/flp:logfile=$buildLog;verbosity=normal;encoding=UTF-8")
Write-Host "Native UTF-8 build log: $buildLog"
. (Join-Path $Repo 'tools\final_stage\Invoke-HairSystemNativeProcess.ps1')
[void](Invoke-HairSystemNativeProcess -FilePath $msbuild -Arguments $buildArgs -Label 'Native dependency build' -EvidenceRoot $EvidenceRoot -WorkingDirectory $Repo -TimeoutSeconds 1800)
$exe = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
if (-not [IO.File]::Exists($exe)) { throw 'Native dependency executable missing.' }
