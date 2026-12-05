param([string]$RepoRoot=(Join-Path $PSScriptRoot '..\..'))
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$RepoRoot=(Resolve-Path -LiteralPath $RepoRoot).ProviderPath
$form=New-Object Windows.Forms.Form
$form.Text='HairGPU Proxy Experiment - diagnostic only'
$form.Width=850;$form.Height=900;$form.AutoScroll=$true
$fields=[ordered]@{DbPath=(Join-Path $RepoRoot 'phase1_outputs\phase.sqlite');OutputDir=(Join-Path $RepoRoot ('phase1_outputs\run_'+(Get-Date -Format yyyyMMdd_HHmmss_fff)));CliPath='';AssetPath='';ExperimentName='phase1_baseline';OperatorName='';BuildType='Debug';ScenarioCode='S1';MethodCode='D';CameraSetup='default';HardwareProfile='local_dev_gpu';Notes='';FrameCount='240';TargetFps='60';Fps60Ratio='';FrameTimeP95Ms='';WorstFrameTimeMs='';PeakRamMb='';PenetrationCountPerSec='';MaxPenetrationDepthMm='';SilhouetteError='';ClumpPreservationScore='';EditToRunLatencyMs=''}
$controls=@{};$y=15
foreach($key in $fields.Keys){
  $l=New-Object Windows.Forms.Label;$l.Text=$key;$l.SetBounds(12,$y,190,24);$form.Controls.Add($l)
  $t=New-Object Windows.Forms.TextBox;$t.Text=$fields[$key];$t.SetBounds(205,$y,600,24);$form.Controls.Add($t);$controls[$key]=$t;$y+=30
}
$research=New-Object Windows.Forms.CheckBox;$research.Text='Phase 2-7 research proxy';$research.SetBounds(205,$y,350,24);$form.Controls.Add($research);$y+=30
$button=New-Object Windows.Forms.Button;$button.Text='Run native proxy';$button.SetBounds(205,$y,200,32);$form.Controls.Add($button);$y+=38
$result=New-Object Windows.Forms.TextBox;$result.Multiline=$true;$result.ReadOnly=$true;$result.ScrollBars='Both';$result.SetBounds(12,$y,790,150);$form.Controls.Add($result)
$button.Add_Click({
  $button.Enabled=$false
  try {
    $params=@{RepoRoot=$RepoRoot;Research=$research.Checked}
    foreach($key in $fields.Keys){$v=$controls[$key].Text;if($v -ne '' -or $key -in @('Notes','OperatorName')){$params[$key]=$v}}
    $result.Text=(& (Join-Path $PSScriptRoot 'Run-NativeProxy.ps1') @params 2>&1 | Out-String)
  }catch{$result.Text=$_.Exception.Message}finally{$button.Enabled=$true}
})
[void]$form.ShowDialog()
