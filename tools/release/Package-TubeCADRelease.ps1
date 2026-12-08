# Package-TubeCADRelease.ps1
# Assembles clean, standalone TubeCAD Web Lite (Static/PWA) + Desktop Pro (Portable Win64) release packages
# under out/release/<Version>/ without modifying or deleting any source/dist files.
[CmdletBinding()]
param(
    [string]$Version = "v1.1.0-wave2-web-p4",
    [string]$OutBaseDir = "out/release",
    [string]$BuildBinDir = "out/vscode-build/bin/Release",
    [string]$WebDistDir = "apps/web-lite/dist",
    [switch]$SkipZip
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
Push-Location $repoRoot
try {
    $outDir = Join-Path (Join-Path $repoRoot $OutBaseDir) $Version
    if (Test-Path -LiteralPath $outDir) {
        $stamp = (Get-Date).ToUniversalTime().ToString("yyyyMMdd_HHmmss")
        $outDir = "${outDir}_${stamp}"
        Write-Host ("Target version folder already exists; packaging into fresh folder: {0}" -f $outDir) -ForegroundColor Yellow
    }

    $webOut = Join-Path $outDir "web-lite"
    $deskOut = Join-Path $outDir "desktop-pro"
    New-Item -ItemType Directory -Path $webOut, $deskOut -Force | Out-Null

    # 1. Resolve active Web Lite referenced assets from sw.js PRECACHE_URLS + index.html (0 stale Vite chunks!)
    $webDistAbs = (Resolve-Path -LiteralPath $WebDistDir).Path
    $swPath = Join-Path $webDistAbs "sw.js"
    $indexPath = Join-Path $webDistAbs "index.html"
    $wasmManifestPath = Join-Path $webDistAbs "wasm\kernel-asset-manifest.json"
    if (-not (Test-Path -LiteralPath $swPath)) { throw "Missing $swPath" }
    if (-not (Test-Path -LiteralPath $indexPath)) { throw "Missing $indexPath" }
    if (-not (Test-Path -LiteralPath $wasmManifestPath)) { throw "Missing $wasmManifestPath" }

    $swText = Get-Content -LiteralPath $swPath -Raw
    $precacheMatch = [regex]::Match($swText, 'define_TUBECAD_PRECACHE_URLS_default\s*=\s*\[([^\]]+)\]')
    if (-not $precacheMatch.Success) { throw "Could not parse PRECACHE_URLS from sw.js" }

    $activeRelPaths = New-Object System.Collections.Generic.HashSet[string]([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($m in [regex]::Matches($precacheMatch.Groups[1].Value, '"([^"]+)"')) {
        $u = $m.Groups[1].Value.TrimStart('/')
        if (-not [string]::IsNullOrWhiteSpace($u)) { [void]$activeRelPaths.Add($u) }
    }
    foreach ($extra in @("index.html", "sw.js", "manifest.webmanifest", "wasm/kernel-asset-manifest.json", "wasm/tubecad_kernel.wasm.br", "wasm/tubecad_kernel.mjs", "wasm/tubecad_kernel.wasm")) {
        [void]$activeRelPaths.Add($extra)
    }

    foreach ($rel in ($activeRelPaths | Sort-Object)) {
        $srcFile = Join-Path $webDistAbs ($rel.Replace('/', '\'))
        if (-not (Test-Path -LiteralPath $srcFile -PathType Leaf)) {
            throw ("Active Web Lite asset missing: {0}" -f $srcFile)
        }
        $dstFile = Join-Path $webOut ($rel.Replace('/', '\'))
        New-Item -ItemType Directory -Path (Split-Path -Parent $dstFile) -Force | Out-Null
        Copy-Item -LiteralPath $srcFile -Destination $dstFile -Force
    }

    # Verify WASM SHA-256 consistency against manifest & sw.js cache key
    $wasmManifest = Get-Content -LiteralPath $wasmManifestPath -Raw | ConvertFrom-Json
    $pkgWasmPath = Join-Path $webOut "wasm\tubecad_kernel.wasm"
    $pkgWasmBrPath = Join-Path $webOut "wasm\tubecad_kernel.wasm.br"
    $wasmSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $pkgWasmPath).Hash.ToLowerInvariant()
    $wasmBrSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $pkgWasmBrPath).Hash.ToLowerInvariant()
    if ($wasmManifest.wasmSha256 -and ($wasmSha -ne $wasmManifest.wasmSha256.ToLowerInvariant())) {
        throw ("WASM SHA-256 mismatch! File={0}, Manifest={1}" -f $wasmSha, $wasmManifest.wasmSha256)
    }
    if (-not $swText.ToLowerInvariant().Contains($wasmSha.Substring(0, 16))) {
        throw ("sw.js CACHE_NAME does not contain active WASM hash prefix {0}" -f $wasmSha.Substring(0, 16))
    }

    # Add zero-dependency LAN server + double-click .cmd wrapper + Cloudflare Pages / Netlify _headers
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "Start-WebLiteServer.ps1") -Destination (Join-Path $webOut "Start-WebLiteServer.ps1") -Force
    $webCmd = "@echo off`r`npowershell -NoProfile -ExecutionPolicy Bypass -File `"%~dp0Start-WebLiteServer.ps1`" -OpenBrowser %*`r`n"
    Set-Content -LiteralPath (Join-Path $webOut "Start-WebLiteServer.cmd") -Value $webCmd -Encoding ASCII
    $cfHeaders = @"
/assets/*
  Cache-Control: public, max-age=31536000, immutable
/wasm/*
  Cache-Control: public, max-age=31536000, immutable
/wasm/tubecad_kernel.wasm
  Content-Type: application/wasm
/sw.js
  Cache-Control: no-cache
/index.html
  Cache-Control: no-cache
/manifest.webmanifest
  Content-Type: application/manifest+json; charset=utf-8
  Cache-Control: no-cache
"@
    Set-Content -LiteralPath (Join-Path $webOut "_headers") -Value $cfHeaders -Encoding UTF8

    # Compute active JS+CSS+SW+HTML+Manifest+Icon gzip size
    $gzipTargets = $activeRelPaths | Where-Object { $_ -notmatch '^wasm/' } | Sort-Object
    $activeGzipBytes = 0
    foreach ($rel in $gzipTargets) {
        $fBytes = [System.IO.File]::ReadAllBytes((Join-Path $webOut ($rel.Replace('/', '\'))))
        $ms = New-Object System.IO.MemoryStream
        $gz = New-Object System.IO.Compression.GZipStream($ms, [System.IO.Compression.CompressionLevel]::Optimal, $true)
        $gz.Write($fBytes, 0, $fBytes.Length)
        $gz.Dispose()
        $activeGzipBytes += $ms.Length
        $ms.Dispose()
    }

    # Write web-lite SHA256SUMS.txt
    $webFiles = Get-ChildItem -Recurse -File -LiteralPath $webOut | Sort-Object FullName
    $webSums = foreach ($wf in $webFiles) {
        $h = (Get-FileHash -Algorithm SHA256 -LiteralPath $wf.FullName).Hash.ToLowerInvariant()
        $r = $wf.FullName.Substring($webOut.Length + 1).Replace('\', '/')
        "{0}  {1}" -f $h, $r
    }
    Set-Content -LiteralPath (Join-Path $webOut "SHA256SUMS.txt") -Value $webSums -Encoding UTF8

    # 2. Assemble Portable Desktop Pro (TubeCAD.exe + tubecad_worker.exe + runtime DLLs + Qt plugins + AI sidecar)
    $binAbs = (Resolve-Path -LiteralPath $BuildBinDir).Path
    foreach ($exeName in @("TubeCAD.exe", "tubecad_worker.exe")) {
        $srcExe = Join-Path $binAbs $exeName
        if (-not (Test-Path -LiteralPath $srcExe -PathType Leaf)) { throw "Missing $srcExe" }
        Copy-Item -LiteralPath $srcExe -Destination (Join-Path $deskOut $exeName) -Force
    }
    Get-ChildItem -File -LiteralPath $binAbs -Filter "*.dll" | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $deskOut $_.Name) -Force
    }
    foreach ($sub in @("platforms", "styles", "imageformats", "tls", "iconengines")) {
        $srcSub = Join-Path $binAbs $sub
        if (Test-Path -LiteralPath $srcSub -PathType Container) {
            Copy-Item -LiteralPath $srcSub -Destination (Join-Path $deskOut $sub) -Recurse -Force
        }
    }

    # Copy AI sidecar (clean runtime scripts, excluding tests & caches)
    $sidecarSrc = Join-Path $repoRoot "tools\tubecad-ai-sidecar"
    $sidecarDst = Join-Path $deskOut "ai-sidecar"
    if (Test-Path -LiteralPath $sidecarSrc -PathType Container) {
        Get-ChildItem -Recurse -File -LiteralPath $sidecarSrc | Where-Object {
            $_.FullName -notmatch '(\\__pycache__\\|\\.pytest_cache\\|\\.venv\\|\\tests\\)' -and $_.Extension -ne '.pyc'
        } | ForEach-Object {
            $rel = $_.FullName.Substring($sidecarSrc.Length + 1)
            $dst = Join-Path $sidecarDst $rel
            New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
            Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
        }
    }
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "Start-CompanionWorker.ps1") -Destination (Join-Path $deskOut "Start-CompanionWorker.ps1") -Force
    $workerCmd = "@echo off`r`npowershell -NoProfile -ExecutionPolicy Bypass -File `"%~dp0Start-CompanionWorker.ps1`" %*`r`n"
    Set-Content -LiteralPath (Join-Path $deskOut "Start-CompanionWorker.cmd") -Value $workerCmd -Encoding ASCII

    # Write desktop-pro SHA256SUMS.txt
    $deskFiles = Get-ChildItem -Recurse -File -LiteralPath $deskOut | Sort-Object FullName
    $deskSums = foreach ($df in $deskFiles) {
        $h = (Get-FileHash -Algorithm SHA256 -LiteralPath $df.FullName).Hash.ToLowerInvariant()
        $r = $df.FullName.Substring($deskOut.Length + 1).Replace('\', '/')
        "{0}  {1}" -f $h, $r
    }
    Set-Content -LiteralPath (Join-Path $deskOut "SHA256SUMS.txt") -Value $deskSums -Encoding UTF8

    # 3. Create distributable .zip archives
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $webZipPath = Join-Path $outDir ("TubeCAD-WebLite-{0}.zip" -f $Version)
    $deskZipPath = Join-Path $outDir ("TubeCAD-DesktopPro-win64-{0}.zip" -f $Version)
    if (-not $SkipZip) {
        [System.IO.Compression.ZipFile]::CreateFromDirectory($webOut, $webZipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)
        [System.IO.Compression.ZipFile]::CreateFromDirectory($deskOut, $deskZipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)
    }

    # 4. Write release-manifest.json
    $gitCommit = (git rev-parse HEAD 2>$null).Trim()
    $gitTag = (git describe --tags --exact-match 2>$null)
    if ($gitTag) { $gitTag = $gitTag.Trim() } else { $gitTag = $Version }
    $tubeCadSha = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $deskOut "TubeCAD.exe")).Hash.ToLowerInvariant()
    $workerSha = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $deskOut "tubecad_worker.exe")).Hash.ToLowerInvariant()

    $manifest = [ordered]@{
        version          = $Version
        gitCommit        = $gitCommit
        gitTag           = $gitTag
        packagedAtUtc    = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
        webLite          = [ordered]@{
            fileCount          = $webFiles.Count + 1
            activeGzipBytes    = $activeGzipBytes
            activeGzipKiB      = [math]::Round($activeGzipBytes / 1024.0, 2)
            wasmBytes          = (Get-Item -LiteralPath $pkgWasmPath).Length
            wasmSha256         = $wasmSha
            wasmBrotliBytes    = (Get-Item -LiteralPath $pkgWasmBrPath).Length
            wasmBrotliSha256   = $wasmBrSha
            zipPath            = if ($SkipZip) { $null } else { Split-Path -Leaf $webZipPath }
            zipBytes           = if ($SkipZip) { 0 } else { (Get-Item -LiteralPath $webZipPath).Length }
        }
        desktopPro       = [ordered]@{
            fileCount          = $deskFiles.Count + 1
            tubeCadExeBytes    = (Get-Item -LiteralPath (Join-Path $deskOut "TubeCAD.exe")).Length
            tubeCadExeSha256   = $tubeCadSha
            workerExeBytes     = (Get-Item -LiteralPath (Join-Path $deskOut "tubecad_worker.exe")).Length
            workerExeSha256    = $workerSha
            zipPath            = if ($SkipZip) { $null } else { Split-Path -Leaf $deskZipPath }
            zipBytes           = if ($SkipZip) { 0 } else { (Get-Item -LiteralPath $deskZipPath).Length }
        }
    }
    $manifestPath = Join-Path $outDir "release-manifest.json"
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding UTF8

    Write-Host ("RELEASE PACKAGED SUCCESSFULLY: {0}" -f $outDir) -ForegroundColor Green
    Write-Host ("  Web Lite   : {0} files | active gzip = {1} KiB | wasm.br = {2} B | zip = {3} MiB" -f `
        $manifest.webLite.fileCount, $manifest.webLite.activeGzipKiB, $manifest.webLite.wasmBrotliBytes, [math]::Round($manifest.webLite.zipBytes / 1MB, 2))
    Write-Host ("  Desktop Pro: {0} files | TubeCAD.exe + tubecad_worker.exe + DLLs + AI Sidecar | zip = {1} MiB" -f `
        $manifest.desktopPro.fileCount, [math]::Round($manifest.desktopPro.zipBytes / 1MB, 2))
} finally {
    Pop-Location
}
