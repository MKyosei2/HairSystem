param(
    [Parameter(Mandatory=$true)][string]$Config,
    [Parameter(Mandatory=$true)][ValidateSet('source.asset_manifest','outputs_dir')][string]$Key,
    [string]$Fallback
)
$ErrorActionPreference='Stop'
$absolute=[IO.Path]::GetFullPath($Config)
$data=Get-Content -LiteralPath $absolute -Encoding UTF8 -Raw | ConvertFrom-Json
$value=$data
foreach($part in $Key.Split('.')){
    if($null -eq $value){break}
    $property=$value.PSObject.Properties[$part]
    if($null -eq $property){$value=$null;break}
    $value=$property.Value
}
if($null -eq $value -or [string]::IsNullOrWhiteSpace([string]$value)){$value=$Fallback}
if([string]::IsNullOrWhiteSpace([string]$value)){throw "Missing suite configuration path: $Key"}
if(-not [IO.Path]::IsPathRooted([string]$value)){$value=Join-Path ([IO.Path]::GetDirectoryName($absolute)) ([string]$value)}
[Console]::WriteLine([IO.Path]::GetFullPath([string]$value))
