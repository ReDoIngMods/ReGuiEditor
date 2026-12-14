<#
.SYNOPSIS
Packs the Release build into Release\ReGuiEditor-<Version>-win64.zip.

.DESCRIPTION
The editor looks for its Data folder in the folders above the executable, and writes Logs and Cache next to Data,
so the archive keeps the layout of the repository: the executable and its libraries in bin, beside Data, Cache and Logs.
Build the Release configuration first.

.PARAMETER Version
The version of the archive. Defaults to EDITOR_VERSION in Scripting\Api\ApiRegistry.hpp.
#>
param(
	[string]$Version
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if (-not $Version) {
	$header = Get-Content -Raw 'ReGuiEditor\Scripting\Api\ApiRegistry.hpp'
	if ($header -notmatch 'EDITOR_VERSION = "([^"]+)"') {
		throw 'EDITOR_VERSION was not found in ApiRegistry.hpp.'
	}

	$Version = $Matches[1]
}

if (-not (Test-Path 'Release\ReGuiEditor.exe')) {
	throw 'Release\ReGuiEditor.exe does not exist. Build the Release configuration first.'
}

$name = "ReGuiEditor-$Version"
$staging = Join-Path $root "Release\package\$name"
$archive = Join-Path $root "Release\$name-win64.zip"

if (Test-Path (Join-Path $root 'Release\package')) {
	Remove-Item -Recurse -Force (Join-Path $root 'Release\package')
}

New-Item -ItemType Directory -Force (Join-Path $staging 'bin') | Out-Null

# The build output, without symbols, build intermediates and earlier packages.
Get-ChildItem -Path 'Release' -Force |
	Where-Object { $_.Name -notin @('Intermediate', 'package') -and $_.Extension -notin @('.pdb', '.zip') } |
	Copy-Item -Destination (Join-Path $staging 'bin') -Recurse -Force

Copy-Item -Path 'Data' -Destination (Join-Path $staging 'Data') -Recurse -Force
Copy-Item -Path 'LICENSE', 'README.md' -Destination $staging -Force

New-Item -ItemType Directory -Force (Join-Path $staging 'Cache'), (Join-Path $staging 'Logs') | Out-Null

# The empty folders are kept in the archive with a placeholder, as zip tools drop them otherwise.
foreach ($folder in 'Cache', 'Logs') {
	Set-Content -Path (Join-Path $staging "$folder\.keep") -Value '' -NoNewline
}

if (Test-Path $archive) {
	Remove-Item -Force $archive
}

# The archive's root is the ReGuiEditor-<Version> folder. The entries are written one by one, because the zip of Windows PowerShell uses backslashes in names.
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$base = (Split-Path -Parent $staging) + '\'
$zip = [System.IO.Compression.ZipFile]::Open($archive, [System.IO.Compression.ZipArchiveMode]::Create)
try {
	foreach ($file in Get-ChildItem -Path $staging -Recurse -File -Force) {
		$entry = $file.FullName.Substring($base.Length).Replace('\', '/')
		[void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $entry, [System.IO.Compression.CompressionLevel]::Optimal)
	}
} finally {
	$zip.Dispose()
}

Write-Host "Wrote $archive"
