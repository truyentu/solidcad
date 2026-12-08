# Start-WebLiteServer.ps1
# Zero-dependency static HTTP server for TubeCAD Web Lite (Windows PowerShell 5.1+).
# Automatically negotiates pre-compressed .wasm.br (Brotli) when browser sends Accept-Encoding: br.
[CmdletBinding()]
param(
    [int]$Port = 4173,
    [string]$BindHost = "127.0.0.1",
    [string]$RootDir = "",
    [switch]$OpenBrowser
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($RootDir)) {
    $RootDir = if ($PSScriptRoot) { $PSScriptRoot } else { Split-Path -Parent $MyInvocation.MyCommand.Path }
}
$resolvedRoot = (Resolve-Path -LiteralPath $RootDir).Path.TrimEnd('\', '/')

$mimeMap = @{
    ".html"        = "text/html; charset=utf-8"
    ".js"          = "application/javascript; charset=utf-8"
    ".mjs"         = "application/javascript; charset=utf-8"
    ".css"         = "text/css; charset=utf-8"
    ".wasm"        = "application/wasm"
    ".svg"         = "image/svg+xml"
    ".webmanifest" = "application/manifest+json; charset=utf-8"
    ".json"        = "application/json; charset=utf-8"
    ".png"         = "image/png"
    ".ico"         = "image/x-icon"
    ".txt"         = "text/plain; charset=utf-8"
}

$prefixHost = if ($BindHost -eq "0.0.0.0") { "+" } else { $BindHost }
$prefix = "http://${prefixHost}:${Port}/"

$listener = New-Object System.Net.HttpListener
$listener.Prefixes.Add($prefix)
try {
    $listener.Start()
} catch {
    Write-Error ("Failed to bind {0}. If binding LAN (0.0.0.0), run PowerShell as Administrator or use -BindHost 127.0.0.1. Error: {1}" -f $prefix, $_.Exception.Message)
    exit 1
}

$displayUrl = if ($BindHost -eq "0.0.0.0") { "http://127.0.0.1:${Port}/" } else { "http://${BindHost}:${Port}/" }
Write-Host ("TubeCAD Web Lite static server listening on {0}" -f $prefix) -ForegroundColor Green
Write-Host ("Serving root: {0}" -f $resolvedRoot)
Write-Host ("Open URL:     {0}" -f $displayUrl) -ForegroundColor Cyan
Write-Host "Press Ctrl+C to stop."

if ($OpenBrowser) {
    Start-Process $displayUrl
}

try {
    while ($listener.IsListening) {
        $async = $listener.BeginGetContext($null, $null)
        while (-not $async.AsyncWaitHandle.WaitOne(200)) {
            if (-not $listener.IsListening) { break }
        }
        if (-not $listener.IsListening) { break }

        $ctx = $listener.EndGetContext($async)
        $req = $ctx.Request
        $res = $ctx.Response

        try {
            $rawPath = [System.Uri]::UnescapeDataString($req.Url.AbsolutePath)
            if ([string]::IsNullOrEmpty($rawPath) -or $rawPath -eq "/") {
                $rawPath = "/index.html"
            }

            $relPath = $rawPath.TrimStart('/').Replace('/', [System.IO.Path]::DirectorySeparatorChar)
            $candidate = [System.IO.Path]::GetFullPath((Join-Path $resolvedRoot $relPath))
            $rootPrefix = $resolvedRoot + [System.IO.Path]::DirectorySeparatorChar
            if (-not ($candidate.StartsWith($rootPrefix, [System.StringComparison]::OrdinalIgnoreCase))) {
                $res.StatusCode = 403
                $res.Close()
                continue
            }

            if (-not (Test-Path -LiteralPath $candidate -PathType Leaf)) {
                $res.StatusCode = 404
                $notFound = [System.Text.Encoding]::UTF8.GetBytes("404 Not Found: $rawPath")
                $res.ContentType = "text/plain; charset=utf-8"
                $res.ContentLength64 = $notFound.Length
                $res.OutputStream.Write($notFound, 0, $notFound.Length)
                $res.Close()
                continue
            }

            $ext = [System.IO.Path]::GetExtension($candidate).ToLowerInvariant()
            $contentType = if ($mimeMap.ContainsKey($ext)) { $mimeMap[$ext] } else { "application/octet-stream" }

            $fileToServe = $candidate
            $acceptEnc = $req.Headers["Accept-Encoding"]
            $useBrotli = ($ext -eq ".wasm") -and ($acceptEnc -match '\bbr\b') -and (Test-Path -LiteralPath ($candidate + ".br") -PathType Leaf)
            if ($useBrotli) {
                $fileToServe = $candidate + ".br"
                $res.Headers.Add("Content-Encoding", "br")
                $res.Headers.Add("Vary", "Accept-Encoding")
            }

            if ($rawPath.StartsWith("/assets/") -or $rawPath.StartsWith("/wasm/")) {
                $res.Headers.Add("Cache-Control", "public, max-age=31536000, immutable")
            } else {
                $res.Headers.Add("Cache-Control", "no-cache")
            }

            $res.ContentType = $contentType
            $bytes = [System.IO.File]::ReadAllBytes($fileToServe)
            $res.ContentLength64 = $bytes.Length
            $res.StatusCode = 200
            if ($req.HttpMethod -ne "HEAD") {
                $res.OutputStream.Write($bytes, 0, $bytes.Length)
            }
            $res.Close()
        } catch {
            try {
                $res.StatusCode = 500
                $res.Close()
            } catch {}
        }
    }
} finally {
    if ($listener.IsListening) { $listener.Stop() }
    $listener.Close()
}
