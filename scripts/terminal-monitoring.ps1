# Terminal Output Monitoring Module for APC Build Process
# Provides real-time error detection and long-running command monitoring

# Default error patterns: real compiler/linker/CMake/MSBuild errors only. Plain words such as
# "error" or "Failed" also appear in healthy output (e.g. "Performing Test ... - Failed").
$script:DefaultBuildErrorPatterns = @(
    'error [A-Z]+\d+\s*:',     # MSVC / linker / MSBuild: error C2065:, error LNK2019:, error MSB3073:
    'fatal error',
    'CMake Error',
    ':\s+error:'               # clang / gcc style
)

function Watch-TerminalOutput {
    param(
        [Parameter(Mandatory = $true)][string]$CommandText,
        [string[]]$ErrorPatterns = $script:DefaultBuildErrorPatterns,
        [int]$TimeoutSeconds = 300,
        [switch]$ShowOutput
    )

    Write-Host "Starting terminal monitoring..." -ForegroundColor Cyan

    $exitMarker = '__APC_EXIT_CODE__='

    # The command runs in a background job so long builds can be timed out.
    # Inside the job, native stderr is merged into normal output as plain text. Without this,
    # Windows PowerShell 5.1 turns every stderr line (CMake prints warnings AND errors there) into an
    # error record; under the caller's $ErrorActionPreference = "Stop" the first one aborts the build
    # and hides the actual message. The native exit code is passed back on a marker line.
    $job = Start-Job -ArgumentList $CommandText, $exitMarker -ScriptBlock {
        param($cmd, $marker)
        $ErrorActionPreference = 'Continue'
        $global:LASTEXITCODE = 0
        Invoke-Expression "$cmd 2>&1" | ForEach-Object {
            if ($_ -is [System.Management.Automation.ErrorRecord]) {
                # PS 5.1 wraps stderr lines; an empty line shows up as the exception type name.
                $m = $_.Exception.Message
                if ($m -eq "System.Management.Automation.RemoteException") { "" } else { $m }
            } else { "$_" }
        }
        "$marker$LASTEXITCODE"
    }

    $startTime = Get-Date
    $lines = New-Object System.Collections.Generic.List[string]
    $errors = @()
    $exitCode = $null

    $consume = {
        param($chunk)
        foreach ($item in @($chunk)) {
            foreach ($line in ("$item" -split "`r?`n")) {
                if ($line.StartsWith($exitMarker)) {
                    $exitCode = [int]($line.Substring($exitMarker.Length))
                    continue
                }
                $lines.Add($line)
                if ($ShowOutput) { Write-Host $line }
                foreach ($pattern in $ErrorPatterns) {
                    if ($line -match $pattern) {
                        $script:__apcErrors += @{ Pattern = $pattern; Line = $line.Trim(); Timestamp = Get-Date }
                        break
                    }
                }
            }
        }
    }

    $script:__apcErrors = @()

    while ($job.State -eq "Running") {
        if (((Get-Date) - $startTime).TotalSeconds -gt $TimeoutSeconds) {
            Stop-Job $job
            Remove-Job $job -Force
            throw "Command timed out after $TimeoutSeconds seconds"
        }

        $chunk = Receive-Job $job -ErrorAction SilentlyContinue
        if ($chunk) { . $consume $chunk }
        Start-Sleep -Milliseconds 200
    }

    $chunk = Receive-Job $job -ErrorAction SilentlyContinue
    if ($chunk) { . $consume $chunk }

    $jobFailed = $job.State -eq "Failed"
    $jobReason = if ($jobFailed -and $job.ChildJobs[0].JobStateInfo.Reason) { $job.ChildJobs[0].JobStateInfo.Reason.Message } else { "" }
    Remove-Job $job -Force

    $errors = $script:__apcErrors
    if ($null -eq $exitCode) { $exitCode = if ($jobFailed) { 1 } else { 0 } }
    if ($jobReason) { Write-Host "Job failed: $jobReason" -ForegroundColor Red }

    $result = @{
        Output   = ($lines -join [Environment]::NewLine)
        Errors   = $errors
        ExitCode = $exitCode
        Duration = (Get-Date) - $startTime
    }

    Write-Host ("Terminal monitoring complete (exit code {0}, {1:F1} s)" -f $exitCode, $result.Duration.TotalSeconds) -ForegroundColor Green

    if ($errors.Count -gt 0) {
        Write-Host "Detected $($errors.Count) error line(s):" -ForegroundColor Yellow
        foreach ($e in ($errors | Select-Object -First 20)) { Write-Host "   $($e.Line)" -ForegroundColor Red }
    }

    return $result
}

function Invoke-MonitoredCommand {
    param(
        [Parameter(Mandatory = $true)][string]$Command,
        [string[]]$ErrorPatterns = $script:DefaultBuildErrorPatterns,
        [int]$TimeoutSeconds = 300,
        [switch]$ShowOutput,
        [switch]$ThrowOnError
    )

    Write-Host "Executing:" $Command -ForegroundColor Cyan

    try {
        $result = Watch-TerminalOutput -CommandText $Command -ErrorPatterns $ErrorPatterns -TimeoutSeconds $TimeoutSeconds -ShowOutput:$ShowOutput

        if ($result.ExitCode -ne 0 -and $ThrowOnError) {
            throw "Command failed with exit code $($result.ExitCode)"
        }

        return $result
    }
    catch {
        $errorMessage = $_.Exception.Message
        Write-Host "Command execution failed:" $errorMessage -ForegroundColor Red
        if ($ThrowOnError) {
            throw
        }
        return @{
            Output = ""
            Errors = @()
            ExitCode = 1
            Duration = [TimeSpan]::Zero
            Exception = $_.Exception.Message
        }
    }
}

function Test-BuildHealth {
    param([string]$BuildOutput)

    $health = @{
        Success = $true
        Warnings = @()
        Errors = @()
        Score = 100
    }

    # Check for common success indicators
    $successPatterns = @(
        'Build succeeded',
        'cmake.*completed',
        'msbuild.*succeeded',
        'plugin.*built successfully'
    )

    $hasSuccess = $false
    foreach ($pattern in $successPatterns) {
        if ($BuildOutput -match $pattern) {
            $hasSuccess = $true
            break
        }
    }

    # Check for errors
    $errorPatterns = @(
        'error C\d+',
        'fatal error',
        'CMake Error',
        'LINK : fatal error',
        'Build FAILED',
        'compilation failed'
    )

    foreach ($pattern in $errorPatterns) {
        if ($BuildOutput -match $pattern) {
            $health.Errors += $pattern
            $health.Score -= 20
        }
    }

    # Check for warnings
    $warningPatterns = @(
        'warning C\d+',
        'CMake Warning',
        'cl : Command line warning'
    )

    foreach ($pattern in $warningPatterns) {
        if ($BuildOutput -match $pattern) {
            $health.Warnings += $pattern
            $health.Score -= 5
        }
    }

    if (-not $hasSuccess -and $health.Errors.Count -gt 0) {
        $health.Success = $false
    }

    $health.Score = [Math]::Max(0, $health.Score)

    return $health
}

# Export functions
# Export-ModuleMember -Function Watch-TerminalOutput, Invoke-MonitoredCommand, Test-BuildHealth