<#
.SYNOPSIS
    APC Master Builder with Enhanced Error Detection and Testing
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$PluginName,
    [switch]$NoInstall,
    [switch]$SkipTests,
    [switch]$Strict,
    # e.g. "Visual Studio 17 2022". Default: newest Visual Studio with C++ tools (via vswhere).
    [string]$Generator = ""
)

$ErrorActionPreference = "Stop"

# Import required modules
. "$PSScriptRoot\state-management.ps1"
. "$PSScriptRoot\error-detection.ps1"
. "$PSScriptRoot\terminal-monitoring.ps1"
. "$PSScriptRoot\pluginval-integration.ps1"

$RootPath = (Get-Item "$PSScriptRoot\..").FullName
$BuildDir = "$RootPath\build"
$StatusJson = Join-Path $RootPath "plugins\$PluginName\status.json"
$UseVisage = $false
# A first build compiles all of JUCE (with LTO); the monitor default of 300 s is too short for that.
$BuildTimeoutSeconds = 1800

# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------
function Get-VsGenerator([string]$Override) {
    if ($Override) { return $Override }
    $pf86 = ${env:ProgramFiles(x86)}
    $vswhere = if ($pf86) { Join-Path $pf86 "Microsoft Visual Studio\Installer\vswhere.exe" } else { "" }
    if ($vswhere -and (Test-Path $vswhere)) {
        $ver = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
        $major = if ($ver) { [int](("$ver" -split '\.')[0]) } else { 0 }
        switch ($major) {
            18 { return "Visual Studio 18 2026" }
            17 { return "Visual Studio 17 2022" }
            16 { return "Visual Studio 16 2019" }
        }
    }
    # Fallback without vswhere: prefer VS 2026 if this CMake knows its generator.
    $cmakeHelp = cmake --help 2>&1 | Out-String
    if ($cmakeHelp -match "Visual Studio 18 2026") {
        Write-Warning "vswhere not found; assuming Visual Studio 2026 (override with -Generator if wrong)."
        return "Visual Studio 18 2026"
    }
    Write-Warning "Could not detect Visual Studio with C++ tools; defaulting to Visual Studio 17 2022."
    return "Visual Studio 17 2022"
}

# JUCE configures its helper tool (juceaide) in a nested build folder with its own CMakeCache.txt,
# which "--fresh" does not reset. A cache made by a different generator makes that step fail,
# so wipe the build folder whenever any cache in it was made by another generator.
function Clear-StaleBuildDir([string]$BuildDir, [string]$Generator) {
    if (-not (Test-Path $BuildDir)) { return }
    $caches = Get-ChildItem -Path $BuildDir -Filter CMakeCache.txt -Recurse -Depth 4 -ErrorAction SilentlyContinue
    foreach ($cache in $caches) {
        $line = Select-String -Path $cache.FullName -Pattern '^CMAKE_GENERATOR:INTERNAL=(.*)$' | Select-Object -First 1
        if ($line -and $line.Matches[0].Groups[1].Value -ne $Generator) {
            Write-Host "Build folder was made with '$($line.Matches[0].Groups[1].Value)'; clearing it for '$Generator'..." -ForegroundColor Yellow
            Remove-Item -Path $BuildDir -Recurse -Force
            return
        }
    }
}

# Runs a configure/build step. On failure: try a documented fix from known-issues.yaml once,
# then log a new issue and stop.
function Invoke-StepWithRecovery([string]$Name, [string]$Command) {
    $result = Invoke-MonitoredCommand -Command $Command -ShowOutput -TimeoutSeconds $BuildTimeoutSeconds
    if ($result.ExitCode -eq 0) { return $result }

    Write-Host "$Name failed (exit code $($result.ExitCode))" -ForegroundColor Red
    if ($result.Errors.Count -gt 0) {
        $knownIssue = Find-KnownIssue -Errors $result.Errors
        if ($knownIssue) {
            Write-Host "Known issue detected: $($knownIssue.Title)" -ForegroundColor Cyan
            Apply-KnownSolution -Issue $knownIssue
            $result = Invoke-MonitoredCommand -Command $Command -ShowOutput -TimeoutSeconds $BuildTimeoutSeconds
            if ($result.ExitCode -eq 0) { return $result }
        }
        try { New-IssueFromError -Errors $result.Errors -BuildOutput $result.Output }
        catch { Write-Warning "Could not log the issue automatically: $($_.Exception.Message)" }
    }
    throw "$Name failed - see the output above"
}

if (Test-Path $StatusJson) {
    try {
        $state = Get-Content $StatusJson -Raw | ConvertFrom-Json
        if ($state.ui_framework -eq "visage") {
            $UseVisage = $true
        }
    } catch {
        Write-Warning "Could not read status.json; proceeding without framework hints."
    }
}

Write-Host "--- APC BUILDER: $PluginName ---" -ForegroundColor Cyan
if ($UseVisage) {
    Write-Host "Framework: visage" -ForegroundColor DarkGray
}

# Validate prerequisites
$state = Get-PluginState -PluginPath "plugins/$PluginName"
if ($state.current_phase -ne "code_complete" -and -not $SkipTests) {
    Write-Warning "Plugin implementation not marked as complete. Use -SkipTests to override."
}

# 1. Configure with error monitoring
$Generator = Get-VsGenerator -Override $Generator
Write-Host "Generator: $Generator" -ForegroundColor DarkGray
Clear-StaleBuildDir -BuildDir $BuildDir -Generator $Generator

# WebView plugins (NEEDS_WEBVIEW2) need the WebView2 SDK where JUCE looks for it. The root build
# configures every plugin, so make sure it is installed before configuring (no-op when present).
if ($env:OS -eq "Windows_NT") {
    & "$PSScriptRoot\install-webview2-sdk.ps1"
}

Write-Host "Configuring build..." -ForegroundColor Yellow
$visageFlag = if ($UseVisage) { "-DAPC_ENABLE_VISAGE:BOOL=ON" } else { "" }
$configureCommand = "cmake -S `"$RootPath`" -B `"$BuildDir`" -G `"$Generator`" -A x64 --fresh $visageFlag"
$configResult = Invoke-StepWithRecovery -Name "Configure" -Command $configureCommand

# 2. Build VST3 with error monitoring
Write-Host "Compiling VST3..." -ForegroundColor Yellow
$buildVst3Command = "cmake --build `"$BuildDir`" --config Release --target `"$($PluginName)_VST3`""
$vst3Result = Invoke-StepWithRecovery -Name "VST3 build" -Command $buildVst3Command

# 3. Build Standalone with error monitoring
Write-Host "Compiling Standalone..." -ForegroundColor Yellow
$buildStandaloneCommand = "cmake --build `"$BuildDir`" --config Release --target `"$($PluginName)_Standalone`""
$standaloneResult = Invoke-StepWithRecovery -Name "Standalone build" -Command $buildStandaloneCommand

# 4. Run PluginVal tests
if (-not $SkipTests) {
    Write-Host "Running PluginVal validation..." -ForegroundColor Yellow

    # Find the built VST3 plugin
    $vst3Path = Get-ChildItem -Path "$BuildDir" -Recurse -Filter "$PluginName.vst3" | Select-Object -First 1
    if ($vst3Path) {
        $pluginvalResult = Test-WithPluginVal -PluginPath $vst3Path.FullName -PluginName $PluginName -Strict:$Strict

        if (-not $pluginvalResult.Passed -and -not $pluginvalResult.Skipped) {
            Write-Host "PluginVal tests failed" -ForegroundColor Red
            if ($Strict) {
                throw "PluginVal validation failed in strict mode"
            } else {
                Write-Warning "PluginVal tests failed - proceeding with installation anyway"
            }
        }
    } else {
        Write-Warning "VST3 plugin not found for PluginVal testing"
    }
}

# 5. Install VST3
if (-not $NoInstall) {
    Write-Host "Installing VST3..." -ForegroundColor Yellow
    $Vst = Get-ChildItem -Path "$BuildDir" -Recurse -Filter "$($PluginName).vst3" | Select-Object -First 1
    if ($Vst) {
        $Dest = "C:\Program Files\Common Files\VST3\$($Vst.Name)"
        try {
            if (Test-Path $Dest) { Remove-Item -Path $Dest -Recurse -Force -ErrorAction SilentlyContinue }
            Copy-Item -Path $Vst.FullName -Destination $Dest -Recurse -Force
            Write-Host "INSTALLED VST3 to: $Dest" -ForegroundColor Green
        } catch {
            Write-Warning "Access Denied. Run as Admin to install VST3."
        }
    }

    # Locate Standalone
    $Exe = Get-ChildItem -Path "$BuildDir" -Recurse -Filter "$($PluginName).exe" | Select-Object -First 1
    if ($Exe) {
        Write-Host "STANDALONE built at: $($Exe.FullName)" -ForegroundColor Green

        # Add icon to standalone executable
        $IconPath = "$RootPath\plugins\$PluginName\Assets\icon.ico"
        if (Test-Path $IconPath) {
            Write-Host "Adding icon to standalone executable..." -ForegroundColor Yellow
            try {
                & "$PSScriptRoot\add-icon-to-exe.ps1" -ExePath $Exe.FullName -IconPath $IconPath
                Write-Host "[OK] Icon embedded in executable" -ForegroundColor Green
            } catch {
                Write-Warning "Failed to add icon to executable: $_"
            }
        } else {
            Write-Host "No icon found at $IconPath - skipping icon embedding" -ForegroundColor Gray
        }

        Write-Host "Tip: You can run this to bypass VST3 caching issues." -ForegroundColor Cyan
    }
}

# 6. Update build status
Update-PluginState -PluginPath "plugins/$PluginName" -Updates @{
    "validation.build_completed" = $true
    "validation.build_timestamp" = (Get-Date -Format "yyyy-MM-ddTHH:mm:ssZ")
    "validation.build_errors" = ($vst3Result.Errors + $standaloneResult.Errors).Count
}

Write-Host "Build process complete!" -ForegroundColor Green
