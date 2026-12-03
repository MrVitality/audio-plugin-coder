# build-ps51-001: build-and-install.ps1 under Windows PowerShell 5.1

**Status:** SOLVED (2026-12-02) · **Category:** build · **Seen with:** Mania, VS 2026, Windows PowerShell 5.1

## Symptoms
- `error-detection.ps1:125 char:30 ... Missing closing '}' in statement block or type definition.`
- Or: the build stops at the first CMake line written to stderr (`NativeCommandError` at
  `terminal-monitoring.ps1` `Receive-Job`), and the real message (e.g. *Failed to configure juceaide*) is cut off.

## Root Cause
1. **Encoding.** `powershell` is Windows PowerShell 5.1, which reads BOM-less UTF-8 as Windows-1252.
   Emoji such as 📚 (F0 9F 93 9A) and ✓ (E2 9C 93) contain byte 0x93/0x94 = curly quotes, which PowerShell
   treats as real string delimiters, so the file is mis-tokenised.
2. **Missing brace.** `Apply-KnownSolution` in `error-detection.ps1` never closed its function body. The
   mis-tokenised emoji strings happened to mask this; once the scripts were made ASCII the parse error appeared.
3. **Monitor.** `Watch-TerminalOutput` ran commands in a job without merging stderr. Under
   `$ErrorActionPreference = "Stop"` the first stderr line (CMake prints warnings and errors there) aborted
   the build. The exit code came from the job state, so a failed `cmake` could count as success.

## Solution
- All `scripts/*.ps1` are pure ASCII (emoji replaced by `[OK]`, `[FAIL]`, ...).
- Added the missing `}` to `Apply-KnownSolution`.
- `terminal-monitoring.ps1`: the job runs `<cmd> 2>&1` with `ErrorActionPreference = 'Continue'`, prints output
  line by line, and returns the real `$LASTEXITCODE`. Error patterns only match real compiler/linker/CMake errors.
- `build-and-install.ps1`: Visual Studio generator via `vswhere` (2026 → `Visual Studio 18 2026`), stale `build\`
  cleared when any CMake cache (including JUCE's nested juceaide cache) used another generator, 30 min step timeout.

## Verification
```powershell
git checkout claude/clever-goodall-5leum7   # or main once merged
Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue
powershell -ExecutionPolicy Bypass -File .\scripts\build-and-install.ps1 -PluginName Mania -SkipTests
```
The script should print `Generator: Visual Studio 18 2026` and then full CMake output, line by line.

## Prevention
- Never put emoji or other non-ASCII characters in `.ps1` files (or save them as UTF-8 *with* BOM).
- After editing a script, check that braces balance.
