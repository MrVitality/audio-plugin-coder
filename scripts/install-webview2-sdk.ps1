<#
.SYNOPSIS
    Installs the Microsoft WebView2 SDK where JUCE's FindWebView2.cmake looks for it.

.DESCRIPTION
    JUCE (NEEDS_WEBVIEW2) searches %USERPROFILE%\AppData\Local\PackageManagement\NuGet\Packages
    for a *Microsoft.Web.WebView2* folder (or JUCE_WEBVIEW2_PACKAGE_LOCATION). This script downloads
    the NuGet package from nuget.org and extracts it there. No nuget.exe needed.

    Idempotent: returns immediately if a WebView2 package with WebView2.h is already installed.
    build-and-install.ps1 runs it automatically on Windows.
#>
[CmdletBinding()]
param(
    # Version recommended by JUCE 8 (see _tools/JUCE/extras/Build/CMake/FindWebView2.cmake)
    [string]$Version = "1.0.3485.44",
    [string]$PackagesDir = ""
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # the progress bar makes Invoke-WebRequest very slow in PS 5.1

if (-not $PackagesDir) {
    $PackagesDir = Join-Path $env:USERPROFILE "AppData/Local/PackageManagement/NuGet/Packages"
}

$existing = Get-ChildItem -Path $PackagesDir -Directory -Filter "*Microsoft.Web.WebView2*" -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName "build/native/include/WebView2.h") } |
    Select-Object -First 1

if ($existing) {
    Write-Host "WebView2 SDK found: $($existing.FullName)" -ForegroundColor DarkGray
    return
}

$target  = Join-Path $PackagesDir "Microsoft.Web.WebView2.$Version"
$tempZip = Join-Path ([System.IO.Path]::GetTempPath()) "Microsoft.Web.WebView2.$Version.zip"
$url     = "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$Version/microsoft.web.webview2.$Version.nupkg"

Write-Host "Installing WebView2 SDK $Version (one-time download from nuget.org)..." -ForegroundColor Yellow
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
Invoke-WebRequest -Uri $url -OutFile $tempZip -UseBasicParsing

New-Item -ItemType Directory -Force -Path $target | Out-Null
Expand-Archive -Path $tempZip -DestinationPath $target -Force
Remove-Item -Path $tempZip -Force

if (-not (Test-Path (Join-Path $target "build/native/include/WebView2.h"))) {
    throw "WebView2 SDK extraction failed: WebView2.h not found under $target"
}

Write-Host "WebView2 SDK installed: $target" -ForegroundColor Green
