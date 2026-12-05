param([string]$Repo = "C:\Users\kyose\source\repos\HairSystem")
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Repo = (Resolve-Path -LiteralPath $Repo).ProviderPath
$git = [string](Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$msbuild = Get-Command msbuild.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if ($msbuild) { $ms = [string]$msbuild.Source } else {
    $vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $ms = [string](@(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\amd64\MSBuild.exe' | Select-Object -First 1)[0])
    if ($LASTEXITCODE -ne 0 -or -not [IO.File]::Exists($ms)) { throw 'MSBuild unavailable' }
}
function Checked([string]$Exe,[string[]]$Argv) {
    & $Exe @Argv
    if ($LASTEXITCODE -ne 0) { throw "Command failed: $Exe ($LASTEXITCODE)" }
}
if (Get-Process HairSystem -ErrorAction SilentlyContinue) { throw 'Close existing HairSystem processes before readiness.' }
$Output = Join-Path $Repo ('out\novelty01_readiness_smoke_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
$native = Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
$Viewer = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
Push-Location -LiteralPath $Repo
try {
    Checked $ms @((Join-Path $Repo 'HairSystemExperiment.vcxproj'),'/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64')
    Checked $native @('--self-test')
    Checked $native @('--source-contract-tests',$Repo)
    Checked $native @('--preflight',$Repo,'-','required','clean')
    Checked $ms @((Join-Path $Repo 'HairSystem.sln'),'/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalBuild=true')
    foreach ($mode in @('--native-self-test','--shader-self-test')) {
        $p = Start-Process -FilePath $Viewer -ArgumentList $mode -WorkingDirectory (Split-Path $Viewer) -PassThru
        if (-not $p.WaitForExit(180000)) { Stop-Process -Id $p.Id -Force; throw "Viewer self-test timeout: $mode" }
        if ($p.ExitCode -ne 0) { throw "Viewer self-test failed: $mode" }
    }
    Checked $native @('--readiness',$Repo,$Viewer,$git,$Output,'P','120','600')
    $result = Get-Content -LiteralPath (Join-Path $Output 'NOVELTY01_READINESS_RESULT.json') -Raw | ConvertFrom-Json
    if ($result.status -ne 'PASS' -or $result.formalEvidence -ne $false -or $result.csvRows -ne 600 -or $result.jsonlRows -ne 600 -or $result.totalStrandCount -ne 100000) { throw 'Readiness evidence mismatch' }
    Write-Host "Readiness PASS (not formal evidence): $Output"
} finally { Pop-Location }
