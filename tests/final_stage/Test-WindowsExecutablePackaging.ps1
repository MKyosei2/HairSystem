# Checks ordinary and integrated packaging without launching a research executable.
[CmdletBinding()]
param([string]$Repo=(Join-Path $PSScriptRoot '..\..'),[ValidateSet('Debug','Release')][string]$Configuration='Release',[ValidateSet('Both','Viewer','Experiment','IntegratedViewer')][string]$Target='Both')
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$Repo=(Resolve-Path -LiteralPath $Repo).ProviderPath
function Require([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message}}
# Compatibility target labels refer to the same standard image.
Require (-not (Test-Path -LiteralPath (Join-Path $Repo 'HairSystemExperiment.vcxproj'))) 'Retired standalone project present'
$solution=[IO.File]::ReadAllText((Join-Path $Repo 'HairSystem.sln'))
Require (@([regex]::Matches($solution,'(?m)^Project\(')).Count -eq 1) 'Solution must contain exactly one project'
$names=@('HairSystem')
foreach($name in $names){
    $project=Join-Path $Repo ($name+'.vcxproj')
    [xml]$xml=[IO.File]::ReadAllText($project)
    $ns=New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
    $ns.AddNamespace('m','http://schemas.microsoft.com/developer/msbuild/2003')
    $links=@($xml.SelectNodes('//m:ItemDefinitionGroup/m:Link',$ns))
    Require ($links.Count -gt 0) "$name linker configuration missing"
    foreach($link in $links){
        foreach($kv in @(@('EnableUAC','true'),@('UACExecutionLevel','AsInvoker'),@('UACUIAccess','false'),@('RandomizedBaseAddress','true'),@('DataExecutionPrevention','true'))){
            $node=$link.SelectSingleNode(('m:'+$kv[0]),$ns)
            Require ($null -ne $node -and $node.InnerText -ceq $kv[1]) "$name linker property missing: $($kv[0])"
        }
    }
    $resources=@($xml.SelectNodes('//m:ResourceCompile[@Include]',$ns))
    Require (@($resources | Where-Object {$_.Include -ceq ('resources\windows\'+$name+'.rc')}).Count -eq 1) "$name resource missing"
    $outputName=$name
    $expectedSubsystem=3
    $exe=Join-Path $Repo ("bin\$Configuration\$outputName\$name.exe")
    Require (Test-Path -LiteralPath $exe -PathType Leaf) "$name executable missing"
    $images=@(Get-ChildItem -LiteralPath (Split-Path -Parent $exe) -Recurse -File -Filter '*.exe' -Force)
    Require ($images.Count -eq 1 -and $images[0].FullName -ieq $exe) 'Runtime directory must contain exactly one HairSystem.exe'
    $version=[Diagnostics.FileVersionInfo]::GetVersionInfo($exe)
    Require ($version.OriginalFilename -ceq ($name+'.exe') -and $version.ProductName -ceq 'HairSystem Research' -and -not [string]::IsNullOrWhiteSpace($version.FileDescription)) "$name version resource mismatch"
    $stream=[IO.File]::OpenRead($exe)
    $reader=New-Object IO.BinaryReader($stream)
    try{
        Require ($reader.ReadUInt16() -eq 0x5a4d) "$name invalid DOS header"
        $stream.Position=0x3c;$pe=$reader.ReadInt32()
        Require ($pe -ge 64 -and [long]$pe+96 -lt $stream.Length) "$name invalid PE offset"
        $stream.Position=$pe
        Require ($reader.ReadUInt32() -eq 0x4550) "$name invalid PE signature"
        Require ($reader.ReadUInt16() -eq 0x8664) "$name not x64"
        $stream.Position=$pe+24
        Require ($reader.ReadUInt16() -eq 0x20b) "$name not PE32+"
        $stream.Position=$pe+24+68
        Require ($reader.ReadUInt16() -eq $expectedSubsystem) "$name unexpected PE subsystem for $Target"
        $flags=$reader.ReadUInt16()
        Require (($flags -band 0x140) -eq 0x140) "$name missing ASLR or DEP"
    }finally{$reader.Dispose();$stream.Dispose()}
    Write-Host "PACKAGING_CHECKED: $name SHA256=$((Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash)"
}
# Shaders belong to the same executable regardless of requested logical role.
if($true){
$viewerOutputName='HairSystem'
[xml]$targets=[IO.File]::ReadAllText((Join-Path $Repo 'Directory.Build.targets'))
$ns=New-Object System.Xml.XmlNamespaceManager($targets.NameTable)
$ns.AddNamespace('m','http://schemas.microsoft.com/developer/msbuild/2003')
$shaders=@($targets.SelectNodes("//m:Target[@Name='HairGpuDeployViewerShaders']/m:ItemGroup/m:HairGpuViewerShader",$ns))
Require ($shaders.Count -eq 18) 'Unexpected deployed shader count'
foreach($shader in $shaders){
    $name=Split-Path -Leaf $shader.Include
    $original=Join-Path $Repo ("apps\dx11_viewer\shaders\"+$name)
    $expected=(Get-FileHash -LiteralPath $original -Algorithm SHA256).Hash
    foreach($relative in @($name,("shaders\"+$name))){
        $deployed=Join-Path $Repo ("bin\$Configuration\$viewerOutputName\"+$relative)
        Require ((Get-FileHash -LiteralPath $deployed -Algorithm SHA256).Hash -ceq $expected) "Deployed shader mismatch: $relative"
    }
}
}
Write-Host "EXECUTABLE_PACKAGING_PASS target=$Target (not an OS execution admission or formal readiness result)"
