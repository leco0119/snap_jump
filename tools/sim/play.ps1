# Launch the PC game from any working directory. The simulator stays up after this script exits.
[CmdletBinding()]
param(
    [ValidateRange(1024, 65535)][int]$Port = 8486,
    [switch]$NoBrowser,
    [switch]$Stop
)

$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workspace = (Resolve-Path -LiteralPath (Join-Path $project '../..')).Path
$url = "http://127.0.0.1:$Port/"

function Test-SnapJumpServer {
    $listeners = [System.Net.NetworkInformation.IPGlobalProperties]::GetIPGlobalProperties().GetActiveTcpListeners()
    if (-not ($listeners | Where-Object { $_.Port -eq $Port -and $_.Address.ToString() -in '127.0.0.1','0.0.0.0','::' })) {
        return $false
    }
    try {
        $state = Invoke-RestMethod -Uri "${url}api/v1/state" -UseBasicParsing -TimeoutSec 3 -MaximumRedirection 0
        if ($state.game_id -ceq 'snap_jump' -and $state.abi -eq 1) {
            return $true
        }
    } catch {
        # Treat an unknown or unresponsive listener as occupied.
    }
    throw "Port $Port is busy. Leave the existing service running and try Play.cmd -Port $($Port + 1)."
}

function Stop-SnapJumpServer {
    if (-not (Test-SnapJumpServer)) { return }
    $listener = @(Get-NetTCPConnection -LocalAddress '127.0.0.1' -LocalPort $Port -State Listen)
    if ($listener.Count -ne 1) { throw 'Cannot identify the Snap Jump listener.' }
    $processId = $listener[0].OwningProcess
    $process = Get-Process -Id $processId
    $info = Get-CimInstance -ClassName Win32_Process -Filter "ProcessId=$processId"
    $hostFile = Join-Path $workspace 'submodule\raylib-lite-engine\host\run_game.py'
    $signature = [regex]::Escape("$hostFile --project $project --listen 127.0.0.1 --port $Port")
    if ($info.Name -ne 'python.exe' -or ($info.CommandLine -replace '"','') -notmatch " $signature$") {
        throw 'This simulator was started by another launcher. Close it from the original terminal.'
    }
    if (-not $process.HasExited) { Stop-Process -InputObject $process -ErrorAction Stop }
    Write-Host "Stopped Snap Jump on port $Port."
}

function Start-SnapJumpServer {
    $runs = Join-Path $project '.codex-runs'
    if (-not (Test-Path -LiteralPath (Join-Path $workspace 'mosaico.py')) -or
        -not (Test-Path -LiteralPath (Join-Path $workspace 'submodule/raylib-lite-engine/host/run_game.py'))) {
        throw 'Clone snap_jump under projects in ESP-Mosaico and initialize the submodules. See docs/development.md.'
    }
    $pythonBin = Join-Path $project '.venv/Scripts'
    if (Test-Path -LiteralPath (Join-Path $pythonBin 'python.exe')) {
        $env:PATH = "$pythonBin;$env:PATH"
    }
    if (Test-Path -LiteralPath (Join-Path $project '.venv/Lib/site-packages/ziglang/zig.exe')) {
        $compilerBin = Join-Path $PSScriptRoot 'win'
        $env:PATH = "$compilerBin;$env:PATH"
    }
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $runs 'zig-local'
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $runs 'zig-global'
    $env:PYTHONUTF8 = '1'
    $python = Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $python) { throw 'Snap Jump needs Python 3.10+ with Pillow.' }
    if (-not (Get-Command cc,gcc,clang -CommandType Application -ErrorAction SilentlyContinue)) {
        throw 'Snap Jump needs a C compiler named cc, gcc or clang.'
    }

    New-Item -ItemType Directory -Path $runs -Force | Out-Null
    $log = Join-Path $runs "sim-$Port-$PID"
    $arguments = "mosaico.py game sim --project `"$project`" --listen 127.0.0.1 --port $Port"
    Write-Host 'Starting Snap Jump. The first build may take a minute.'
    $process = Start-Process -FilePath $python.Source -ArgumentList $arguments -WorkingDirectory $workspace `
        -WindowStyle Hidden -PassThru -RedirectStandardOutput "$log.out.log" -RedirectStandardError "$log.err.log"
    $timer = [System.Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt 180) {
        if ($process.HasExited) {
            Get-Content -LiteralPath "$log.err.log" -Tail 12 | Write-Host
            throw "Snap Jump exited before startup. See $log.err.log"
        }
        if (Test-SnapJumpServer) { return }
        Start-Sleep -Milliseconds 350
    }
    throw "Startup is taking longer than expected. Check $log.err.log and $log.out.log before retrying."
}

# Serialize double-clicks while the native DLL is compiling, before the port is bound.
$lock = [System.Threading.Mutex]::new($false, "Local\SnapJump-$Port")
try {
    try { $acquired = $lock.WaitOne(185000) }
    catch [System.Threading.AbandonedMutexException] { $acquired = $true }
    if (-not $acquired) { throw 'Another Snap Jump launcher is still starting.' }
    if ($Stop) { Stop-SnapJumpServer; return }
    if (-not (Test-SnapJumpServer)) { Start-SnapJumpServer }
} finally {
    if ($acquired) { $lock.ReleaseMutex() }
    $lock.Dispose()
}

Write-Host "Snap Jump is running at $url"
if (-not $NoBrowser) { Start-Process -FilePath $url }
