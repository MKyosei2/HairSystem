# Temporary compatibility for still-unmigrated runners.
# Always return the verified interpreter itself; never pass launcher-only flags to it.
function Resolve-HairSystemLegacyPython {
    $probe = "import sys; assert sys.version_info >= (3,10); print(sys.executable)"
    $candidates = @()
    foreach ($name in @("python.exe","py.exe")) {
        foreach ($app in @(Get-Command $name -CommandType Application -All -ErrorAction SilentlyContinue)) {
            if ($null -eq $app -or -not [IO.File]::Exists($app.Source)) { continue }
            if ($name -eq "py.exe") {
                $candidates += [PSCustomObject]@{ Path=[string]$app.Source; Prefix=@("-3") }
            }
            $candidates += [PSCustomObject]@{ Path=[string]$app.Source; Prefix=@() }
        }
    }
    foreach ($candidate in $candidates) {
        try {
            $lines = @(& $candidate.Path @($candidate.Prefix + @("-c",$probe)) 2>$null)
            if ($LASTEXITCODE -ne 0 -or $lines.Count -ne 1) { continue }
            $actual = ([string]$lines[0]).Trim()
            if (-not [IO.Path]::IsPathRooted($actual) -or -not [IO.File]::Exists($actual)) { continue }
            $verified = @(& $actual -c $probe 2>$null)
            if ($LASTEXITCODE -ne 0 -or $verified.Count -ne 1 -or ([string]$verified[0]).Trim() -ine $actual) { continue }
            return [PSCustomObject]@{ FilePath=$actual; Prefix=@() }
        } catch { continue }
    }
    throw "A working Python 3.10+ interpreter is required by remaining legacy stages. No verified interpreter was found."
}
