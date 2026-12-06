# tools/wasm-build/Enter-WasmEnv.ps1
# Session-scoped isolated environment setup for TubeCAD Web-P1 (emsdk 3.1.56 + Node v22 + Ninja 1.12.1).
# Never modifies Windows global registry/PATH and never touches out/mini-cad-sdk or out/vscode-build.

$ErrorActionPreference = "Stop"

# 1. Strip Microsoft Store python.exe stub directory (\Microsoft\WindowsApps) FIRST!
$cleanPathEntries = @(
    $env:PATH -split ';' | Where-Object {
        (-not [string]::IsNullOrWhiteSpace($_)) -and ($_ -notmatch '\\Microsoft\\WindowsApps')
    }
)

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$RepoRootFwd = $RepoRoot.Replace('\', '/')
$WasmSdkRoot = Join-Path $RepoRoot "out\wasm-sdk"
$WasmSdkRootFwd = "$RepoRootFwd/out/wasm-sdk"

$ToolchainDir = Join-Path $WasmSdkRoot "toolchain"
$EmsdkDir = Join-Path $ToolchainDir "emsdk"
$EmCacheDir = Join-Path $ToolchainDir "emcache"
$NodeDir = Join-Path $ToolchainDir "node"
$NinjaDir = Join-Path $ToolchainDir "ninja"

$env:TUBECAD_REPO_ROOT = $RepoRootFwd
$env:TUBECAD_WASM_SDK_ROOT = "$WasmSdkRootFwd/install"
$env:EMSDK = "$WasmSdkRootFwd/toolchain/emsdk"
$env:EM_CONFIG = "$WasmSdkRootFwd/toolchain/emsdk/.emscripten"
$env:EM_CACHE = "$WasmSdkRootFwd/toolchain/emcache"
$env:CMAKE_BUILD_PARALLEL_LEVEL = "3"
$env:EMSDK_QUIET = "1"
$env:EMSDK_KEEP_DOWNLOADS = "1"
$env:GIT_TERMINAL_PROMPT = "0"
$env:GCM_INTERACTIVE = "never"

$prependPaths = New-Object System.Collections.Generic.List[string]

# Add host Git & x64 Kitware CMake if not already front-and-center
foreach ($sysDir in @("C:\Program Files\CMake\bin", "C:\Program Files\Git\cmd")) {
    if (Test-Path -LiteralPath $sysDir) {
        $prependPaths.Add($sysDir)
    }
}

if (Test-Path -LiteralPath $NinjaDir) {
    $prependPaths.Add($NinjaDir)
}

if (Test-Path -LiteralPath (Join-Path $NodeDir "node.exe")) {
    $prependPaths.Add($NodeDir)
    $env:EMSDK_NODE = "$WasmSdkRootFwd/toolchain/node/node.exe"
}

if (Test-Path -LiteralPath $EmsdkDir) {
    $pyExe = Get-ChildItem -Path (Join-Path $EmsdkDir "python") -Filter "python.exe" -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($null -ne $pyExe) {
        $env:EMSDK_PYTHON = $pyExe.FullName.Replace('\', '/')
        $prependPaths.Add($pyExe.DirectoryName)
    }

    $emscriptenDir = Join-Path $EmsdkDir "upstream\emscripten"
    $upstreamBinDir = Join-Path $EmsdkDir "upstream\bin"
    if (Test-Path -LiteralPath $emscriptenDir) {
        $prependPaths.Add($emscriptenDir)
    }
    if (Test-Path -LiteralPath $upstreamBinDir) {
        $prependPaths.Add($upstreamBinDir)
    }
    $prependPaths.Add($EmsdkDir)
}

$seen = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
$finalPath = New-Object System.Collections.Generic.List[string]
foreach ($p in ($prependPaths + $cleanPathEntries)) {
    $trimmed = $p.TrimEnd('\')
    if ($trimmed.Length -gt 0 -and $seen.Add($trimmed)) {
        $finalPath.Add($p)
    }
}
$env:PATH = ($finalPath -join ';')
