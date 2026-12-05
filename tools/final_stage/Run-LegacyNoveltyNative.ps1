$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).ProviderPath
. (Join-Path $PSScriptRoot 'Resolve-LegacyPython.ps1')
$python = Resolve-HairSystemLegacyPython
$exe = Join-Path $repo 'bin\Release\HairSystemExperiment\HairSystemExperiment.exe'
$out = Join-Path $repo 'artifacts'
$configPath = Join-Path $out 'native_novelty_config.json'
if (Test-Path -LiteralPath $configPath) { throw 'Existing legacy configuration; use new evidence output.' }
$config = @{repo=$repo; legacy_interpreter=$python.FilePath; viewer=(Join-Path $repo 'bin\Release\HairSystem\HairSystem.exe'); template=(Join-Path $repo 'docs\sample_assets\final_runtime_suite_template.json'); output=$out}
[IO.File]::WriteAllText($configPath,($config | ConvertTo-Json -Depth 4),(New-Object Text.UTF8Encoding($false)))
& $exe --legacy-novelty-suite $configPath
exit $LASTEXITCODE
