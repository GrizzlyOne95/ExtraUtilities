<# Live test for exu.TogglePower (GOG, windowed,
   background). Swaps addon\lcbench\lcbench.lua for tests\runtime\tower_power_live.lua,
   which loads this worktree's Release\exu.dll with package.loadlib (nothing is
   deployed into the game folder). Takes bzr_livetest.lock, hash-restores every file
   it touches plus openshim_community.key, and stops the game only by PID.
   Requires OpenShim's shared harness (BZRHarness.ps1) and the installed lcbench map. #>
param(
    [Parameter(Mandatory = $true)][string]$OpenShimRepo,
    [string]$GameRoot = 'C:\Program Files (x86)\GOG Galaxy\Games\Battlezone 98 Redux',
    [ValidateRange(0, 3600)][int]$LockWaitSeconds = 1200,
    [ValidateRange(0, 2)][int]$Retries = 2,
    [string]$OutputRoot = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$shim = (Resolve-Path -LiteralPath $OpenShimRepo).Path
$game = (Resolve-Path -LiteralPath $GameRoot).Path
$env:BZR_FORCE_WINDOWED = '1'
$env:OPENSHIM_RUN_IN_BACKGROUND = '1'
. (Join-Path $shim 'reverse_engineering\BZRHarness.ps1')

$gameExe = Join-Path $game 'battlezone98redux.exe'
$lock = Join-Path $game 'bzr_livetest.lock'
$live = Join-Path $game 'addon\lcbench\lcbench.lua'
$key = Join-Path $game 'openshim_community.key'
$logRoot = Join-Path $game 'logs'
$fixture = Join-Path $repo 'tests\runtime\tower_power_live.lua'
$dll = Join-Path $repo 'Release\exu.dll'
if (-not $OutputRoot) { $OutputRoot = Join-Path $env:TEMP ('exu-towerpower-live-' + (Get-Date -Format yyyyMMdd-HHmmss)) }
# When the lcbench map is not installed, stage OpenShim's copy and delete it afterwards.
$mapSource = Join-Path $shim 'reverse_engineering\test_missions\live_combat_scaling'
$mapDir = Split-Path -Parent $live
$stagedMap = $false
foreach ($path in @($gameExe, (Join-Path $mapSource 'lcbench.bzn'), $fixture, $dll)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing $path" }
}
New-Item -ItemType Directory -Path $OutputRoot -Force | Out-Null
$holder = "Test-TowerPowerLive.ps1 pid=$PID;"

function Write-Note([string]$text) {
    try { Write-Host $text; Add-Content -LiteralPath (Join-Path $OutputRoot 'harness.log') -Value $text } catch { }
}

# Bounded wait for another session's lock.
$deadline = (Get-Date).AddSeconds($LockWaitSeconds)
# CreateNew makes taking the lock atomic against another session.
while ($true) {
    try {
        $stream = [IO.File]::Open($lock, 'CreateNew', 'Write', 'None')
        try { $bytes = [Text.Encoding]::UTF8.GetBytes("$holder $(Get-Date -Format o)"); $stream.Write($bytes, 0, $bytes.Length) }
        finally { $stream.Dispose() }
        break
    } catch [IO.IOException] {
        if ((Get-Date) -gt $deadline) { throw "Live-test lock still held after ${LockWaitSeconds}s: $(Get-Content -LiteralPath $lock -Raw)" }
        Start-Sleep -Seconds 10
    }
}

$saved = New-Object System.Collections.Generic.List[object]
function Save-File([string]$path) {
    $backup = Join-Path $OutputRoot ('backup-' + $saved.Count)
    Copy-Item -LiteralPath $path -Destination $backup
    $saved.Add([pscustomobject]@{ path = $path; backup = $backup; hash = (Get-FileHash -LiteralPath $path).Hash })
}

$proc = $null
$verdict = 'NOT_RUN'
$pids = New-Object System.Collections.Generic.List[int]
try {
    if (-not (Test-Path -LiteralPath $mapDir)) {
        Copy-Item -LiteralPath $mapSource -Destination $mapDir -Recurse
        $stagedMap = $true
        Write-Note "staged lcbench map from $mapSource"
    }
    Save-File $live
    if (Test-Path -LiteralPath $key -PathType Leaf) { Save-File $key }
    $dllLua = (Resolve-Path -LiteralPath $dll).Path
    [IO.File]::WriteAllText($live, "ExuDllPath = [[$dllLua]]`n" + [IO.File]::ReadAllText($fixture))
    Write-Note "exu.dll $dllLua SHA256 $((Get-FileHash -LiteralPath $dll).Hash)"

    for ($attempt = 0; $attempt -le $Retries; $attempt++) {
        if (@(Get-Process -Name 'battlezone98redux' -ErrorAction SilentlyContinue).Count -gt 0) {
            throw 'Refusing to start while another Battlezone process is running'
        }
        # Recheck the lock immediately before launch.
        if (-not (Get-Content -LiteralPath $lock -Raw).StartsWith($holder)) { throw 'Live-test lock no longer ours' }
        Assert-BZRSafeToLaunch
        $proc = Start-BZRGameProcess -FilePath $gameExe -ArgumentList 'lcbench.bzn' -WorkingDirectory $game -PassThru
        Write-Note "attempt $attempt PID=$($proc.Id)"
        $pids.Add($proc.Id)
        $copy = Join-Path $OutputRoot "BZLogger-$attempt.txt"
        $launchedAt = Get-Date
        $end = (Get-Date).AddSeconds(120)
        $verdict = 'TIMEOUT'
        while ((Get-Date) -lt $end -and -not $proc.HasExited) {
            Start-Sleep -Seconds 2
            $source = Join-Path $logRoot 'BZLogger.txt'
            # Ignore a log left by an earlier run until the game rewrites it.
            if (-not (Test-Path -LiteralPath $source) -or (Get-Item -LiteralPath $source).LastWriteTime -lt $launchedAt) { continue }
            try { Copy-Item -LiteralPath $source -Destination $copy -Force } catch { continue }
            $result = @(Get-Content -LiteralPath $copy | Where-Object { $_ -match '\[TOWERPWR\] RESULT (\S+)' })
            if ($result.Count -gt 0) { $null = $result[-1] -match '\[TOWERPWR\] RESULT (\S+)'; $verdict = $Matches[1]; break }
        }
        try { Stop-BZRGame -Id $proc.Id -TimeoutSeconds 15 } catch { Write-Note "stop failed: $_" }
        foreach ($name in @('BZLogger.txt', 'openshim.log', 'exu.log')) {
            $source = Join-Path $logRoot $name
            if (Test-Path -LiteralPath $source) { Copy-Item -LiteralPath $source -Destination (Join-Path $OutputRoot "$name.$attempt") -Force }
        }
        Write-Note "attempt $attempt verdict=$verdict"
        if ($verdict -eq 'PASS' -or $verdict -eq 'FAIL') { break }
    }
} finally {
    try { if ($proc -and -not $proc.HasExited) { Stop-BZRGame -Id $proc.Id -TimeoutSeconds 15 } } catch { Write-Note "stop failed: $_" }
    foreach ($entry in $saved) {
        try {
            Copy-Item -LiteralPath $entry.backup -Destination $entry.path -Force
            if ((Get-FileHash -LiteralPath $entry.path).Hash -ne $entry.hash) { Write-Note "RESTORE HASH FAILURE $($entry.path)" }
            else { Write-Note "restored $($entry.path)" }
        } catch { Write-Note "RESTORE FAILURE $($entry.path): $_" }
    }
    if ($stagedMap) {
        try { Remove-Item -LiteralPath $mapDir -Recurse -Force; Write-Note "removed staged $mapDir" }
        catch { Write-Note "STAGED MAP REMOVAL FAILURE $mapDir`: $_" }
    }
    try {
        if ((Test-Path -LiteralPath $lock) -and (Get-Content -LiteralPath $lock -Raw).StartsWith($holder)) { Remove-Item -LiteralPath $lock -Force }
    } catch { Write-Note "lock removal failed: $_" }
}

$noActivate = @(Get-ChildItem -LiteralPath $OutputRoot -Filter 'openshim.log.*' | ForEach-Object { Get-Content -LiteralPath $_.FullName } |
    Where-Object { $line = $_; $line -match '\[NOACTIVATE\]' -and @($pids | Where-Object { $line -match "\[pid:$_ " }).Count -gt 0 }).Count
Write-Note "NOACTIVATE lines: $noActivate"
Write-Note "VERDICT $verdict  evidence: $OutputRoot"
if ($noActivate -eq 0) { throw 'No [NOACTIVATE] line in openshim.log: fixture failure' }
if ($verdict -ne 'PASS') { exit 1 }
