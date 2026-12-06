<#
.SYNOPSIS
  Runs tests/linux/run.sh (the CI "Linux host checks" job) from Windows through WSL.

.DESCRIPTION
  The host checks need g++, python3 (with PIL and numpy), lua5.1 and Node 20 or newer,
  as on CI's ubuntu-latest runner. Windows has none of these in the form the script
  expects, so it runs in a WSL distro against this checkout.

  WSL appends the Windows PATH by default, so python3/node could resolve to Windows
  binaries. This wrapper gives run.sh a Linux-only PATH, with ~/.local/node*/bin first
  when present (Ubuntu 24.04's apt Node 18 rejects tools/native_hud_trace/capture.js).

  One-time distro setup (Ubuntu):
    sudo apt-get install -y g++ python3-pil python3-numpy lua5.1
    plus Node 20+ (apt "nodejs" on newer releases, or an official tarball in ~/.local/node22).

.EXAMPLE
  powershell -File tests\linux\run-wsl.ps1
.EXAMPLE
  pwsh tests\linux\run-wsl.ps1 -Distro Ubuntu-24.04
#>
param(
    [string]$Distro = ''
)
$ErrorActionPreference = 'Stop'

$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$wslArgs = @()
if ($Distro) { $wslArgs += @('-d', $Distro) }

if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) { throw 'wsl.exe not found; install WSL with an Ubuntu distro.' }

# --exec runs each command without the distro's shell: no word splitting or glob expansion.
function Invoke-Wsl {
    $out = & wsl.exe @wslArgs --exec @args 2>$null
    if ($LASTEXITCODE -ne 0) { return $null }
    $out
}

$wslHome = Invoke-Wsl printenv HOME
if (-not $wslHome) {
    $which = if ($Distro) { "distro '$Distro'" } else { 'the default WSL distro' }
    throw "Cannot run commands in $which. Check 'wsl -l -v' and pass -Distro <name>."
}
$wslHome = "$wslHome".Trim()
$wslRepo = Invoke-Wsl wslpath -a ($repo.Replace('\', '/'))
if (-not $wslRepo) { throw "wslpath failed for $repo" }
$wslRepo = "$wslRepo".Trim()

# Linux-only PATH; the newest user-local Node (e.g. ~/.local/node22) wins over apt's.
# Picked by reported version, not directory name (node9 sorts above node22).
$localNode = @(Invoke-Wsl find "$wslHome/.local" -maxdepth 3 -path '*/node*/bin/node' -type f) |
    Where-Object { $_ } | ForEach-Object {
        $candidate = "$_".Trim()
        $version = Invoke-Wsl $candidate --version
        if ("$version" -match '^v(\d+)\.(\d+)\.(\d+)') {
            [pscustomobject]@{ Path = $candidate; Version = [version]"$($Matches[1]).$($Matches[2]).$($Matches[3])" }
        }
    } | Sort-Object Version -Descending | Select-Object -First 1 -ExpandProperty Path
$pathParts = @()
if ($localNode) { $pathParts += ($localNode -replace '/node$', '') }
$pathParts += @('/usr/local/sbin', '/usr/local/bin', '/usr/sbin', '/usr/bin', '/sbin', '/bin')
$linuxPath = $pathParts -join ':'

$nodeVersion = "$(Invoke-Wsl env "PATH=$linuxPath" node --version)".Trim()
Write-Host "WSL repo: $wslRepo"
Write-Host "node: $(if ($nodeVersion) { $nodeVersion } else { 'not found' })"
if (-not $nodeVersion) {
    Write-Warning 'No node on the Linux PATH; the native HUD trace checks will fail. Install Node 20+ (see the help).'
} elseif ($nodeVersion -match '^v(\d+)\.' -and [int]$Matches[1] -lt 20) {
    Write-Warning "Node $nodeVersion is older than CI's; the native HUD trace syntax check will fail. Install Node 20+ (see the help)."
}

& wsl.exe @wslArgs --cd $wslRepo --exec env "PATH=$linuxPath" bash tests/linux/run.sh
exit $LASTEXITCODE
