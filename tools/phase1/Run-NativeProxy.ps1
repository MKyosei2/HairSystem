[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$DbPath,
  [Parameter(Mandatory=$true)][string]$OutputDir,
  [Parameter(Mandatory=$true)][string]$CliPath,
  [Parameter(Mandatory=$true)][string]$AssetPath,
  [Parameter(Mandatory=$true)][string]$ExperimentName,
  [Parameter(Mandatory=$true)][ValidateSet('S1','S2','S3','S4')][string]$ScenarioCode,
  [Parameter(Mandatory=$true)][ValidateSet('A','B','C','D')][string]$MethodCode,
  [string]$RepoRoot=(Join-Path $PSScriptRoot '..\..'),[string]$OperatorName='', [ValidateSet('Debug','Release')][string]$BuildType='Debug',
  [string]$CameraSetup='default',[string]$HardwareProfile='unknown',[string]$Notes='',
  [ValidateRange(1,1000000)][int]$FrameCount=240,[ValidateRange(1,1000)][double]$TargetFps=60,
  [Nullable[double]]$Fps60Ratio,[Nullable[double]]$FrameTimeP95Ms,[Nullable[double]]$WorstFrameTimeMs,[Nullable[double]]$PeakRamMb,
  [Nullable[double]]$PenetrationCountPerSec,[Nullable[double]]$MaxPenetrationDepthMm,[Nullable[double]]$SilhouetteError,
  [Nullable[double]]$ClumpPreservationScore,[Nullable[double]]$EditToRunLatencyMs,[switch]$Research)
$ErrorActionPreference='Stop'
$RepoRoot=(Resolve-Path -LiteralPath $RepoRoot).ProviderPath
$exe=Join-Path $RepoRoot 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
if (-not [IO.File]::Exists($exe)) {throw 'Build HairSystemExperiment.vcxproj Release x64 first.'}
$git=[string](Get-Command git.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$c=@{repo_root=$RepoRoot;git=$git;db_path=[IO.Path]::GetFullPath($DbPath);output_dir=[IO.Path]::GetFullPath($OutputDir);cli_path=(Resolve-Path -LiteralPath $CliPath).ProviderPath;asset_path=(Resolve-Path -LiteralPath $AssetPath).ProviderPath;experiment_name=$ExperimentName;scenario_code=$ScenarioCode;method_code=$MethodCode;operator_name=$OperatorName;build_type=$BuildType;camera_setup=$CameraSetup;hardware_profile=$HardwareProfile;notes=$Notes;frame_count=$FrameCount;target_fps=$TargetFps}
foreach ($kv in @(@('Fps60Ratio','fps_60_ratio'),@('FrameTimeP95Ms','frame_time_p95_ms'),@('WorstFrameTimeMs','worst_frame_time_ms'),@('PeakRamMb','peak_ram_mb'),@('PenetrationCountPerSec','penetration_count_per_sec'),@('MaxPenetrationDepthMm','max_penetration_depth_mm'),@('SilhouetteError','silhouette_error'),@('ClumpPreservationScore','clump_preservation_score'),@('EditToRunLatencyMs','edit_to_run_latency_ms'))) {if($PSBoundParameters.ContainsKey($kv[0])){$c[$kv[1]]=$PSBoundParameters[$kv[0]]}}
$temp=Join-Path $env:TEMP ('HairProxy_'+[guid]::NewGuid().ToString('N')+'.json')
[IO.File]::WriteAllText($temp,($c|ConvertTo-Json -Depth 5),(New-Object Text.UTF8Encoding($false)))
try {
  $mode=if($Research){'--research-proxy-run'}else{'--phase1-run'}
  & $exe $mode $temp
  if($LASTEXITCODE -ne 0){throw "Native proxy pipeline failed: $LASTEXITCODE"}
}finally{Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue}
