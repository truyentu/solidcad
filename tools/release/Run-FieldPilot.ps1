# Run-FieldPilot.ps1
# Boots packaged Web Lite static server + standalone Desktop Pro tubecad_worker.exe,
# runs real Chromium WebGL2 Field Pilot (Brotli .wasm.br, Offline PWA, 366 MB PG1_aligned.stl, SM/Surface/BYOK),
# and cleans up background server processes cleanly.
[CmdletBinding()]
param(
    [string]$ReleaseDir = "out/release/v1.1.0-wave2-web-p4",
    [int]$WebPort = 4193,
    [int]$WsPort = 9193,
    [string]$OutDir = "debug_output/release-pilot/v1.1.0"
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
Push-Location $repoRoot
$webProc = $null
$wsProc = $null
try {
    $relAbs = (Resolve-Path -LiteralPath $ReleaseDir).Path
    $webServerPs1 = Join-Path $relAbs "web-lite\Start-WebLiteServer.ps1"
    $workerExe = Join-Path $relAbs "desktop-pro\tubecad_worker.exe"
    $outAbs = Join-Path $repoRoot $OutDir
    New-Item -ItemType Directory -Force -Path $outAbs | Out-Null

    if (-not (Test-Path -LiteralPath $webServerPs1)) { throw "Missing $webServerPs1" }
    if (-not (Test-Path -LiteralPath $workerExe)) { throw "Missing $workerExe" }

    # Generate ephemeral session token for standalone tubecad_worker.exe
    $rng = [System.Security.Cryptography.RandomNumberGenerator]::Create()
    $buf = New-Object byte[] 16
    $rng.GetBytes($buf)
    $rng.Dispose()
    $token = ([System.BitConverter]::ToString($buf) -replace '-', '').ToLowerInvariant()

    $webUrl = "http://127.0.0.1:${WebPort}"
    $wsUrl = "ws://127.0.0.1:${WsPort}/?token=${token}"

    Write-Host ("Starting packaged Web Lite static server on {0}..." -f $webUrl)
    $webProc = Start-Process -FilePath "powershell.exe" -ArgumentList @(
        "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $webServerPs1,
        "-Port", "$WebPort", "-BindHost", "127.0.0.1"
    ) -PassThru -WindowStyle Hidden

    Write-Host ("Starting standalone packaged tubecad_worker.exe on port {0}..." -f $WsPort)
    $wsProc = Start-Process -FilePath $workerExe -ArgumentList @(
        "--mode", "web-ws",
        "--host", "127.0.0.1",
        "--port", "$WsPort",
        "--token", $token,
        "--allowed-origin", $webUrl
    ) -PassThru -WindowStyle Hidden

    # Wait until both ports accept TCP connections
    $deadline = (Get-Date).AddSeconds(20)
    $webReady = $false
    $wsReady = $false
    while ((Get-Date) -lt $deadline) {
        if (-not $webReady) {
            try {
                $tc = New-Object System.Net.Sockets.TcpClient("127.0.0.1", $WebPort)
                $tc.Close()
                $webReady = $true
            } catch {}
        }
        if (-not $wsReady) {
            try {
                $tc2 = New-Object System.Net.Sockets.TcpClient("127.0.0.1", $WsPort)
                $tc2.Close()
                $wsReady = $true
            } catch {}
        }
        if ($webReady -and $wsReady) { break }
        Start-Sleep -Milliseconds 250
    }
    if (-not $webReady) { throw "Packaged Web Lite static server did not listen on port $WebPort" }
    if (-not $wsReady) { throw "Standalone tubecad_worker.exe did not listen on port $WsPort" }

    $env:PILOT_WEB_URL = $webUrl
    $env:PILOT_WS_URL = $wsUrl
    $env:PILOT_STL_PATH = (Join-Path $repoRoot "PG1_aligned.stl")
    $env:PILOT_OUT_DIR = $outAbs
    $env:PILOT_WASM_BR_BYTES = "6882972"
    $env:PILOT_WASM_SHA_PREFIX = "5eda9b068ef0a22f"

    $nodeExe = $null
    foreach ($cand in @(
        (Join-Path $repoRoot "out\wasm-sdk\toolchain\node\node.exe"),
        "C:\Program Files\nodejs\node.exe",
        "$env:LOCALAPPDATA\Programs\nodejs\node.exe"
    )) {
        if (Test-Path -LiteralPath $cand -PathType Leaf) { $nodeExe = $cand; break }
    }
    if (-not $nodeExe) {
        $cmd = Get-Command node -ErrorAction SilentlyContinue
        if ($cmd) { $nodeExe = $cmd.Source }
    }
    if (-not $nodeExe) { throw "Could not find node.exe on host or under out/wasm-sdk/toolchain/node/" }

    Write-Host ("Running Field Pilot Playwright verification via {0}..." -f $nodeExe)
    & $nodeExe (Join-Path $PSScriptRoot "verify_field_pilot.mjs")
    if ($LASTEXITCODE -ne 0) {
        throw "Field Pilot failed with exit code $LASTEXITCODE"
    }
} finally {
    if ($wsProc -and -not $wsProc.HasExited) {
        try { Stop-Process -Id $wsProc.Id -Force -ErrorAction SilentlyContinue } catch {}
    }
    if ($webProc -and -not $webProc.HasExited) {
        try { Stop-Process -Id $webProc.Id -Force -ErrorAction SilentlyContinue } catch {}
    }
    Pop-Location
}
