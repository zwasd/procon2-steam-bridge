<#
.SYNOPSIS
Runs the project's quality checks. With no arguments, runs all of them in parallel.

.EXAMPLE
.\tools\check.ps1
.\tools\check.ps1 -Step asan
.\tools\check.ps1 -Step fuzz -FuzzSeconds 600
.\tools\check.ps1 -Fix        # Reformat the source files in place.
#>
param(
    [ValidateSet('all', 'format', 'debug', 'release', 'asan', 'analyze', 'tidy', 'fuzz')]
    [string]$Step = 'all',
    [switch]$Fix,
    [ValidateRange(1, 86400)]
    [int]$FuzzSeconds = 20 # For each target. They run at the same time.
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$steps = 'format', 'debug', 'release', 'asan', 'analyze', 'tidy', 'fuzz'

function Import-BuildEnvironment {
    # The ordinary Developer PowerShell targets x86, so check the architecture too.
    if ($env:VSCMD_VER -and $env:VSCMD_ARG_TGT_ARCH -eq 'x64') { return }
    # vcvars64.bat also expects to find vswhere on the path.
    $env:PATH += ";${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
    $vs = vswhere -latest -products * -version '[18.0,19.0)' -property installationPath
    if (-not $vs) { throw 'Visual Studio 2026 was not found.' }
    $lines = cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set"
    if ($LASTEXITCODE -ne 0) { throw 'Could not load the Visual Studio build environment.' }
    foreach ($line in $lines) {
        $name, $value = $line -split '=', 2
        if ($name) { Set-Item -Path "env:$name" -Value $value }
    }
}

function Invoke-Tool {
    param([string]$Command, [string[]]$Arguments)
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command failed with exit code $LASTEXITCODE." }
}

function Invoke-Fuzzers {
    # Inputs that reach new code are kept here, so that later runs start from them.
    $output = Join-Path $root 'build\fuzz'
    New-Item -ItemType Directory -Force "$output\crashes" | Out-Null
    $fuzzers = foreach ($target in 'BluetoothReplies', 'BluetoothReports', 'SavedControllers', 'UsbipClient') {
        New-Item -ItemType Directory -Force "$output\found\$target" | Out-Null
        $arguments = "`"$output\found\$target`" `"$root\fuzz\corpus\$target`" -max_total_time=$FuzzSeconds " +
            "-max_len=2048 -timeout=10 -artifact_prefix=`"$output\crashes\$target-`""
        $process = Start-Process "$output\fuzz\Fuzz$target.exe" -ArgumentList $arguments -PassThru -NoNewWindow `
            -RedirectStandardOutput "$output\$target.out.log" -RedirectStandardError "$output\$target.log"
        $null = $process.Handle # Keeps the exit code available after the process ends.
        [pscustomobject]@{ Name = $target; Process = $process }
    }
    $failures = foreach ($fuzzer in $fuzzers) {
        $fuzzer.Process.WaitForExit()
        Get-Content "$output\$($fuzzer.Name).log" -Tail $(if ($fuzzer.Process.ExitCode) { 40 } else { 1 }) | Write-Host
        if ($fuzzer.Process.ExitCode -ne 0) { $fuzzer.Name }
    }
    if ($failures) { throw "Fuzzing failed: $($failures -join ', '). The inputs are in $output\crashes." }
}

Import-BuildEnvironment

if ($Step -eq 'format' -or $Fix) {
    $files = @(Get-ChildItem src, ui, tools, tests, fuzz -Recurse -Include *.cpp, *.h | ForEach-Object FullName)
    [string[]]$mode = if ($Fix) { '-i' } else { '--dry-run', '--Werror' }
    Invoke-Tool "${env:VCINSTALLDIR}Tools\Llvm\x64\bin\clang-format.exe" ($mode + $files)
    exit 0
}

if ($Step -ne 'all') {
    # Several builds run at once, so each gets a share of the processors.
    # clang-tidy is much slower than the rest, so it gets a double share.
    $share = if ($Step -eq 'tidy') { 3 } else { 6 }
    $jobs = [Math]::Max(1, [Math]::Floor([Environment]::ProcessorCount / $share))
    Invoke-Tool cmake @('--preset', $Step)
    Invoke-Tool cmake @('--build', '--preset', $Step, '--parallel', "$jobs", '--', '-k', '0')
    if ($Step -in 'debug', 'release', 'asan') {
        Invoke-Tool ctest @('--preset', $Step, '--parallel', "$jobs")
    }
    if ($Step -eq 'fuzz') { Invoke-Fuzzers }
    exit 0
}

$logs = Join-Path $root 'build\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
# Configure one build first, so the parallel ones reuse its GoogleTest download.
Invoke-Tool cmake @('--preset', 'debug', '--log-level=WARNING')
$running = foreach ($name in $steps) {
    $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Step $name -FuzzSeconds $FuzzSeconds"
    $process = Start-Process powershell -ArgumentList $arguments -PassThru -NoNewWindow `
        -RedirectStandardOutput "$logs\$name.log" -RedirectStandardError "$logs\$name.err.log"
    $null = $process.Handle # Keeps the exit code available after the process ends.
    [pscustomobject]@{ Name = $name; Process = $process }
}

$failed = $false
foreach ($item in $running) {
    $item.Process.WaitForExit()
    $passed = $item.Process.ExitCode -eq 0
    Write-Host ('{0,-8} {1}' -f $item.Name, $(if ($passed) { 'passed' } else { 'FAILED' }))
    if (-not $passed) {
        $failed = $true
        Get-Content "$logs\$($item.Name).log", "$logs\$($item.Name).err.log" | Write-Host
    }
}
exit [int]$failed
