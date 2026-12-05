[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Repo,[Parameter(Mandatory=$true)][string]$Config,[string]$Mode='all',[string]$Output)
$ErrorActionPreference='Stop'
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
$Config=(Resolve-Path -LiteralPath $Config).ProviderPath
$exe=Join-Path $Repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
if(-not (Test-Path -LiteralPath $exe)){throw 'Build HairSystemExperiment Release x64 first.'}
if(-not $Output){$Output=Join-Path $env:TEMP ('native_suite_plan_'+[guid]::NewGuid().ToString('N'))}
$cfg=Get-Content -LiteralPath $Config -Raw -Encoding UTF8 | ConvertFrom-Json
$temp=Join-Path $env:TEMP ('native_suite_request_'+[guid]::NewGuid().ToString('N')+'.json')
function Get-Rows([string]$kind,$formalRows){
    $req=@{config=$cfg;configDir=(Split-Path -Parent $Config);mode=$kind;formalRuns=@($formalRows)}
    [IO.File]::WriteAllText($temp,($req|ConvertTo-Json -Depth 100),(New-Object Text.UTF8Encoding($false)))
    $json=& $exe --legacy-suite-case-plan $temp
    if($LASTEXITCODE -ne 0){throw "Native suite planning failed: $kind"}
    @($json | Out-String | ConvertFrom-Json)
}
try {
    if(($cfg.PSObject.Properties.Name -contains 'methods') -and (@($cfg.methods).Count -gt 0)){
        $formal=@(Get-Rows 'formal' @())
        $rows=@($formal)
        switch($Mode){
            'determinism' {$rows=@(Get-Rows 'determinism' $formal)}
            'all' {$rows+=@(Get-Rows 'determinism' $formal);$rows+=@(Get-Rows 'long-run' $formal)}
            'prenovelty-smoke' {$rows=@($formal|Where-Object {$_.method -in @('B0','B6','B8') -and $_.scenario -in @('S01_Idle','S03_Walk','S09_StrongWind','S17_CloseCamera100k') -and $_.seed -eq 1103})}
            'prenovelty-coverage18' {$rows=@($formal|Where-Object {$_.seed -eq 1103})}
            'prenovelty-soak30' {$rows=@(Get-Rows 'long-run' $formal|Where-Object {$_.run_name -in @('L30_B0_Walk','L30_B6_Walk','L30_B8_Walk','L30_B8_StrongWind')})}
            'proposal-smoke' {$rows=@($formal|Where-Object {$_.method -eq 'P' -and $_.scenario -eq 'S01_Idle' -and $_.seed -eq 1103})}
            'comparison-smoke' {$rows=@($formal|Where-Object {$_.method -in @('B0','P') -and $_.scenario -eq 'S01_Idle' -and $_.seed -eq 1103})}
            'critical' {$rows=@($formal|Where-Object {$_.method -in @('B0','B8','P') -and $_.scenario -in @('S01_Idle','S07_ColliderApproach','S08_StaticDynamicBoundaryContact','S12_FalseStaticTrap','S13_RepairStorm','S16_StateThrashing','S17_CloseCamera100k') -and $_.seed -eq 1103})}
            'baseline' {$rows=@($formal|Where-Object {$_.method -eq 'B0'})}
            'soak30' {$rows=@(Get-Rows 'long-run' $formal|Where-Object {$_.run_name -eq 'L30_Walk'})}
            'soak2h' {$rows=@(Get-Rows 'long-run' $formal|Where-Object {$_.run_name -eq 'L2H_StrongWind'})}
            'soak8h' {$rows=@(Get-Rows 'long-run' $formal|Where-Object {$_.run_name -eq 'L8H_StateThrashing'})}
            'full' {}
            default {throw "Unsupported suite plan mode: $Mode"}
        }
    }elseif($cfg.PSObject.Properties.Name -contains 'runs'){$rows=@($cfg.runs)}
    else{throw 'No run definitions in suite configuration.'}
    if(-not $rows.Count){throw 'No selected runs.'}
    [IO.Directory]::CreateDirectory([IO.Path]::GetFullPath($Output))|Out-Null
    $path=Join-Path $Output 'native_suite_plan.json'
    if(Test-Path -LiteralPath $path){throw 'Plan already exists.'}
    $record=@{schema='native-suite-plan-v1';mode=$Mode;formalEvidence=$false;measurementExecuted=$false;status='PLAN_ONLY';selectedRunCount=$rows.Count;runs=$rows}
    [IO.File]::WriteAllText($path,($record|ConvertTo-Json -Depth 100),(New-Object Text.UTF8Encoding($false)))
    Write-Host "Native suite plan: $path ($($rows.Count) runs, no GPU measurements)"
} finally {Remove-Item -LiteralPath $temp -Force -ErrorAction SilentlyContinue}
