# One MSBuild discovery contract for diagnostics, native tests and formal builds.
# Uses installed Visual Studio only; never installs tools or changes host settings.
function Resolve-HairSystemMSBuild {
    [CmdletBinding()]
    param()
    $direct=Get-Command msbuild.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if($null -ne $direct -and [IO.File]::Exists([string]$direct.Source)){
        return [IO.Path]::GetFullPath([string]$direct.Source)
    }
    $programFilesX86=[Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    if([string]::IsNullOrWhiteSpace($programFilesX86)){throw 'ProgramFiles(x86) is unavailable.'}
    $vswhere=Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'
    if(-not [IO.File]::Exists($vswhere)){throw 'Installed Visual Studio locator (vswhere.exe) not found.'}
    $found=@(& $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\Current\Bin\MSBuild.exe')
    if($LASTEXITCODE -ne 0 -or $found.Count -eq 0){throw 'No installed Visual Studio instance with MSBuild and C++ x64 tools was found.'}
    $path=([string]$found[0]).Trim()
    if(-not [IO.File]::Exists($path)){throw "MSBuild does not exist: $path"}
    return [IO.Path]::GetFullPath($path)
}
