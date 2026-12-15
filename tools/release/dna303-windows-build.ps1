# Builds the DNA-303 Windows installer (a setup .exe) on a Windows PC, in one go.
#
# Needs, installed once:  Visual Studio 2022 (or its Build Tools) with "Desktop development with C++",
#                         Git for Windows, CMake (comes with Visual Studio), and Inno Setup 6.
# Run from a PowerShell window, from anywhere:
#   powershell -ExecutionPolicy Bypass -File tools\release\dna303-windows-build.ps1
# To use the same JUCE as the Mac build, add:  -JuceCommit <the commit from third_party/JUCE on the Mac>
#
# The finished installer lands in the dist folder (DNA-303-<version>-windows-setup.exe).
param([string] $JuceCommit = "")
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path "$PSScriptRoot/../..").Path
Set-Location $root

function Need($cmd, $hint) {
	if (-not (Get-Command $cmd -ErrorAction SilentlyContinue)) { throw "$cmd was not found. $hint" }
}
Need git "Install Git for Windows from https://git-scm.com/download/win and open a new PowerShell window."
Need cmake "Install Visual Studio 2022 with 'Desktop development with C++' (it includes CMake), or CMake from https://cmake.org/download/."
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { throw "Inno Setup 6 was not found. Install it from https://jrsoftware.org/isdl.php (the default folder)." }

# JUCE: not part of the source pack, it comes from GitHub.
if (-not (Test-Path "third_party/JUCE/CMakeLists.txt")) {
	if ($JuceCommit) {
		git clone https://github.com/juce-framework/JUCE.git third_party/JUCE
		if ($LASTEXITCODE) { throw "could not download JUCE" }
		git -C third_party/JUCE checkout $JuceCommit
		if ($LASTEXITCODE) { throw "could not switch JUCE to $JuceCommit" }
	} else {
		git clone --depth 1 https://github.com/juce-framework/JUCE.git third_party/JUCE
		if ($LASTEXITCODE) { throw "could not download JUCE" }
	}
}

cmake -S . -B build/release-win -G "Visual Studio 17 2022" -A x64 -DLEMUS_MACHINES=tb303 -DLEMUS_COPY_PLUGINS=OFF
if ($LASTEXITCODE) { throw "cmake configure failed" }
cmake --build build/release-win --config Release --parallel --target plugin_tb303_VST3 plugin_tb303_Standalone
if ($LASTEXITCODE) { throw "the build failed" }

& "$root/tools/release/windows.ps1" -Build build/release-win
if ($LASTEXITCODE) { throw "windows.ps1 failed" }
$zip = Get-ChildItem "$root/dist/*-windows.zip" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
$stageRoot = "$root/build/release-win/installer-stage"
if (Test-Path $stageRoot) { Remove-Item -Recurse -Force $stageRoot }
Expand-Archive $zip.FullName -DestinationPath $stageRoot
$dir = (Get-ChildItem $stageRoot -Directory | Select-Object -First 1).FullName
$version = ($zip.BaseName -replace '^ro-mono-303-', '' -replace '-windows$', '')

& $iscc "/DAppVersion=$version" "/DStageDir=$dir" "/DOutDir=$root\dist" "/DPresetsDir=$root\presets\tb303" "$root\tools\release\dna303.iss"
if ($LASTEXITCODE) { throw "Inno Setup failed" }

Write-Output ""
Write-Output "Done. Your installer is in: $root\dist"
Get-ChildItem "$root/dist/*.exe" | ForEach-Object { Write-Output $_.FullName }
