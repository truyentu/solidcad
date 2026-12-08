# Start-CompanionWorker.ps1
# Launches standalone tubecad_worker.exe in --mode=web-ws for Web Lite Heavy-Scan Companion (>500 MB STL).
[CmdletBinding()]
param(
    [int]$Port = 9180,
    [string]$AllowedOrigin = "http://127.0.0.1:4173",
    [string]$Token = "",
    [switch]$AllowLan,
    [string]$WorkspaceRoot = ""
)

$ErrorActionPreference = "Stop"
$workerExe = Join-Path $PSScriptRoot "tubecad_worker.exe"
if (-not (Test-Path -LiteralPath $workerExe -PathType Leaf)) {
    Write-Error ("tubecad_worker.exe not found next to script: {0}" -f $workerExe)
    exit 1
}

if ([string]::IsNullOrWhiteSpace($Token)) {
    $rng = [System.Security.Cryptography.RandomNumberGenerator]::Create()
    $buf = New-Object byte[] 16
    $rng.GetBytes($buf)
    $rng.Dispose()
    $Token = ([System.BitConverter]::ToString($buf) -replace '-', '').ToLowerInvariant()
}

$bindHost = if ($AllowLan) { "0.0.0.0" } else { "127.0.0.1" }
$argsList = @(
    "--mode", "web-ws",
    "--host", $bindHost,
    "--port", "$Port",
    "--token", $Token,
    "--allowed-origin", $AllowedOrigin
)
if ($AllowLan) {
    $argsList += "--allow-lan"
}
if (-not [string]::IsNullOrWhiteSpace($WorkspaceRoot)) {
    $argsList += @("--workspace-root", $WorkspaceRoot)
}

$connectHost = if ($AllowLan) { "<YOUR_LAN_IP>" } else { "127.0.0.1" }
Write-Host "Starting TubeCAD Companion Worker (Heavy Scan 16-Thread Native x64)..." -ForegroundColor Green
Write-Host ("  Allowed Origin : {0}" -f $AllowedOrigin)
Write-Host ("  Paste into Web Lite [Worker] modal: ws://{0}:{1}/?token={2}" -f $connectHost, $Port, $Token) -ForegroundColor Cyan
Write-Host "Press Ctrl+C to stop."

& $workerExe @argsList
exit $LASTEXITCODE
