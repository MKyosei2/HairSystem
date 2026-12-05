[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Phase,[Parameter(Mandatory=$true)][string]$Output,
      [ValidateSet('original','capacity100','recovery','optimized','qualified')][string]$Arm='optimized',
      [string]$AssetManifest,[string]$Repo=(Join-Path $PSScriptRoot '..\..'),[string]$Viewer,[string]$Template,
      [switch]$Exploratory,[switch]$Quality,[switch]$PlanOnly,[switch]$DryRun,[switch]$ContinueOnError,[switch]$Resume)
$ErrorActionPreference='Stop'
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
$exe=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
if (-not [IO.File]::Exists($exe)) { throw 'Build HairSystemExperiment Release x64 first.' }
if ($PlanOnly) {
    if ($Exploratory) { & $exe --exploratory-plan $Phase } else { & $exe --diagnostic-plan $Phase $Arm }
    if ($LASTEXITCODE -ne 0) { throw 'Plan generation failed.' }; return
}
. (Join-Path $PSScriptRoot 'Resolve-LegacyPython.ps1')
$python=Resolve-HairSystemLegacyPython
$git=[string](Get-Command git.exe -CommandType Application | Select-Object -First 1).Source
if (-not $AssetManifest -and $env:HAIRGPU_FROZEN_ASSET_MANIFEST) { $AssetManifest=$env:HAIRGPU_FROZEN_ASSET_MANIFEST }
$config=@{repo=$Repo;git=$git;legacy_interpreter=$python.FilePath;phase=$Phase;arm=$Arm;output=[IO.Path]::GetFullPath($Output);quality=[bool]$Quality;dry_run=[bool]$DryRun;continue_on_error=[bool]$ContinueOnError;resume=[bool]$Resume}
if ($AssetManifest) {$config.asset_manifest=(Resolve-Path -LiteralPath $AssetManifest).ProviderPath}
if ($Viewer) {$config.viewer=(Resolve-Path -LiteralPath $Viewer).ProviderPath}
if ($Template) {$config.template=(Resolve-Path -LiteralPath $Template).ProviderPath}
$temp=Join-Path $env:TEMP ('HairNativeDiagnostic_'+[guid]::NewGuid().ToString('N')+'.json')
[IO.File]::WriteAllText($temp,($config | ConvertTo-Json -Depth 5),(New-Object Text.UTF8Encoding($false)))
try {
    $mode=if ($Exploratory) {'--exploratory-run'} else {'--diagnostic-run'}
    & $exe $mode $temp
    if ($LASTEXITCODE -ne 0) {throw "Diagnostic run failed: $LASTEXITCODE"}
} finally {Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue}
