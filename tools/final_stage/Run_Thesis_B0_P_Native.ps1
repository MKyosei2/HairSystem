# Native migration entry point. Development evidence only, never a formal gate.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][ValidateSet('Validate','Prepare','Qualification','RetryQualification','CheckPrepared','Matrix','Archive','PrepareOnly','RunAll')][string]$Stage,
    [Parameter(Mandatory=$true)][ValidatePattern('^[0-9a-f]{40}$')][string]$ExpectedCommit,
    [string]$Repo = (Join-Path $PSScriptRoot '..\..'),
    [string]$OutputRoot = 'C:\HairSystemNativeResults',
    [string]$SessionId,
    [string]$SigningThumbprint,
    [string]$MSBuildExe,
    [string]$NvidiaSmiExe
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($PSVersionTable.PSEdition -ne 'Desktop' -or $PSVersionTable.PSVersion.Major -ne 5) { throw 'Use Windows PowerShell 5.1.' }
$Repo = (Resolve-Path -LiteralPath $Repo).ProviderPath
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
if (-not $SessionId) {
    if ($Stage -notin @('Validate','Prepare','PrepareOnly','RunAll')) { throw 'Specify the prepared SessionId.' }
    $SessionId = 'NATIVE_DEV_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff')
}
if ($SessionId -notmatch '^[A-Za-z0-9_-]{1,100}$') { throw 'Invalid SessionId' }
$Session = Join-Path $OutputRoot $SessionId
# Composite entry points run the exact same independently callable stages.
# A failed stage throws immediately; no later capture or archive is started.
if ($Stage -in @('PrepareOnly','RunAll')) {
    $forward = @{Repo=$Repo;OutputRoot=$OutputRoot;SessionId=$SessionId;ExpectedCommit=$ExpectedCommit}
    if ($SigningThumbprint) {$forward.SigningThumbprint=$SigningThumbprint}
    if ($MSBuildExe) {$forward.MSBuildExe=$MSBuildExe}
    if ($NvidiaSmiExe) {$forward.NvidiaSmiExe=$NvidiaSmiExe}
    & $PSCommandPath @forward -Stage Prepare
    & $PSCommandPath @forward -Stage Qualification
    & $PSCommandPath @forward -Stage CheckPrepared
    if ($Stage -eq 'RunAll') {
        & $PSCommandPath @forward -Stage Matrix
        & $PSCommandPath @forward -Stage Archive
    }
    Write-Host "Native development $Stage completed: $Session (formalEvidence=false)"
    return
}
function Resolve-Application([string]$Name) {
    $app = Get-Command $Name -CommandType Application -ErrorAction Stop | Select-Object -First 1
    if (-not $app -or -not [IO.File]::Exists($app.Source)) { throw "Executable not found: $Name" }
    return [string]$app.Source
}
function Invoke-Checked([string]$Exe,[string[]]$Argv) {
    & $Exe @Argv
    if ($LASTEXITCODE -ne 0) { throw "Native command failed: $Exe (ExitCode=$LASTEXITCODE)" }
}
$git = Resolve-Application 'git.exe'
Push-Location -LiteralPath $Repo
try {
    $branch = (& $git branch --show-current).Trim()
    if ($LASTEXITCODE -ne 0 -or $branch -ne 'cpp-experiment-migration') { throw 'Migration branch required.' }
    $head = (& $git rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $head -cne $ExpectedCommit) { throw 'HEAD differs from ExpectedCommit.' }
    $dirty = @(& $git status --porcelain=v1 --untracked-files=all)
    if ($LASTEXITCODE -ne 0 -or $dirty.Count -ne 0) { throw 'Dirty worktree.' }
    if ($Stage -in @('Validate','Prepare','Qualification','RetryQualification','Matrix') -and (Get-Process -Name HairSystem -ErrorAction SilentlyContinue)) { throw 'Close other HairSystem instances before capture.' }
    if (-not $MSBuildExe -and $Stage -in @('Validate','Prepare')) {
        $cmd = Get-Command msbuild.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($cmd) { $MSBuildExe = $cmd.Source }
        else {
            $vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio\Installer\vswhere.exe'
            if (-not [IO.File]::Exists($vswhere)) { throw 'Specify -MSBuildExe.' }
            $found = @(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\Current\Bin\amd64\MSBuild.exe' | Select-Object -First 1)
            if ($LASTEXITCODE -ne 0 -or $found.Count -ne 1) { throw 'MSBuild unavailable.' }
            $MSBuildExe = $found[0]
        }
    }
    $exe = Join-Path $Repo 'bin\Release\HairSystem\HairSystem.exe'
    if ($Stage -in @('Validate','Prepare')) {
        $MSBuildExe = (Resolve-Path -LiteralPath $MSBuildExe).ProviderPath
        if ($Stage -eq 'Prepare' -and $SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$') { throw 'Specify a 40-hex -SigningThumbprint before building.' }
        Invoke-Checked $MSBuildExe @((Join-Path $Repo 'HairSystem.vcxproj'),'/m','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64','/p:HairGpuFormalBuild=true','/p:HairGpuStep0ProfileEnabled=false','/p:HairGpuFormalSelfTest=false')
        if ($SigningThumbprint) {
            if ($SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$') { throw 'Invalid signing thumbprint.' }
            $sign = Join-Path $Repo 'tools\signing\Sign-HairSystemBuild.ps1'
            $evidence = Join-Path $OutputRoot ('native_preflight_sign_'+[guid]::NewGuid().ToString('N'))
            $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
            Invoke-Checked $powershell @('-NoProfile','-NonInteractive','-File',$sign,'-BuildRoot',(Split-Path -Parent $exe),'-Thumbprint',$SigningThumbprint,'-StoreScope','CurrentUser','-EvidenceRoot',$evidence,'-SignOnly','-FirstPartyExecutable','HairSystem.exe')
            $signature = Get-AuthenticodeSignature -LiteralPath $exe
            if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine $SigningThumbprint) { throw 'Native preparation signature mismatch.' }
        }
        & (Join-Path $PSScriptRoot 'Test-NativePreparationContracts.ps1') -Repo $Repo -NoBuild
        & (Join-Path $PSScriptRoot 'Test-NativeOnlyContracts.ps1') -Repo $Repo
        $preflightPath = Join-Path ([IO.Path]::GetTempPath()) ("HairSystem_preflight_"+[guid]::NewGuid().ToString('N')+".json")
        Write-Host "Strict preflight evidence: $preflightPath"
        Invoke-Checked $exe @('--preflight',$Repo,$preflightPath,'required','clean')
    } else {
        if (-not [IO.File]::Exists($exe)) { throw 'Native executable unavailable; run Validate first.' }
        $preparation = Get-Content -LiteralPath (Join-Path $Session 'preparation_result.json') -Raw | ConvertFrom-Json
        if ($preparation.commit -cne $ExpectedCommit -or $preparation.status -ne 'DEVELOPMENT_ASSET_READY' -or $preparation.formalEvidence -ne $false) { throw 'Preparation identity mismatch.' }
        $launcher = Get-Content -LiteralPath (Join-Path $Session 'native_launcher_binding.json') -Raw | ConvertFrom-Json
        if ($launcher.commit -cne $ExpectedCommit -or $launcher.executableSha256 -cne (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()) { throw 'Native executable changed after preparation.' }
        $signature = Get-AuthenticodeSignature -LiteralPath $exe
        if ($signature.Status -ne 'Valid' -or $null -eq $signature.SignerCertificate -or $signature.SignerCertificate.Thumbprint -ine [string]$preparation.viewerSignatureThumbprint) { throw 'Native executable signature changed after preparation.' }
    }
    if ($Stage -in @('Prepare','Qualification','RetryQualification','Matrix')) {
        if (-not $NvidiaSmiExe) { $NvidiaSmiExe = Resolve-Application 'nvidia-smi.exe' }
        $NvidiaSmiExe = (Resolve-Path -LiteralPath $NvidiaSmiExe).ProviderPath
    }
    switch ($Stage) {
        'Validate' {
            Invoke-Checked $exe @('--matrix-plan',$Repo,'formal')
            Write-Host 'NATIVE_VALIDATION_PASS (no measurement)'
        }
        'Prepare' {
            if ($SigningThumbprint -notmatch '^[0-9a-fA-F]{40}$') { throw 'Specify a 40-hex -SigningThumbprint.' }
            if (Test-Path -LiteralPath $Session) { throw 'Session already exists.' }
            $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
            Invoke-Checked $exe @('--prepare-development',$OutputRoot,$SessionId,$Repo,$git,$MSBuildExe,$NvidiaSmiExe,$powershell,$SigningThumbprint,$ExpectedCommit)
            $binding = [ordered]@{formalEvidence=$false;commit=$ExpectedCommit;executableSha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()}
            $bindingPath = Join-Path $Session 'native_launcher_binding.json'
            if (Test-Path -LiteralPath $bindingPath) { throw 'Binding already exists.' }
            [IO.File]::WriteAllText($bindingPath,($binding | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding($false)))
            Write-Host "DEVELOPMENT_ASSET_READY: $Session"
        }
        {$_ -in @('Qualification','RetryQualification')} {
            if($Stage -eq 'RetryQualification'){
                if(Test-Path -LiteralPath (Join-Path $Session 'development_preparation_ready.json')){throw 'Qualification already verified.'}
                $attempt=Join-Path (Join-Path $OutputRoot 'development_attempts') ($SessionId+'_'+[guid]::NewGuid().ToString('N'))
                [IO.Directory]::CreateDirectory($attempt)|Out-Null
                foreach($entry in @(@{path='development_qualification_capture';name='capture'},@{path='development_runs\qualification';name='runs'},@{path='host_admission_qualification';name='host'})){
                    $previous=Join-Path $Session $entry.path
                    if(Test-Path -LiteralPath $previous){Move-Item -LiteralPath $previous -Destination (Join-Path $attempt $entry.name) -ErrorAction Stop}
                }
                Write-Host "Previous diagnostic qualification retained: $attempt"
            }
            Invoke-Checked $exe @('--verify-development-host',$Repo,$Session,$NvidiaSmiExe,'qualification')
            Invoke-Checked $exe @('--capture-development-qualification',$Repo,$Session,$git,$NvidiaSmiExe)
        }
        'CheckPrepared' {
            $ready = @(& $exe '--check-development-ready' $Repo $Session)
            if ($LASTEXITCODE -ne 0) { throw 'Native readiness verification failed.' }
            $record = ($ready | Out-String | ConvertFrom-Json)
            if ($record.status -ne 'DEVELOPMENT_READY_FOR_DIAGNOSTIC_MATRIX' -or $record.formalEvidence -ne $false) { throw 'Unexpected readiness classification.' }
            $readyPath = Join-Path $Session 'development_preparation_ready.json'
            if (Test-Path -LiteralPath $readyPath) {
                $previous = Get-Content -LiteralPath $readyPath -Raw -Encoding UTF8 | ConvertFrom-Json
                foreach($key in @('status','formalEvidence','commit','sessionId','preparationSha256','qualificationSha256','qualificationRunCount','thermalStatus')) {
                    if ([string]$previous.$key -cne [string]$record.$key) { throw "Readiness identity changed: $key" }
                }
            } else { [IO.File]::WriteAllText($readyPath,($record | ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false))) }
            Write-Host "DEVELOPMENT_READY_FOR_DIAGNOSTIC_MATRIX: $readyPath"
        }
        'Matrix' {
            Invoke-Checked $exe @('--check-development-ready',$Repo,$Session)
            Invoke-Checked $exe @('--verify-development-host',$Repo,$Session,$NvidiaSmiExe,'matrix')
            Invoke-Checked $exe @('--capture-development-matrix',$Repo,$Session,$git)
        }
        'Archive' {
            $tar = Resolve-Application 'tar.exe'
            Invoke-Checked $exe @('--archive-development',$Session,(Join-Path $OutputRoot ($SessionId+'_archive')),$tar)
        }
    }
    Write-Host 'formalEvidence=false; not approved for thesis use.'
} finally {
    Pop-Location
}
