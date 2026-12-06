# Build the native dependency before legacy compatibility regression tests.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,[switch]$VerifyOnly,[switch]$Rebuild,[string]$ExpectedSha256,[string]$ExpectedSigner,[string]$EvidenceRoot)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Repo = (Resolve-Path -LiteralPath $Repo).ProviderPath
if ($VerifyOnly) {
    if ($Rebuild) { throw 'VerifyOnly and Rebuild are mutually exclusive.' }
    $exe=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
    if ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$' -or $ExpectedSigner -notmatch '^[0-9a-fA-F]{40}$') { throw 'Explicit expected hash and signer required.' }
    if ((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ine $ExpectedSha256) { throw 'Pre-deployed native tool hash mismatch.' }
    $sig=Get-AuthenticodeSignature -LiteralPath $exe
    if ($sig.Status -ne 'Valid' -or $null -eq $sig.SignerCertificate -or $sig.SignerCertificate.Thumbprint -ine $ExpectedSigner) { throw 'Pre-deployed native tool signer mismatch.' }
    Write-Host 'PREDEPLOYED_NATIVE_VERIFIED: no build, no signing, no launch.'
    return
}
$project = Join-Path $Repo 'HairSystemExperiment.vcxproj'
if (-not [IO.File]::Exists($project)) { throw 'Native project missing.' }
$app = Get-Command msbuild.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if ($app) { $msbuild = [string]$app.Source }
else {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not [IO.File]::Exists($vswhere)) { throw 'MSBuild and vswhere not found.' }
    $found = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\MSBuild.exe')
    if ($LASTEXITCODE -ne 0 -or $found.Count -lt 1) { throw 'MSBuild discovery failed.' }
    $msbuild = ([string]$found[0]).Trim()
}
$buildArgs=@($project,'/m','/p:Configuration=Release','/p:Platform=x64')
if ($Rebuild) { $buildArgs += '/t:Rebuild' }
if (-not $EvidenceRoot) { $EvidenceRoot=Join-Path $env:TEMP 'HairSystemNativeBuildLogs' }
[void][IO.Directory]::CreateDirectory($EvidenceRoot)
$buildLog=Join-Path $EvidenceRoot ('native_build_'+[guid]::NewGuid().ToString('N')+'.log')
$buildArgs += @('/fl',"/flp:logfile=$buildLog;verbosity=normal;encoding=UTF-8")
Write-Host "Native UTF-8 build log: $buildLog"
& $msbuild @buildArgs | Out-Host
if ($LASTEXITCODE -ne 0) { throw "Native dependency build failed: $LASTEXITCODE. Log=$buildLog" }
$exe = Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
if (-not [IO.File]::Exists($exe)) { throw 'Native dependency executable missing.' }
