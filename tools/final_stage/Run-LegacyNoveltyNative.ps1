[CmdletBinding()]
param([string]$EvidenceRoot)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).ProviderPath
if (-not $EvidenceRoot) { throw 'Provide -EvidenceRoot for existing legacy evidence; for a new experiment use Run_Thesis_B0_P_Formal_7032_FIXED.ps1.' }
$exe = Join-Path $repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
$out = (Resolve-Path -LiteralPath $EvidenceRoot).ProviderPath
$configPath = Join-Path $env:TEMP ('native_novelty_'+[guid]::NewGuid().ToString('N')+'.json')
$config = @{repo=$repo;output=$out;report_only=$true}
[IO.File]::WriteAllText($configPath,($config | ConvertTo-Json -Depth 4),(New-Object Text.UTF8Encoding($false)))
try { & $exe --legacy-novelty-suite $configPath; if($LASTEXITCODE -ne 0){throw 'Legacy evidence report failed.'} } finally { Remove-Item -LiteralPath $configPath -Force }
