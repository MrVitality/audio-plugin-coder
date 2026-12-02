# webview-005: Could NOT find WebView2

**Status:** SOLVED (2026-12-02) · **Category:** webview / build

## Symptoms
```
CMake Error at .../FindPackageHandleStandardArgs.cmake:290 (message):
  Could NOT find WebView2 (missing: WebView2_include_dir WebView2_library)
  _tools/JUCE/extras/Build/CMake/FindWebView2.cmake:80
  plugins/<AnyWebViewPlugin>/CMakeLists.txt (juce_add_plugin)
```

## Root Cause
`juce_add_plugin(... NEEDS_WEBVIEW2 TRUE)` calls `find_package(WebView2 REQUIRED)`. JUCE's `FindWebView2.cmake` looks
**only** in `%USERPROFILE%\AppData\Local\PackageManagement\NuGet\Packages\*Microsoft.Web.WebView2*`
(or `-DJUCE_WEBVIEW2_PACKAGE_LOCATION=<dir>`). It needs `build/native/include/WebView2.h` and
`build/native/x64/WebView2LoaderStatic.lib`. An SDK unpacked into `build\packages`, or a `WEBVIEW2_PATH`
environment variable, is not used. Anything inside `build\` is also deleted by clean builds.

## Solution
`scripts/install-webview2-sdk.ps1` downloads `Microsoft.Web.WebView2` 1.0.3485.44 (the version JUCE 8 recommends)
from `api.nuget.org` and extracts it into the folder above. It does nothing if a package is already there.
`build-and-install.ps1` runs it automatically on Windows before configuring.

Manual run:
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install-webview2-sdk.ps1
```

## Verification
`Test-Path "$env:USERPROFILE\AppData\Local\PackageManagement\NuGet\Packages\Microsoft.Web.WebView2.1.0.3485.44\build\native\include\WebView2.h"` returns `True`, and configure gets past `juce_add_plugin`.
