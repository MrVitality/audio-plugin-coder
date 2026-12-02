$ErrorActionPreference = "Stop"
$RootPath = (Get-Item "$PSScriptRoot\..").FullName
$BuildDir = "$RootPath\build"
$PackagesDir = "$BuildDir\packages"
$NuGetExe = "$BuildDir\nuget.exe"

# Download NuGet if needed
if (-not (Test-Path $NuGetExe)) {
    New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
    Write-Host "Downloading NuGet..." -ForegroundColor Yellow
    Invoke-WebRequest -Uri "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe" -OutFile $NuGetExe
}

# Install WebView2 SDK
Write-Host "Installing WebView2 SDK..." -ForegroundColor Yellow
& $NuGetExe install Microsoft.Web.WebView2 -Version 1.0.2535.41 -OutputDirectory $PackagesDir

# Set environment variable for CMake to find it
$WebView2Path = Get-ChildItem -Path $PackagesDir -Directory -Filter "Microsoft.Web.WebView2*" | Select-Object -First 1
if ($WebView2Path) {
    Write-Host "WebView2 SDK installed at: $($WebView2Path.FullName)" -ForegroundColor Green
    Write-Host "Setting WEBVIEW2_PATH environment variable..." -ForegroundColor Yellow
    [System.Environment]::SetEnvironmentVariable("WEBVIEW2_PATH", $WebView2Path.FullName, "User")
    $env:WEBVIEW2_PATH = $WebView2Path.FullName
    Write-Host "Done!" -ForegroundColor Green
} else {
    Write-Error "WebView2 SDK installation failed"
}
