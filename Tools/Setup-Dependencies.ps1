<#
.SYNOPSIS
	Downloads, builds and stages the third-party dependencies of ReGuiEditor.

.DESCRIPTION
	Reads Tools/Dependencies/dependencies.json: every entry names a pinned, sha256-verified source and a recipe.
	Results are staged into ReGuiEditor/Dependencies (headers) and ReGuiEditor/Dependencies/Libraries/{Debug,Release} (libs, DLLs),
	the layout ReGuiEditor.vcxproj consumes. Work files live in <repo>/.deps (sources, builds, tools, stamps).
	An entry with a stamp file in .deps/stamps is skipped, so a second run does nothing.

	Needs: Visual Studio with the C++ workload (found with vswhere), Python 3 on PATH (only for Qt), internet for the first run.
	No vcpkg, no FMOD, no Steamworks login (the Steamworks SDK in Dependencies/steam stays committed).

.PARAMETER Force
	Names of entries to rebuild even if their stamp exists.

.PARAMETER Only
	Names of entries to process; every other entry is skipped.

.PARAMETER Pin
	Download every entry with an empty sha256 and write the hash into dependencies.json. Maintainer use only.
#>
[CmdletBinding()]
param(
	[string[]]$Force = @(),
	[string[]]$Only = @(),
	[switch]$Pin
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

# powershell -File passes "a,b" as one string.
$Force = @($Force | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Only = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

$Root = Split-Path -Parent $PSScriptRoot
$ManifestPath = Join-Path $PSScriptRoot 'Dependencies\dependencies.json'
$DepsDir = Join-Path $Root 'ReGuiEditor\Dependencies'
$LibsDir = Join-Path $DepsDir 'Libraries'
$Work = Join-Path $Root '.deps'
$Downloads = Join-Path $Work 'downloads'
$Sources = Join-Path $Work 'src'
$Builds = Join-Path $Work 'build'
$ToolsDir = Join-Path $Work 'tools'
$Stamps = Join-Path $Work 'stamps'
$Logs = Join-Path $Work 'logs'
$Configs = @('Debug', 'Release')
$Tar = Join-Path $env:SystemRoot 'System32\tar.exe'

foreach ($dir in @($Work, $Downloads, $Sources, $Builds, $ToolsDir, $Stamps, $Logs)) {
	if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
}

function Say([string]$text) { Write-Host "[deps] $text" }

function Get-Sha256([string]$path) {
	return (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLowerInvariant()
}

function Get-TextSha256([string]$text) {
	$sha = [System.Security.Cryptography.SHA256]::Create()
	$bytes = $sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($text))
	return ([BitConverter]::ToString($bytes) -replace '-', '').ToLowerInvariant()
}

# Runs a native command, logs its output to .deps/logs/<log>.log and throws with the log tail on a non-zero exit code.
function Invoke-Native([string]$log, [string]$exe, [string[]]$arguments, [string]$cwd = $null) {
	$logFile = Join-Path $Logs "$log.log"
	$previous = $ErrorActionPreference
	$ErrorActionPreference = 'Continue'
	if ($cwd) { Push-Location $cwd }
	try {
		"> $exe $($arguments -join ' ')" | Add-Content -LiteralPath $logFile
		& $exe @arguments 2>&1 | ForEach-Object { "$_" } | Add-Content -LiteralPath $logFile
		$code = $LASTEXITCODE
	} finally {
		if ($cwd) { Pop-Location }
		$ErrorActionPreference = $previous
	}
	if ($code -ne 0) {
		Write-Host "---- last lines of $logFile ----"
		Get-Content -LiteralPath $logFile -Tail 60 | ForEach-Object { Write-Host $_ }
		throw "'$exe' failed with exit code $code (see $logFile)"
	}
}

function Get-Download($entry) {
	$name = [IO.Path]::GetFileName(([Uri]$entry.url).AbsolutePath)
	if ($name -eq 'download') { $name = "$($entry.name)-$($entry.version).zip" }
	$target = Join-Path $Downloads "$($entry.name)-$($entry.version)-$name"
	if ((Test-Path $target) -and $entry.sha256 -and ((Get-Sha256 $target) -eq $entry.sha256)) { return $target }
	Say "Downloading $($entry.url)"
	$partial = "$target.partial"
	& curl.exe -L --fail --silent --show-error --retry 3 -o $partial $entry.url
	if ($LASTEXITCODE -ne 0) { throw "Download failed: $($entry.url)" }
	Move-Item -LiteralPath $partial -Destination $target -Force
	$actual = Get-Sha256 $target
	if ($Pin) { return $target }
	if (-not $entry.sha256) { throw "Entry '$($entry.name)' has no sha256. Run Setup-Dependencies.ps1 -Pin." }
	if ($actual -ne $entry.sha256) {
		Remove-Item -LiteralPath $target -Force
		throw "sha256 mismatch for $($entry.url): expected $($entry.sha256), got $actual"
	}
	return $target
}

# Extracts an archive and returns the directory that holds the sources (a single top-level folder is stripped).
function Expand-Source($entry, [string]$archive) {
	$dest = Join-Path $Sources "$($entry.name)-$($entry.version)"
	if (Test-Path $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
	$temp = "$dest.tmp"
	if (Test-Path $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
	New-Item -ItemType Directory -Path $temp | Out-Null
	Invoke-Native "$($entry.name)" $Tar @('-xf', $archive, '-C', $temp)
	$children = @(Get-ChildItem -LiteralPath $temp)
	if ($children.Count -eq 1 -and $children[0].PSIsContainer) {
		Move-Item -LiteralPath $children[0].FullName -Destination $dest
		Remove-Item -LiteralPath $temp -Recurse -Force
	} else {
		Move-Item -LiteralPath $temp -Destination $dest
	}
	return $dest
}

# ---- Visual Studio environment -----------------------------------------------------------------------------------

$script:VsEnvLoaded = $false
function Import-VsEnvironment {
	if ($script:VsEnvLoaded) { return }
	$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
	if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found: install Visual Studio with the C++ workload.' }
	$install = & $vswhere -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
	if (-not $install) { throw 'No Visual Studio with the C++ x64 tools was found.' }
	$vcvars = Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat'
	if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found in $install" }
	Say "Using $install"
	$envScript = Join-Path $Work 'vsenv.cmd'
	[IO.File]::WriteAllText($envScript, "@echo off`r`ncall `"$vcvars`" >nul`r`nset`r`n")
	$lines = & cmd.exe /c $envScript
	foreach ($line in $lines) {
		$index = $line.IndexOf('=')
		if ($index -gt 0) { [Environment]::SetEnvironmentVariable($line.Substring(0, $index), $line.Substring($index + 1), 'Process') }
	}
	$script:VsEnvLoaded = $true
}

# ---- Hermetic tools ----------------------------------------------------------------------------------------------

$script:Entries = @()
function Get-ToolEntry([string]$name) { return $script:Entries | Where-Object { $_.name -eq $name -and $_.kind -eq 'tool' } | Select-Object -First 1 }

function Install-Tool([string]$name) {
	$entry = Get-ToolEntry $name
	$dir = Join-Path $ToolsDir "$name-$($entry.version)"
	if (-not (Test-Path (Join-Path $dir '.ok'))) {
		$archive = Get-Download $entry
		if (Test-Path $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
		New-Item -ItemType Directory -Path $dir | Out-Null
		Invoke-Native "tool-$name" $Tar @('-xf', $archive, '-C', $dir)
		'ok' | Set-Content -LiteralPath (Join-Path $dir '.ok')
	}
	return $dir
}

function Get-CMake {
	$dir = Install-Tool 'cmake'
	return (Get-ChildItem -LiteralPath $dir -Recurse -Filter cmake.exe | Select-Object -First 1).FullName
}

function Get-Ninja {
	$dir = Install-Tool 'ninja'
	return (Get-ChildItem -LiteralPath $dir -Recurse -Filter ninja.exe | Select-Object -First 1).FullName
}

# ---- Staging helpers ---------------------------------------------------------------------------------------------

function Copy-Headers($rules, [string]$sourceDir, [string]$buildDir) {
	foreach ($rule in $rules) {
		$from = [string]$rule.from
		if ($from.StartsWith('@build/')) { $from = Join-Path $buildDir $from.Substring(7) } else { $from = Join-Path $sourceDir $from }
		$to = Join-Path $DepsDir ([string]$rule.to)
		if (-not (Test-Path $from)) {
			if ($rule.optional) { continue }
			throw "Header source not found: $from"
		}
		if (-not (Test-Path $to) -and (Get-Item $from).PSIsContainer) { New-Item -ItemType Directory -Path $to -Force | Out-Null }
		if (-not (Get-Item $from).PSIsContainer) {
			if (-not (Test-Path $to)) { New-Item -ItemType Directory -Path $to -Force | Out-Null }
			Copy-Item -LiteralPath $from -Destination $to -Force
			continue
		}
		$patterns = @('*.h', '*.hpp', '*.inl')
		if ($rule.include) { $patterns = @($rule.include) }
		if ($rule.recurse) {
			# Keeps the folder structure below $from.
			foreach ($file in Get-ChildItem -LiteralPath $from -Recurse -File -Include $patterns) {
				$relative = $file.FullName.Substring($from.Length).TrimStart('\')
				$destination = Join-Path $to $relative
				$parent = Split-Path -Parent $destination
				if (-not (Test-Path $parent)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
				Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
			}
		} else {
			foreach ($pattern in $patterns) {
				foreach ($file in Get-ChildItem -LiteralPath $from -File -Filter $pattern) {
					Copy-Item -LiteralPath $file.FullName -Destination $to -Force
				}
			}
		}
	}
}

function Copy-Output([string]$buildDir, $output, [string]$config) {
	$names = @($output.find)
	$found = $null
	foreach ($name in $names) {
		$found = Get-ChildItem -LiteralPath $buildDir -Recurse -File -Filter $name -ErrorAction SilentlyContinue | Sort-Object { $_.FullName.Length } | Select-Object -First 1
		if ($found) { break }
	}
	if (-not $found) {
		if ($output.optional) { return }
		throw "Build output not found in ${buildDir}: $($names -join ', ')"
	}
	$as = if ($output.as) { [string]$output.as } else { $found.Name }
	$targetDir = Join-Path $LibsDir $config
	if (-not (Test-Path $targetDir)) { New-Item -ItemType Directory -Path $targetDir -Force | Out-Null }
	Copy-Item -LiteralPath $found.FullName -Destination (Join-Path $targetDir $as) -Force
}

# ---- Recipes -----------------------------------------------------------------------------------------------------

# Text replacements in the extracted sources (exact strings, LF line endings; the sources come from pinned archives).
function Apply-Patches($entry, [string]$source) {
	foreach ($patch in $entry.patches) {
		$file = Join-Path $source ([string]$patch.file)
		$content = [IO.File]::ReadAllText($file).Replace("`r`n", "`n")
		if (-not $content.Contains([string]$patch.find)) { throw "Patch for $($entry.name) does not apply: '$($patch.find)' not found in $($patch.file)" }
		[IO.File]::WriteAllText($file, $content.Replace([string]$patch.find, [string]$patch.replace))
	}
}

function Build-CMake($entry) {
	Import-VsEnvironment
	$cmake = Get-CMake
	$ninja = Get-Ninja
	$archive = Get-Download $entry
	$source = Expand-Source $entry $archive
	Apply-Patches $entry $source
	$sourceDir = if ($entry.sourceDir) { Join-Path $source $entry.sourceDir } else { $source }
	$lastBuild = $null
	foreach ($config in $Configs) {
		$build = Join-Path $Builds "$($entry.name)-$config"
		if (Test-Path $build) { Remove-Item -LiteralPath $build -Recurse -Force }
		$libs = Join-Path $LibsDir $config
		$arguments = @('-S', $sourceDir, '-B', $build, '-G', 'Ninja', "-DCMAKE_BUILD_TYPE=$config", "-DCMAKE_MAKE_PROGRAM=$ninja", '-DCMAKE_POLICY_VERSION_MINIMUM=3.5')
		foreach ($argument in $entry.cmakeArgs) {
			$arguments += ([string]$argument).Replace('{deps}', $DepsDir).Replace('{libs}', $libs).Replace('{config}', $config)
		}
		Say "Configuring $($entry.name) ($config)"
		Invoke-Native "$($entry.name)-$config" $cmake $arguments
		Say "Building $($entry.name) ($config)"
		$buildArguments = @('--build', $build, '--target') + @($entry.targets)
		Invoke-Native "$($entry.name)-$config" $cmake $buildArguments
		foreach ($output in $entry.outputs) { Copy-Output $build $output $config }
		$lastBuild = $build
	}
	Copy-Headers $entry.headers $source $lastBuild
}

function Build-LuaJit($entry) {
	Import-VsEnvironment
	$archive = Get-Download $entry
	$source = Expand-Source $entry $archive
	Apply-Patches $entry $source
	foreach ($config in $Configs) {
		$build = Join-Path $Builds "$($entry.name)-$config"
		if (Test-Path $build) { Remove-Item -LiteralPath $build -Recurse -Force }
		Copy-Item -LiteralPath $source -Destination $build -Recurse
		$src = Join-Path $build 'src'
		Say "Building LuaJIT ($config)"
		$flags = if ($config -eq 'Debug') { @('debug') } else { @() }
		Invoke-Native "$($entry.name)-$config" 'cmd.exe' (@('/c', 'msvcbuild.bat') + $flags) $src
		$targetDir = Join-Path $LibsDir $config
		if (-not (Test-Path $targetDir)) { New-Item -ItemType Directory -Path $targetDir -Force | Out-Null }
		foreach ($file in @('lua51.dll', 'lua51.lib', 'lua51.pdb')) {
			$path = Join-Path $src $file
			if (Test-Path $path) { Copy-Item -LiteralPath $path -Destination $targetDir -Force }
			elseif ($file -ne 'lua51.pdb') { throw "LuaJIT did not produce $file" }
		}
	}
	Copy-Headers $entry.headers $source $source
}

function Copy-HeaderOnly($entry) {
	$archive = Get-Download $entry
	$source = Expand-Source $entry $archive
	Copy-Headers $entry.headers $source $source
	if ($entry.note) {
		$noteDir = Join-Path $DepsDir ([string]$entry.headers[0].to)
		[IO.File]::WriteAllText((Join-Path $noteDir 'SOURCE.txt'), $entry.note + "`n")
	}
}

function Get-GameDirectory {
	$libraries = @()
	$steam = $null
	foreach ($key in @('HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam')) {
		$item = Get-ItemProperty -Path $key -ErrorAction SilentlyContinue
		if ($item) {
			if ($item.SteamPath) { $steam = $item.SteamPath } elseif ($item.InstallPath) { $steam = $item.InstallPath }
			if ($steam) { break }
		}
	}
	if (-not $steam) { throw 'Steam is not installed (no registry entry): FreeImage.dll is taken from the Scrap Mechanic install.' }
	$libraries += $steam
	$vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
	if (Test-Path $vdf) {
		foreach ($match in [regex]::Matches((Get-Content -Raw -LiteralPath $vdf), '"path"\s+"([^"]+)"')) {
			$libraries += $match.Groups[1].Value.Replace('\\', '\')
		}
	}
	foreach ($library in $libraries) {
		$game = Join-Path $library 'steamapps\common\Scrap Mechanic'
		if (Test-Path (Join-Path $game 'Release\FreeImage.dll')) { return $game }
	}
	throw 'Scrap Mechanic was not found in any Steam library: FreeImage.dll is taken from its install.'
}

function Build-FreeImage($entry) {
	Import-VsEnvironment
	$game = Get-GameDirectory
	$dll = Join-Path $game 'Release\FreeImage.dll'
	$actual = Get-Sha256 $dll
	if ($actual -ne $entry.gameDllSha256) {
		Write-Warning "FreeImage.dll of the game differs from the one this editor was developed against (sha256 $actual). The game was updated; the editor still links against the new file."
	}
	$archive = Get-Download $entry
	$source = Expand-Source $entry $archive
	$header = Get-ChildItem -LiteralPath $source -Recurse -Filter FreeImage.h | Select-Object -First 1
	if (-not $header) { throw 'FreeImage.h not found in the FreeImage source archive.' }
	$headerDir = Join-Path $DepsDir 'FreeImage'
	if (-not (Test-Path $headerDir)) { New-Item -ItemType Directory -Path $headerDir | Out-Null }
	Copy-Item -LiteralPath $header.FullName -Destination $headerDir -Force
	if (-not (Test-Path $LibsDir)) { New-Item -ItemType Directory -Path $LibsDir | Out-Null }
	Copy-Item -LiteralPath $dll -Destination (Join-Path $LibsDir 'FreeImage.dll') -Force

	# An import library from the exports of the DLL: dumpbin /exports -> .def -> lib /def.
	$exports = & dumpbin.exe /nologo /exports $dll
	$names = New-Object System.Collections.Generic.List[string]
	$inTable = $false
	foreach ($line in $exports) {
		if ($line -match '^\s+ordinal\s+hint\s+RVA\s+name') { $inTable = $true; continue }
		if ($inTable) {
			if ($line -match '^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)') { $names.Add($Matches[1]) }
			elseif ($line -match '^\s+Summary') { break }
		}
	}
	if ($names.Count -eq 0) { throw 'dumpbin found no exports in FreeImage.dll.' }
	$def = Join-Path $Builds 'FreeImage.def'
	(@('LIBRARY FreeImage', 'EXPORTS') + $names) | Set-Content -LiteralPath $def -Encoding ASCII
	Invoke-Native 'freeimage' 'lib.exe' @('/nologo', "/def:$def", '/machine:x64', "/out:$(Join-Path $LibsDir 'FreeImage.lib')")
}

function Build-Qt($entry) {
	$python = Get-Command python.exe -ErrorAction SilentlyContinue
	if (-not $python) { throw 'Python 3 is required on PATH to install Qt (aqtinstall).' }
	$venv = Join-Path $Work 'venv'
	$venvPython = Join-Path $venv 'Scripts\python.exe'
	if (-not (Test-Path $venvPython)) {
		Say 'Creating the aqtinstall virtual environment'
		Invoke-Native 'qt' $python.Source @('-m', 'venv', $venv)
	}
	Invoke-Native 'qt' $venvPython @('-m', 'pip', 'install', '--quiet', "aqtinstall==$($entry.aqtVersion)")
	$qtRoot = Join-Path $Work 'qt'
	$prefix = Join-Path $qtRoot "$($entry.version)\msvc2022_64"
	if (-not (Test-Path (Join-Path $prefix 'bin\Qt6Core.dll'))) {
		Say "Installing Qt $($entry.version) (download, about 200 MB)"
		Invoke-Native 'qt' $venvPython @('-m', 'aqt', 'install-qt', 'windows', 'desktop', $entry.version, $entry.arch, '-O', $qtRoot)
	}
	if (-not (Test-Path $prefix)) { throw "Qt was not installed to $prefix" }

	$include = Join-Path $DepsDir 'Qt\include'
	if (Test-Path $include) { Remove-Item -LiteralPath $include -Recurse -Force }
	New-Item -ItemType Directory -Path $include -Force | Out-Null
	foreach ($module in @('QtCore', 'QtGui', 'QtWidgets')) {
		Copy-Item -LiteralPath (Join-Path $prefix "include\$module") -Destination (Join-Path $include $module) -Recurse -Force
	}
	$toolsDir = Join-Path $DepsDir 'Qt\tools'
	if (-not (Test-Path $toolsDir)) { New-Item -ItemType Directory -Path $toolsDir -Force | Out-Null }
	$moc = @((Join-Path $prefix 'bin\moc.exe'), (Join-Path $prefix 'libexec\moc.exe')) | Where-Object { Test-Path $_ } | Select-Object -First 1
	if (-not $moc) { throw 'moc.exe not found in the Qt install.' }
	Copy-Item -LiteralPath $moc -Destination $toolsDir -Force

	foreach ($config in $Configs) {
		$suffix = if ($config -eq 'Debug') { 'd' } else { '' }
		$target = Join-Path $LibsDir $config
		foreach ($sub in @('', 'platforms', 'imageformats')) {
			$dir = Join-Path $target $sub
			if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
		}
		foreach ($module in @('Core', 'Gui', 'Widgets')) {
			Copy-Item -LiteralPath (Join-Path $prefix "lib\Qt6$module$suffix.lib") -Destination $target -Force
			Copy-Item -LiteralPath (Join-Path $prefix "bin\Qt6$module$suffix.dll") -Destination $target -Force
		}
		Copy-Item -LiteralPath (Join-Path $prefix "plugins\platforms\qwindows$suffix.dll") -Destination (Join-Path $target 'platforms') -Force
		Copy-Item -LiteralPath (Join-Path $prefix "plugins\imageformats\qjpeg$suffix.dll") -Destination (Join-Path $target 'imageformats') -Force
	}
}

# A path without spaces (make and the MSYS2 shell cannot handle them): the directory itself, or a junction to it.
function Get-SpacelessPath([string]$path) {
	if ($path -notmatch '\s') { return $path }
	$hash = (Get-TextSha256 $path).Substring(0, 8)
	$link = Join-Path $env:LOCALAPPDATA "rge-deps-$hash"
	if (-not (Test-Path $link)) {
		Invoke-Native 'junction' 'cmd.exe' @('/c', 'mklink', '/J', $link, $path)
	}
	return $link
}

function Build-FFmpeg($entry) {
	Import-VsEnvironment
	$work = Join-Path $Work 'ffmpeg-work'
	if (-not (Test-Path $work)) { New-Item -ItemType Directory -Path $work | Out-Null }
	$shortWork = Get-SpacelessPath $work

	# MSYS2 base (pinned tarball) with the build tools of the FFmpeg MSVC recipe.
	$msysEntry = Get-ToolEntry 'msys2'
	$msysArchive = Get-Download $msysEntry
	$msysRoot = Join-Path $shortWork "msys64-$($msysEntry.version)"
	if (-not (Test-Path (Join-Path $msysRoot '.ok'))) {
		Say 'Extracting MSYS2'
		$temp = Join-Path $shortWork 'msys-extract'
		if (Test-Path $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
		New-Item -ItemType Directory -Path $temp | Out-Null
		$previous = $ErrorActionPreference
		$ErrorActionPreference = 'Continue'
		& $Tar -xf $msysArchive -C $temp 2>&1 | Out-Null   # symlink warnings are harmless
		$ErrorActionPreference = $previous
		if (-not (Test-Path (Join-Path $temp 'msys64\usr\bin\bash.exe'))) { throw 'MSYS2 extraction failed.' }
		if (Test-Path $msysRoot) { Remove-Item -LiteralPath $msysRoot -Recurse -Force }
		Move-Item -LiteralPath (Join-Path $temp 'msys64') -Destination $msysRoot
		Remove-Item -LiteralPath $temp -Recurse -Force
		'ok' | Set-Content -LiteralPath (Join-Path $msysRoot '.ok')
	}
	$bash = Join-Path $msysRoot 'usr\bin\bash.exe'
	$env:MSYSTEM = 'MSYS'
	$env:MSYS2_PATH_TYPE = 'inherit'
	$env:CHERE_INVOKING = '1'

	if (-not (Test-Path (Join-Path $msysRoot '.tools-ok'))) {
		Say 'Installing make, nasm, diffutils, pkgconf in MSYS2'
		$setup = @(
			'set -e',
			'pacman-key --init',
			'pacman-key --populate msys2',
			'pacman --noconfirm --needed -S make nasm diffutils pkgconf',
			'if [ -f /usr/bin/link.exe ]; then mv /usr/bin/link.exe /usr/bin/link.exe.msys; fi'
		) -join "`n"
		$setupFile = Join-Path $shortWork 'msys-setup.sh'
		[IO.File]::WriteAllText($setupFile, $setup + "`n")
		Invoke-Native 'ffmpeg' $bash @('-l', $setupFile)
		'ok' | Set-Content -LiteralPath (Join-Path $msysRoot '.tools-ok')
	}

	$archive = Get-Download $entry
	$source = Join-Path $shortWork "ffmpeg-$($entry.version)"
	if (Test-Path $source) { Remove-Item -LiteralPath $source -Recurse -Force }
	$temp = Join-Path $shortWork 'ffmpeg-extract'
	if (Test-Path $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
	New-Item -ItemType Directory -Path $temp | Out-Null
	Invoke-Native 'ffmpeg' $Tar @('-xf', $archive, '-C', $temp)
	Move-Item -LiteralPath (Get-ChildItem -LiteralPath $temp | Select-Object -First 1).FullName -Destination $source
	Remove-Item -LiteralPath $temp -Recurse -Force

	$buildDir = Join-Path $shortWork 'ffmpeg-build'
	$install = Join-Path $shortWork 'ffmpeg-install'
	foreach ($dir in @($buildDir, $install)) {
		if (Test-Path $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
		New-Item -ItemType Directory -Path $dir | Out-Null
	}
	$jobs = [Environment]::ProcessorCount
	$configure = ($entry.configure -join ' ')
	$script = @(
		'set -e',
		('SRC=$(cygpath -u "' + $source + '")'),
		('INST=$(cygpath -u "' + $install + '")'),
		('cd "$(cygpath -u "' + $buildDir + '")"'),
		('"$SRC/configure" --prefix="$INST" ' + $configure),
		"make -j$jobs",
		'make install'
	) -join "`n"
	$scriptFile = Join-Path $shortWork 'ffmpeg-build.sh'
	[IO.File]::WriteAllText($scriptFile, $script + "`n")
	Say 'Configuring and building FFmpeg (this takes a while)'
	Invoke-Native 'ffmpeg' $bash @('-l', $scriptFile)

	foreach ($config in $Configs) {
		$target = Join-Path $LibsDir $config
		if (-not (Test-Path $target)) { New-Item -ItemType Directory -Path $target -Force | Out-Null }
		foreach ($library in $entry.libraries) {
			$dll = Get-ChildItem -LiteralPath (Join-Path $install 'bin') -Filter "$library-*.dll" | Select-Object -First 1
			if (-not $dll) { throw "FFmpeg produced no DLL for $library" }
			Copy-Item -LiteralPath $dll.FullName -Destination $target -Force
			$lib = Join-Path $install "bin\$library.lib"
			if (-not (Test-Path $lib)) { $lib = Join-Path $install "lib\$library.lib" }
			if (-not (Test-Path $lib)) { throw "FFmpeg produced no import library for $library" }
			Copy-Item -LiteralPath $lib -Destination $target -Force
		}
	}
	$ffmpegHeaders = Join-Path $DepsDir 'FFmpeg'
	if (Test-Path $ffmpegHeaders) { Remove-Item -LiteralPath $ffmpegHeaders -Recurse -Force }
	New-Item -ItemType Directory -Path $ffmpegHeaders | Out-Null
	foreach ($library in $entry.libraries) {
		Copy-Item -LiteralPath (Join-Path $install "include\lib$library") -Destination (Join-Path $ffmpegHeaders "lib$library") -Recurse -Force
	}
	# libavutil headers are included by every other library; swresample lives in libswresample.
}

function Test-Vendored($entry) {
	if (-not (Test-Path (Join-Path $LibsDir 'steam_api64.dll')) -or -not (Test-Path (Join-Path $DepsDir 'steam\steam_api.h'))) {
		throw 'The Steamworks SDK files are missing: restore ReGuiEditor/Dependencies/steam and Libraries/steam_api64.* from git.'
	}
}

# ---- Main --------------------------------------------------------------------------------------------------------

$manifestText = Get-Content -Raw -LiteralPath $ManifestPath
$script:Entries = @()
foreach ($parsed in (ConvertFrom-Json $manifestText)) { $script:Entries += $parsed }

if ($Pin) {
	foreach ($entry in $script:Entries) {
		if (-not $entry.url -or $entry.sha256) { continue }
		if ($Only.Count -gt 0 -and $Only -notcontains $entry.name) { continue }
		$archive = Get-Download $entry
		$hash = Get-Sha256 $archive
		Say "$($entry.name): $hash"
		$pattern = '("url":\s*"' + [regex]::Escape(([string]$entry.url)) + '",\s*"sha256":\s*)""'
		$manifestText = [regex]::Replace($manifestText, $pattern, ('${1}"' + $hash + '"'))
	}
	[IO.File]::WriteAllText($ManifestPath, $manifestText)
	return
}

$started = Get-Date
$processed = 0
foreach ($entry in $script:Entries) {
	if ($entry.kind -eq 'tool') { continue }
	if ($Only.Count -gt 0 -and $Only -notcontains $entry.name) { continue }
	$entryJson = $entry | ConvertTo-Json -Depth 20 -Compress
	$stamp = Join-Path $Stamps ("{0}-{1}-{2}.ok" -f $entry.name, $entry.version, (Get-TextSha256 $entryJson))
	$forced = $Force -contains $entry.name
	if ((Test-Path $stamp) -and -not $forced) { continue }

	Say "== $($entry.name) $($entry.version) ($($entry.kind))"
	Get-ChildItem -LiteralPath $Stamps -Filter "$($entry.name)-*.ok" | Remove-Item -Force
	switch ($entry.kind) {
		'cmake' { Build-CMake $entry }
		'luajit' { Build-LuaJit $entry }
		'ffmpeg-msys2' { Build-FFmpeg $entry }
		'aqt' { Build-Qt $entry }
		'header-only' { Copy-HeaderOnly $entry }
		'game-file' { Build-FreeImage $entry }
		'vendored' { Test-Vendored $entry }
		default { throw "Unknown kind '$($entry.kind)' for $($entry.name)" }
	}
	'ok' | Set-Content -LiteralPath $stamp
	$processed++
}
if ($processed -gt 0) { Say ("Done in {0:N0} s" -f ((Get-Date) - $started).TotalSeconds) }
