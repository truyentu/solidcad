# tools/wasm-build/Build-WasmSdk.ps1
# Idempotent 4-Step Orchestrator for TubeCAD Web-P1 (W1-1 Toolchain -> W1-2 Qt6Core -> W1-3 OCCT 7.9.0 -> W1-4 Kernel Wasm).
# Strict compliance with brand-global.md: ZERO file deletions anywhere in this script.

param(
    [ValidateSet("All", "W1-1", "W1-2", "W1-3", "W1-4")]
    [string]$Step = "All",
    [switch]$ForceRebuild,
    [switch]$UseOcctMinimal27Closure,
    [switch]$ReportReclaimableSpaceOnly
)

$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")
. (Join-Path $PSScriptRoot "WasmBuildHelpers.ps1")

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$RepoRootFwd = $RepoRoot.Replace('\', '/')
$WasmSdkRoot = Join-Path $RepoRoot "out\wasm-sdk"
$WasmSdkRootFwd = "$RepoRootFwd/out/wasm-sdk"

$StateDir = Join-Path $WasmSdkRoot "state"
$LogsDir = Join-Path $WasmSdkRoot "logs"
$ToolchainDir = Join-Path $WasmSdkRoot "toolchain"
$SrcDir = Join-Path $WasmSdkRoot "src"
$BuildRoot = Join-Path $WasmSdkRoot "b"
$InstallDir = Join-Path $WasmSdkRoot "install"
$DistDir = Join-Path $WasmSdkRoot "dist"

$GitExe = "C:\Program Files\Git\cmd\git.exe"
$CMakeExe = "C:\Program Files\CMake\bin\cmake.exe"

if ($ReportReclaimableSpaceOnly) {
    Write-Host "=== Web-P1 Read-Only Reclaimable Build Space Report (NO FILES DELETED) ==="
    foreach ($sub in @("b\probe", "b\qt", "b\occt", "b\kernel", "toolchain\downloads")) {
        $target = Join-Path $WasmSdkRoot $sub
        if (Test-Path -LiteralPath $target) {
            $files = @(Get-ChildItem -LiteralPath $target -Recurse -File -ErrorAction SilentlyContinue)
            $bytes = ($files | Measure-Object -Property Length -Sum).Sum
            if ($null -eq $bytes) { $bytes = 0 }
            $mb = [math]::Round($bytes / 1MB, 2)
            Write-Host ("  Path: {0} | Files: {1} | Size: {2} MB" -f $target, $files.Count, $mb)
        } else {
            Write-Host ("  Path: {0} | (not present)" -f $target)
        }
    }
    exit 0
}

foreach ($d in @($WasmSdkRoot, $StateDir, $LogsDir, $ToolchainDir, $SrcDir, $BuildRoot, $InstallDir, $DistDir)) {
    Ensure-Directory -DirPath $d
}

$UnifiedCompileFlags = "-O3 -flto -fwasm-exceptions -msimd128 -DNDEBUG"

# ============================================================================
# STEP W1-1: Isolated Toolchain (emsdk 3.1.56 + Node v22.14.0 + Ninja 1.12.1) & ABI Probe
# ============================================================================
function Invoke-StepW1_1 {
    $ckpt = Join-Path $StateDir "W1-1-toolchain.ready.json"
    if ((-not $ForceRebuild) -and (Test-StepCheckpointReady -CheckpointPath $ckpt -WasmSdkRoot $WasmSdkRoot)) {
        Write-Host "[SKIP W1-1: VERIFIED READY] $ckpt"
        return
    }

    $logFile = Join-Path $LogsDir "W1-1-toolchain.log"
    Write-Host "=== [W1-1] Bootstrapping isolated Wasm toolchain in $ToolchainDir ==="

    # 1. Ninja 1.12.1 (prefer local VS 2022 BuildTools copy -> 0 network)
    $ninjaTargetDir = Join-Path $ToolchainDir "ninja"
    $ninjaExe = Join-Path $ninjaTargetDir "ninja.exe"
    Ensure-Directory -DirPath $ninjaTargetDir
    if (-not (Test-Path -LiteralPath $ninjaExe)) {
        $vsNinja = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
        if (Test-Path -LiteralPath $vsNinja) {
            Copy-Item -LiteralPath $vsNinja -Destination $ninjaExe -Force
            Write-Host "  Copied local VS 2022 Ninja 1.12.1 -> $ninjaExe"
        } else {
            $dlDir = Join-Path $ToolchainDir "downloads"
            Ensure-Directory -DirPath $dlDir
            $ninjaZip = Join-Path $dlDir "ninja-win-v1.12.1.zip"
            Invoke-WebRequest -Uri "https://github.com/ninja-build/ninja/releases/download/v1.12.1/ninja-win.zip" -OutFile $ninjaZip -UseBasicParsing
            Expand-ZipStripTopFolder -ZipPath $ninjaZip -DestinationDir $ninjaTargetDir -StripPrefix ""
        }
    }

    # 2. Portable Node.js v22.14.0 LTS win-x64 with official SHASUMS256 verification
    $nodeTargetDir = Join-Path $ToolchainDir "node"
    $nodeExe = Join-Path $nodeTargetDir "node.exe"
    if (-not (Test-Path -LiteralPath $nodeExe)) {
        $dlDir = Join-Path $ToolchainDir "downloads"
        Ensure-Directory -DirPath $dlDir
        $nodeVer = "v22.14.0"
        $nodeFile = "node-$nodeVer-win-x64.zip"
        $shasumsPath = Join-Path $dlDir "SHASUMS256-$nodeVer.txt"
        $nodeZipPath = Join-Path $dlDir $nodeFile

        Write-Host "  Fetching official Node.js $nodeVer SHASUMS256.txt..."
        Invoke-WebRequest -Uri "https://nodejs.org/dist/$nodeVer/SHASUMS256.txt" -OutFile $shasumsPath -UseBasicParsing
        $expectedLine = Get-Content -LiteralPath $shasumsPath | Where-Object { $_ -match ([regex]::Escape($nodeFile) + '$') } | Select-Object -First 1
        if ([string]::IsNullOrWhiteSpace($expectedLine)) {
            throw "Could not find $nodeFile in official SHASUMS256.txt"
        }
        $expectedNodeSha = ($expectedLine -split '\s+')[0].Trim().ToLowerInvariant()

        $needDownload = $true
        if (Test-Path -LiteralPath $nodeZipPath) {
            if ((Get-FileSha256Hex -FilePath $nodeZipPath) -eq $expectedNodeSha) {
                $needDownload = $false
            }
        }
        if ($needDownload) {
            Write-Host "  Downloading portable $nodeFile..."
            Invoke-WebRequest -Uri "https://nodejs.org/dist/$nodeVer/$nodeFile" -OutFile $nodeZipPath -UseBasicParsing
        }
        $actualNodeSha = Get-FileSha256Hex -FilePath $nodeZipPath
        if ($actualNodeSha -ne $expectedNodeSha) {
            throw "SHA-256 mismatch for $nodeFile! Expected $expectedNodeSha, got $actualNodeSha"
        }
        Write-Host "  Verified SHA-256 ($actualNodeSha); extracting Node.js $nodeVer..."
        Expand-ZipStripTopFolder -ZipPath $nodeZipPath -DestinationDir $nodeTargetDir -StripPrefix "node-$nodeVer-win-x64/"
    }

    # 3. Portable emsdk locked at 3.1.56 (--embedded)
    $emsdkDir = Join-Path $ToolchainDir "emsdk"
    $emsdkPs1 = Join-Path $emsdkDir "emsdk.ps1"
    if (-not (Test-Path -LiteralPath $emsdkPs1)) {
        Write-Host "  Cloning emsdk tag 3.1.56 (--depth 1)..."
        Invoke-LoggedCommand -ExePath $GitExe -Arguments @("clone", "--depth", "1", "--single-branch", "--branch", "3.1.56", "https://github.com/emscripten-core/emsdk.git", $emsdkDir) -LogFile $logFile
    }

    . (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")
    $emppBat = Join-Path $emsdkDir "upstream\emscripten\em++.bat"
    if ((-not (Test-Path -LiteralPath $emppBat)) -or (-not (Test-Path -LiteralPath (Join-Path $emsdkDir ".emscripten")))) {
        # Bootstrap emsdk's official portable 64-bit Python if host has no real python.exe after stripping WindowsApps
        $emsdkPyExe = Join-Path $emsdkDir "python\3.9.2-nuget_64bit\python.exe"
        if (-not (Test-Path -LiteralPath $emsdkPyExe)) {
            $bootPyDir = Join-Path $ToolchainDir "bootstrap-python"
            $bootPyExe = Join-Path $bootPyDir "python.exe"
            if (-not (Test-Path -LiteralPath $bootPyExe)) {
                $emsdkDlDir = Join-Path $emsdkDir "downloads"
                Ensure-Directory -DirPath $emsdkDlDir
                $pyZip = Join-Path $emsdkDlDir "python-3.9.2-4-amd64+pywin32.zip"
                if (-not (Test-Path -LiteralPath $pyZip)) {
                    Write-Host "  Downloading official Emscripten portable Python 3.9.2-64bit..."
                    Invoke-WebRequest -Uri "https://storage.googleapis.com/webassembly/emscripten-releases-builds/deps/python-3.9.2-4-amd64+pywin32.zip" -OutFile $pyZip -UseBasicParsing
                }
                Expand-ZipStripTopFolder -ZipPath $pyZip -DestinationDir $bootPyDir -StripPrefix ""
            }
            $emsdkPyExe = $bootPyExe
        }

        $emsdkPyScript = Join-Path $emsdkDir "emsdk.py"
        Write-Host "  Installing & activating emsdk 3.1.56 (--embedded) via $emsdkPyExe..."
        Invoke-LoggedCommand -ExePath $emsdkPyExe -Arguments @($emsdkPyScript, "install", "3.1.56") -LogFile $logFile -WorkingDirectory $emsdkDir
        Invoke-LoggedCommand -ExePath $emsdkPyExe -Arguments @($emsdkPyScript, "activate", "--embedded", "3.1.56") -LogFile $logFile -WorkingDirectory $emsdkDir
    }

    # Ensure .emscripten points NODE_JS to our Node.js v22.14.0 LTS (supports Wasm Native EH + SIMD128 + 4GB natively)
    $emConfigFile = Join-Path $emsdkDir ".emscripten"
    if (Test-Path -LiteralPath $emConfigFile) {
        $cfgRaw = Get-Content -LiteralPath $emConfigFile -Raw -Encoding UTF8
        $nodeV22Fwd = "$WasmSdkRootFwd/toolchain/node/node.exe"
        $updatedCfg = [regex]::Replace($cfgRaw, "(?m)^NODE_JS\s*=.*$", "NODE_JS = '$nodeV22Fwd'")
        if ($updatedCfg -ne $cfgRaw) {
            [System.IO.File]::WriteAllText($emConfigFile, $updatedCfg, [System.Text.UTF8Encoding]::new($false))
        }
    }

    # Reload environment now that emsdk python + clang + emscripten exist
    . (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")

    # 4. 3-Second ABI + Wasm Native EH + SIMD128 + 4GB/2GB Memory Ceiling Probe (also pre-warms EM_CACHE for LTO+WasmEH!)
    $probeDir = Join-Path $BuildRoot "probe"
    Ensure-Directory -DirPath $probeDir

    $libThrowCpp = Join-Path $probeDir "lib_throw.cpp"
    $mainCatchCpp = Join-Path $probeDir "main_catch.cpp"

    [System.IO.File]::WriteAllText($libThrowCpp, @'
#include <wasm_simd128.h>
#include <stdexcept>
#include <string>

struct ProbeRttiException : public std::runtime_error {
    int errorCode = 0;
    ProbeRttiException(const std::string& msg, int c) : std::runtime_error(msg), errorCode(c) {}
};

float probeSimdAddDot(const float* a, const float* b) {
    v128_t va = wasm_v128_load(a);
    v128_t vb = wasm_v128_load(b);
    v128_t vc = wasm_f32x4_add(va, vb);
    return wasm_f32x4_extract_lane(vc, 0) + wasm_f32x4_extract_lane(vc, 1) +
           wasm_f32x4_extract_lane(vc, 2) + wasm_f32x4_extract_lane(vc, 3);
}

void probeThrowCrossTu(int trigger) {
    if (trigger == 42) {
        throw ProbeRttiException("WASM_NATIVE_EH_RTTI_OK", 2026);
    }
}
'@, [System.Text.UTF8Encoding]::new($false))

    [System.IO.File]::WriteAllText($mainCatchCpp, @'
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

struct ProbeRttiException : public std::runtime_error {
    int errorCode = 0;
    ProbeRttiException(const std::string& msg, int c) : std::runtime_error(msg), errorCode(c) {}
};

float probeSimdAddDot(const float* a, const float* b);
void probeThrowCrossTu(int trigger);

int main() {
    static_assert(sizeof(void*) == 4, "Expected wasm32 pointer width");
    alignas(16) const float a[4] = {1.5f, 2.5f, 3.5f, 4.5f};
    alignas(16) const float b[4] = {10.0f, 20.0f, 30.0f, 40.0f};
    const float sum = probeSimdAddDot(a, b);
    if (sum != 112.0f) return 10;

    bool caughtRtti = false;
    try {
        probeThrowCrossTu(42);
    } catch (const ProbeRttiException& ex) {
        caughtRtti = (ex.errorCode == 2026 && std::string(ex.what()) == "WASM_NATIVE_EH_RTTI_OK");
    }
    if (!caughtRtti) return 11;

    // Verify dynamic linear memory growth past INITIAL_MEMORY (64 MiB -> ~96 MiB)
    std::vector<std::uint8_t> growBlock(48U * 1024U * 1024U, 0x5AU);
    if (growBlock.front() != 0x5AU || growBlock.back() != 0x5AU) return 12;

    std::puts("W1_1_PROBE_OK");
    return 0;
}
'@, [System.Text.UTF8Encoding]::new($false))

    $emccBat = Join-Path $emsdkDir "upstream\emscripten\emcc.bat"
    $libThrowObj = Join-Path $probeDir "lib_throw.o"
    $mainCatchObj = Join-Path $probeDir "main_catch.o"
    $probeMjs = Join-Path $probeDir "probe_abi_eh_simd.mjs"

    Invoke-LoggedCommand -ExePath $emppBat -Arguments @("-O3", "-flto", "-fwasm-exceptions", "-msimd128", "-DNDEBUG", "-c", $libThrowCpp, "-o", $libThrowObj) -LogFile $logFile
    Invoke-LoggedCommand -ExePath $emppBat -Arguments @("-O3", "-flto", "-fwasm-exceptions", "-msimd128", "-DNDEBUG", "-c", $mainCatchCpp, "-o", $mainCatchObj) -LogFile $logFile

    $probedMaxMem = [int64]4294967296
    $probePassed = $false
    foreach ($candMem in @([int64]4294967296, [int64]2147483648)) {
        Write-Host "  Testing ABI + Wasm-EH + SIMD128 + IDBFS sysroot with MAXIMUM_MEMORY=$candMem..."
        Invoke-LoggedCommand -ExePath $emppBat -Arguments @(
            "-O3", "-flto", "-Wl,--lto-O3", "-fwasm-exceptions", "-msimd128", "-Wl,--gc-sections",
            "-sALLOW_MEMORY_GROWTH=1",
            "-sINITIAL_MEMORY=67108864",
            "-sMAXIMUM_MEMORY=$candMem",
            "-sENVIRONMENT=worker,node",
            "-sFILESYSTEM=1",
            "-lidbfs.js",
            $libThrowObj, $mainCatchObj,
            "-o", $probeMjs
        ) -LogFile $logFile

        $prevEap = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        $probeUrl = ([System.Uri]::new($probeMjs)).AbsoluteUri
        $probeOut = & $nodeExe "--input-type=module" "-e" "import mod from '$probeUrl'; await mod();" 2>&1 | ForEach-Object { "$_" }
        $probeExit = $LASTEXITCODE
        $ErrorActionPreference = $prevEap
        [System.IO.File]::AppendAllText($logFile, ($probeOut -join "`r`n") + "`r`n", [System.Text.Encoding]::UTF8)

        if ($probeExit -eq 0 -and (($probeOut -join "`n") -match "W1_1_PROBE_OK")) {
            $probedMaxMem = $candMem
            $probePassed = $true
            Write-Host "  [PASS] W1-1 Probe succeeded with wasmMaxMemoryBytes = $probedMaxMem"
            break
        } else {
            Write-Host "  [INFO] MAXIMUM_MEMORY=$candMem declined on host ($probeExit); trying deterministic 2 GiB fallback..."
        }
    }

    if (-not $probePassed) {
        throw "W1-1 ABI/EH/SIMD/Memory probe failed!"
    }

    $emsdkCommit = (& $GitExe -C $emsdkDir rev-parse HEAD).Trim()
    Write-StepCheckpoint `
        -CheckpointPath $ckpt `
        -StepId "W1-1" `
        -WasmSdkRoot $WasmSdkRoot `
        -SourceCommit $emsdkCommit `
        -ExtraFields @{ wasmMaxMemoryBytes = $probedMaxMem; nodeVersion = "v22.14.0"; ninjaVersion = "1.12.1" } `
        -ArtifactRelPaths @(
            "toolchain/ninja/ninja.exe",
            "toolchain/node/node.exe",
            "toolchain/emsdk/.emscripten",
            "b/probe/probe_abi_eh_simd.mjs",
            "b/probe/probe_abi_eh_simd.wasm"
        )
    Write-Host "=== [W1-1 COMPLETE] Sealed $ckpt ==="
}

# ============================================================================
# STEP W1-2: Clean Eigen3 Copy + Qt 6.8.3 Core Headless Static Wasm
# ============================================================================
function Invoke-StepW1_2 {
    $ckpt = Join-Path $StateDir "W1-2-qtcore-wasm.ready.json"
    if ((-not $ForceRebuild) -and (Test-StepCheckpointReady -CheckpointPath $ckpt -WasmSdkRoot $WasmSdkRoot)) {
        Write-Host "[SKIP W1-2: VERIFIED READY] $ckpt"
        return
    }

    . (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")
    $cfgLog = Join-Path $LogsDir "W1-2-qt-configure.log"
    $bldLog = Join-Path $LogsDir "W1-2-qt-build.log"

    # 1. Copy header-only Eigen 3.4.0 cleanly from read-only SDK into out/wasm-sdk/install/eigen3
    $eigenDst = Join-Path $InstallDir "eigen3"
    if (-not (Test-Path -LiteralPath (Join-Path $eigenDst "share\eigen3\cmake\Eigen3Config.cmake"))) {
        Write-Host "=== [W1-2] Copying header-only Eigen 3.4.0 -> $eigenDst ==="
        $eigenSrc = Join-Path $RepoRoot "out\mini-cad-sdk\20261108_p1_01\eigen"
        Ensure-Directory -DirPath $eigenDst
        Copy-Item -Path (Join-Path $eigenSrc "*") -Destination $eigenDst -Recurse -Force
    }

    # 2. Shallow-clone qtbase v6.8.3 ONLY (~180 MB)
    $qtSrcDir = Join-Path $SrcDir "qtbase-6.8.3"
    if (-not (Test-Path -LiteralPath (Join-Path $qtSrcDir "CMakeLists.txt"))) {
        Write-Host "=== [W1-2] Shallow-cloning qtbase tag v6.8.3 ==="
        try {
            Invoke-LoggedCommand -ExePath $GitExe -Arguments @("clone", "--depth", "1", "--single-branch", "--branch", "v6.8.3", "https://code.qt.io/qt/qtbase.git", $qtSrcDir) -LogFile $cfgLog
        } catch {
            Write-Host "  Primary code.qt.io mirror slow/unreachable; falling back to https://github.com/qt/qtbase.git..."
            Invoke-LoggedCommand -ExePath $GitExe -Arguments @("clone", "--depth", "1", "--single-branch", "--branch", "v6.8.3", "https://github.com/qt/qtbase.git", $qtSrcDir) -LogFile $cfgLog
        }
    }

    $qtBuildDir = Join-Path $BuildRoot "qt"
    $qtInstallDir = Join-Path $InstallDir "qt-wasm"
    Ensure-Directory -DirPath $qtBuildDir

    $emcmakeBat = Join-Path $ToolchainDir "emsdk\upstream\emscripten\emcmake.bat"
    $emToolchain = "$WasmSdkRootFwd/toolchain/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
    $nodeExeFwd = "$WasmSdkRootFwd/toolchain/node/node.exe"
    $ninjaExe = Join-Path $ToolchainDir "ninja\ninja.exe"
    $qtHostPath = "$RepoRootFwd/out/mini-cad-sdk/20261108_p1_01/qt"

    if ($ForceRebuild -or (-not (Test-CMakeCacheMatchesAbi -BuildDir $qtBuildDir))) {
        Write-Host "=== [W1-2] Configuring qtbase v6.8.3 static headless Core for wasm-emscripten ==="
        $qtConfigureArgs = @(
            $CMakeExe,
            "-G", "Ninja",
            "-S", $qtSrcDir.Replace('\', '/'),
            "-B", $qtBuildDir.Replace('\', '/'),
            "-DTUBECAD_ABI_CONTRACT_SHA256:STRING=$script:AbiContractSha256",
            "-DCMAKE_TOOLCHAIN_FILE=$emToolchain",
            "-DCMAKE_CROSSCOMPILING_EMULATOR=$nodeExeFwd",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_INSTALL_PREFIX=$WasmSdkRootFwd/install/qt-wasm",
            "-DCMAKE_OBJECT_PATH_MAX=250",
            "-DCMAKE_JOB_POOLS=link=1",
            "-DCMAKE_JOB_POOL_LINK=link",
            "-DQT_HOST_PATH=$qtHostPath",
            "-DQT_HOST_PATH_CMAKE_DIR=$qtHostPath/lib/cmake",
            "-DQT_QMAKE_TARGET_MKSPEC=wasm-emscripten",
            "-DBUILD_SHARED_LIBS=OFF",
            "-DBUILD_WITH_PCH=OFF",
            "-DQT_BUILD_TESTS=OFF",
            "-DQT_BUILD_EXAMPLES=OFF",
            "-DQT_BUILD_BENCHMARKS=OFF",
            "-DQT_BUILD_DOCS=OFF",
            "-DQT_BUILD_TOOLS_BY_DEFAULT=OFF",
            "-DQT_GENERATE_SBOM=OFF",
            "-DFEATURE_wasm_exceptions=ON",
            "-DFEATURE_wasm_simd128=ON",
            "-DFEATURE_thread=OFF",
            "-DFEATURE_future=OFF",
            "-DFEATURE_concurrent=OFF",
            "-DFEATURE_gui=OFF",
            "-DFEATURE_widgets=OFF",
            "-DFEATURE_opengl=OFF",
            "-DFEATURE_network=OFF",
            "-DFEATURE_sql=OFF",
            "-DFEATURE_dbus=OFF",
            "-DFEATURE_xml=OFF",
            "-DFEATURE_printsupport=OFF",
            "-DFEATURE_testlib=OFF",
            "-DFEATURE_icu=OFF",
            "-DFEATURE_zstd=OFF",
            "-DFEATURE_glib=OFF",
            "-DFEATURE_openssl=OFF",
            "-DFEATURE_process=OFF",
            "-DFEATURE_system_zlib=OFF",
            "-DFEATURE_regularexpression=ON",
            "-DFEATURE_temporaryfile=ON",
            "-DFEATURE_cborstreamreader=ON",
            "-DFEATURE_cborstreamwriter=ON",
            "-DCMAKE_C_FLAGS=$UnifiedCompileFlags",
            "-DCMAKE_CXX_FLAGS=$UnifiedCompileFlags"
        )
        Invoke-LoggedCommand -ExePath $emcmakeBat -Arguments $qtConfigureArgs -LogFile $cfgLog
    } else {
        Write-Host "=== [W1-2] Resuming existing Ninja build in $qtBuildDir ==="
    }

    # Verify flag ordering in build.ninja (-fwasm-exceptions MUST appear AFTER any -fno-exceptions!)
    $ninjaText = Get-Content -LiteralPath (Join-Path $qtBuildDir "build.ninja") -Raw -Encoding UTF8
    $flagMatch = [regex]::Match($ninjaText, "FLAGS\s*=\s*.*?-fwasm-exceptions.*")
    if (-not $flagMatch.Success) {
        throw "W1-2 Verification Failed: -fwasm-exceptions missing from $qtBuildDir\build.ninja!"
    }
    $sampleLine = $flagMatch.Value
    $idxNoEh = $sampleLine.LastIndexOf("-fno-exceptions")
    $idxWasmEh = $sampleLine.LastIndexOf("-fwasm-exceptions")
    if ($idxNoEh -ge 0 -and $idxWasmEh -lt $idxNoEh) {
        throw "W1-2 Verification Failed: -fno-exceptions appears AFTER -fwasm-exceptions on compile line: $sampleLine"
    }

    Write-Host "=== [W1-2] Building & installing Qt 6.8.3 Core static Wasm (ninja -j3) ==="
    Invoke-LoggedCommand -ExePath $ninjaExe -Arguments @("-C", $qtBuildDir, "-j3") -LogFile $bldLog
    Invoke-LoggedCommand -ExePath $CMakeExe -Arguments @("--install", $qtBuildDir) -LogFile $bldLog

    # Gate checks on installed Qt6::Core
    $qconfigPath = Join-Path $qtInstallDir "include\QtCore\qconfig.h"
    $qtcoreCfgPath = Join-Path $qtInstallDir "include\QtCore\qtcore-config.h"
    $qconfigRaw = Get-Content -LiteralPath $qconfigPath -Raw -Encoding UTF8
    $qtcoreCfgRaw = Get-Content -LiteralPath $qtcoreCfgPath -Raw -Encoding UTF8

    if ($qconfigRaw -notmatch "#define\s+QT_FEATURE_wasm_exceptions\s+1") {
        throw "W1-2 Gate Failed: QT_FEATURE_wasm_exceptions != 1 in qconfig.h"
    }
    if ($qconfigRaw -notmatch "#define\s+QT_FEATURE_wasm_simd128\s+1") {
        throw "W1-2 Gate Failed: QT_FEATURE_wasm_simd128 != 1 in qconfig.h"
    }
    if ($qconfigRaw -notmatch "#define\s+QT_FEATURE_thread\s+-1") {
        throw "W1-2 Gate Failed: QT_FEATURE_thread != -1 in qconfig.h"
    }
    if ($qtcoreCfgRaw -notmatch "#define\s+QT_FEATURE_temporaryfile\s+1") {
        throw "W1-2 Gate Failed: QT_FEATURE_temporaryfile != 1 in qtcore-config.h"
    }

    # Verify 100% of _cmake_import_check_files_for_* referenced in installed Qt6 CMake targets exist
    $qtTargetFiles = Get-ChildItem -Path (Join-Path $qtInstallDir "lib\cmake") -Filter "*Targets-*.cmake" -Recurse
    $checkedArchives = New-Object System.Collections.Generic.List[string]
    $checkedArchives.Add("install/eigen3/share/eigen3/cmake/Eigen3Config.cmake")
    $checkedArchives.Add("install/qt-wasm/lib/cmake/Qt6/Qt6Config.cmake")
    $checkedArchives.Add("install/qt-wasm/lib/cmake/Qt6Core/Qt6CoreConfig.cmake")
    $checkedArchives.Add("install/qt-wasm/include/QtCore/qconfig.h")
    $checkedArchives.Add("install/qt-wasm/include/QtCore/qtcore-config.h")

    $qtPrefixFwd = "$WasmSdkRootFwd/install/qt-wasm"
    foreach ($tf in $qtTargetFiles) {
        $tfRaw = Get-Content -LiteralPath $tf.FullName -Raw -Encoding UTF8
        $matches = [regex]::Matches($tfRaw, '\$\{_IMPORT_PREFIX\}/([^\s";\)]+)')
        foreach ($m in $matches) {
            $subRel = $m.Groups[1].Value
            $absFile = Join-Path $qtInstallDir ($subRel.Replace('/', '\'))
            if (-not (Test-Path -LiteralPath $absFile)) {
                throw "W1-2 Gate Failed: CMake target file $($tf.Name) references missing file $absFile"
            }
            $sdkRel = "install/qt-wasm/$subRel"
            if (-not $checkedArchives.Contains($sdkRel)) {
                $checkedArchives.Add($sdkRel)
            }
        }
    }

    if (-not (Test-Path -LiteralPath (Join-Path $qtInstallDir "lib\libQt6Core.a"))) {
        throw "W1-2 Gate Failed: libQt6Core.a missing!"
    }

    $qtCommit = (& $GitExe -C $qtSrcDir rev-parse HEAD).Trim()
    Write-StepCheckpoint `
        -CheckpointPath $ckpt `
        -StepId "W1-2" `
        -WasmSdkRoot $WasmSdkRoot `
        -SourceCommit $qtCommit `
        -ArtifactRelPaths $checkedArchives.ToArray()
    Write-Host "=== [W1-2 COMPLETE] Sealed $ckpt ($($checkedArchives.Count) verified artifacts) ==="
}

# ============================================================================
# STEP W1-3: OCCT 7.9.0 Headless Static Wasm (NO -DNo_Exception, 27 libTK*.a)
# ============================================================================
function Invoke-StepW1_3 {
    $ckpt = Join-Path $StateDir "W1-3-occt-wasm.ready.json"
    if ((-not $ForceRebuild) -and (Test-StepCheckpointReady -CheckpointPath $ckpt -WasmSdkRoot $WasmSdkRoot)) {
        Write-Host "[SKIP W1-3: VERIFIED READY] $ckpt"
        return
    }

    . (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")
    $cfgLog = Join-Path $LogsDir "W1-3-occt-configure.log"
    $bldLog = Join-Path $LogsDir "W1-3-occt-build.log"

    $occtSrcDir = Join-Path $SrcDir "occt-7.9.0"
    if (-not (Test-Path -LiteralPath (Join-Path $occtSrcDir "CMakeLists.txt"))) {
        $occtRepoUrl = "https://github.com/Open-Cascade-SAS/OCCT.git"
        Write-Host "=== [W1-3] Shallow-cloning OCCT tag V7_9_0 from $occtRepoUrl ==="
        if (-not (Test-Path -LiteralPath $occtSrcDir)) {
            Invoke-LoggedCommand -ExePath $GitExe -Arguments @("-c", "credential.helper=", "clone", "--depth", "1", "--single-branch", "--branch", "V7_9_0", $occtRepoUrl, $occtSrcDir) -LogFile $cfgLog
        } else {
            if (-not (Test-Path -LiteralPath (Join-Path $occtSrcDir ".git"))) {
                Invoke-LoggedCommand -ExePath $GitExe -Arguments @("init", $occtSrcDir) -LogFile $cfgLog
            }
            $hasOrigin = (& $GitExe -C $occtSrcDir remote) -contains "origin"
            if ($hasOrigin) {
                Invoke-LoggedCommand -ExePath $GitExe -Arguments @("-C", $occtSrcDir, "remote", "set-url", "origin", $occtRepoUrl) -LogFile $cfgLog
            } else {
                Invoke-LoggedCommand -ExePath $GitExe -Arguments @("-C", $occtSrcDir, "remote", "add", "origin", $occtRepoUrl) -LogFile $cfgLog
            }
            Invoke-LoggedCommand -ExePath $GitExe -Arguments @("-C", $occtSrcDir, "-c", "credential.helper=", "fetch", "--depth", "1", "origin", "tag", "V7_9_0") -LogFile $cfgLog
            Invoke-LoggedCommand -ExePath $GitExe -Arguments @("-C", $occtSrcDir, "checkout", "FETCH_HEAD") -LogFile $cfgLog
        }
    }

    $occtBuildDir = Join-Path $BuildRoot "occt"
    $occtInstallDir = Join-Path $InstallDir "occt-wasm"
    Ensure-Directory -DirPath $occtBuildDir

    $emcmakeBat = Join-Path $ToolchainDir "emsdk\upstream\emscripten\emcmake.bat"
    $emToolchain = "$WasmSdkRootFwd/toolchain/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
    $nodeExeFwd = "$WasmSdkRootFwd/toolchain/node/node.exe"
    $ninjaExe = Join-Path $ToolchainDir "ninja\ninja.exe"

    $required27Toolkits = @(
        "TKernel", "TKMath", "TKG2d", "TKG3d", "TKGeomBase", "TKBRep",
        "TKGeomAlgo", "TKTopAlgo", "TKPrim", "TKShHealing", "TKBO", "TKBool",
        "TKFillet", "TKOffset", "TKMesh", "TKHLR", "TKService", "TKV3d",
        "TKCDF", "TKLCAF", "TKCAF", "TKVCAF", "TKDE", "TKXSBase",
        "TKXCAF", "TKDESTEP", "TKDESTL"
    )

    if ($ForceRebuild -or (-not (Test-CMakeCacheMatchesAbi -BuildDir $occtBuildDir))) {
        Write-Host "=== [W1-3] Configuring OCCT 7.9.0 static headless Wasm (BUILD_RELEASE_DISABLE_EXCEPTIONS=OFF) ==="
        $moduleArgs = if ($UseOcctMinimal27Closure) {
            @(
                "-DBUILD_MODULE_FoundationClasses=OFF",
                "-DBUILD_MODULE_ModelingData=OFF",
                "-DBUILD_MODULE_ModelingAlgorithms=OFF",
                "-DBUILD_MODULE_ApplicationFramework=OFF",
                "-DBUILD_MODULE_DataExchange=OFF",
                "-DBUILD_MODULE_Visualization=OFF",
                ("-DBUILD_ADDITIONAL_TOOLKITS=" + ($required27Toolkits -join ";"))
            )
        } else {
            @(
                "-DBUILD_MODULE_FoundationClasses=ON",
                "-DBUILD_MODULE_ModelingData=ON",
                "-DBUILD_MODULE_ModelingAlgorithms=ON",
                "-DBUILD_MODULE_ApplicationFramework=ON",
                "-DBUILD_MODULE_DataExchange=ON",
                "-DBUILD_MODULE_Visualization=OFF",
                "-DBUILD_ADDITIONAL_TOOLKITS=TKService;TKV3d;TKVCAF"
            )
        }

        $occtConfigureArgs = @(
            $CMakeExe,
            "-G", "Ninja",
            "-S", $occtSrcDir.Replace('\', '/'),
            "-B", $occtBuildDir.Replace('\', '/'),
            "-DTUBECAD_ABI_CONTRACT_SHA256:STRING=$script:AbiContractSha256",
            "-DCMAKE_TOOLCHAIN_FILE=$emToolchain",
            "-DCMAKE_CROSSCOMPILING_EMULATOR=$nodeExeFwd",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_INSTALL_PREFIX=$WasmSdkRootFwd/install/occt-wasm",
            "-DINSTALL_DIR=$WasmSdkRootFwd/install/occt-wasm",
            "-DINSTALL_DIR_LAYOUT=Unix",
            "-DINSTALL_DIR_CMAKE=lib/cmake/opencascade",
            "-DCMAKE_OBJECT_PATH_MAX=250",
            "-DCMAKE_JOB_POOLS=link=1",
            "-DCMAKE_JOB_POOL_LINK=link",
            "-DBUILD_LIBRARY_TYPE=Static",
            "-DBUILD_RELEASE_DISABLE_EXCEPTIONS=OFF"
        ) + $moduleArgs + @(
            "-DBUILD_MODULE_DETools=OFF",
            "-DBUILD_MODULE_Draw=OFF",
            "-DBUILD_DOC_Overview=OFF",
            "-DBUILD_SAMPLES_QT=OFF",
            "-DBUILD_Inspector=OFF",
            "-DUSE_OPENGL=OFF",
            "-DUSE_GLES2=OFF",
            "-DUSE_XLIB=OFF",
            "-DUSE_FREETYPE=OFF",
            "-DUSE_VTK=OFF",
            "-DUSE_FREEIMAGE=OFF",
            "-DUSE_FFMPEG=OFF",
            "-DUSE_OPENVR=OFF",
            "-DUSE_TBB=OFF",
            "-DUSE_TCL=OFF",
            "-DUSE_TK=OFF",
            "-DUSE_DRACO=OFF",
            "-DUSE_RAPIDJSON=OFF",
            "-DUSE_D3D=OFF",
            "-DCMAKE_C_FLAGS=$UnifiedCompileFlags",
            "-DCMAKE_CXX_FLAGS=$UnifiedCompileFlags"
        )
        Invoke-LoggedCommand -ExePath $emcmakeBat -Arguments $occtConfigureArgs -LogFile $cfgLog
    } else {
        Write-Host "=== [W1-3] Resuming existing Ninja build in $occtBuildDir ==="
    }

    Write-Host "=== [W1-3] Building & installing OCCT 7.9.0 static Wasm (ninja -j3) ==="
    Invoke-LoggedCommand -ExePath $ninjaExe -Arguments @("-C", $occtBuildDir, "-j3") -LogFile $bldLog
    Invoke-LoggedCommand -ExePath $CMakeExe -Arguments @("--install", $occtBuildDir) -LogFile $bldLog

    # 1. Verify NO No_Exception in OpenCASCADECompileDefinitionsAndFlags-release.cmake
    $occtFlagsCmake = Join-Path $occtInstallDir "lib\cmake\opencascade\OpenCASCADECompileDefinitionsAndFlags-release.cmake"
    if (-not (Test-Path -LiteralPath $occtFlagsCmake)) {
        throw "W1-3 Gate Failed: Missing $occtFlagsCmake"
    }
    $occtFlagsRaw = Get-Content -LiteralPath $occtFlagsCmake -Raw -Encoding UTF8
    if ($occtFlagsRaw -match "No_Exception") {
        throw "W1-3 Gate Failed: FORBIDDEN -DNo_Exception detected in $occtFlagsCmake!"
    }

    # 2. Verify all 27 mandatory libTK*.a exist and are non-empty
    $occtArtifactRels = New-Object System.Collections.Generic.List[string]
    $occtArtifactRels.Add("install/occt-wasm/lib/cmake/opencascade/OpenCASCADEConfig.cmake")
    $occtArtifactRels.Add("install/occt-wasm/lib/cmake/opencascade/OpenCASCADECompileDefinitionsAndFlags-release.cmake")
    foreach ($tk in $required27Toolkits) {
        $libRel = "install/occt-wasm/lib/lib$tk.a"
        $libAbs = Join-Path $WasmSdkRoot ($libRel.Replace('/', '\'))
        if (-not (Test-Path -LiteralPath $libAbs)) {
            throw "W1-3 Gate Failed: Mandatory static archive missing: $libRel"
        }
        if ((Get-Item -LiteralPath $libAbs).Length -le 0) {
            throw "W1-3 Gate Failed: Mandatory static archive is empty: $libRel"
        }
        $occtArtifactRels.Add($libRel)
    }

    # 3. Verify 6 forbidden OpenGL/VTK/Draw toolkits are 100% ABSENT
    $forbiddenToolkits = @("libTKOpenGl.a", "libTKOpenGles.a", "libTKIVtk.a", "libTKD3DHost.a", "libTKMeshVS.a", "libTKDraw.a")
    foreach ($badLib in $forbiddenToolkits) {
        $badPath = Join-Path $occtInstallDir "lib\$badLib"
        if (Test-Path -LiteralPath $badPath) {
            throw "W1-3 Gate Failed: Forbidden graphics/Draw archive present: $badPath"
        }
    }

    $occtCommit = (& $GitExe -C $occtSrcDir rev-parse HEAD).Trim()
    Write-StepCheckpoint `
        -CheckpointPath $ckpt `
        -StepId "W1-3" `
        -WasmSdkRoot $WasmSdkRoot `
        -SourceCommit $occtCommit `
        -ArtifactRelPaths $occtArtifactRels.ToArray()
    Write-Host "=== [W1-3 COMPLETE] Sealed $ckpt (27/27 libTK*.a verified, 0 No_Exception, 0 OpenGL/VTK) ==="
}

# ============================================================================
# STEP W1-4: tubecad_kernel_wasm (Layer 1-2 + src/wasm) + Brotli .wasm.br + Manifest
# ============================================================================
function Test-W1_4InputsNewerThanDist {
    param([Parameter(Mandatory = $true)][string]$CheckpointPath)
    if (-not (Test-Path -LiteralPath $CheckpointPath)) { return $true }
    $sealUtc = (Get-Item -LiteralPath $CheckpointPath).LastWriteTimeUtc

    foreach ($single in @(
        (Join-Path $RepoRoot "CMakeLists.txt"),
        (Join-Path $RepoRoot "cmake\TubeCADWasm.cmake"),
        (Join-Path $PSScriptRoot "compress_wasm_brotli.mjs")
    )) {
        if ((Test-Path -LiteralPath $single) -and ((Get-Item -LiteralPath $single).LastWriteTimeUtc -gt $sealUtc)) {
            return $true
        }
    }

    $watchDirs = @(
        (Join-Path $RepoRoot "src\wasm"),
        (Join-Path $RepoRoot "libs\TubeCAD.Scan"),
        (Join-Path $RepoRoot "libs\TubeCAD.Geometry"),
        (Join-Path $RepoRoot "libs\TubeCAD.Solver"),
        (Join-Path $RepoRoot "libs\TubeCAD.Parametric"),
        (Join-Path $RepoRoot "libs\TubeCAD.Model"),
        (Join-Path $RepoRoot "libs\TubeCAD.SubDCore"),
        (Join-Path $RepoRoot "libs\TubeCAD.SurfaceBRep"),
        (Join-Path $RepoRoot "libs\TubeCAD.TubeCore"),
        (Join-Path $RepoRoot "libs\TubeCAD.SheetMetalCore"),
        (Join-Path $RepoRoot "libs\TubeCAD.Workspace")
    )
    foreach ($wd in $watchDirs) {
        if (-not (Test-Path -LiteralPath $wd)) { continue }
        $newer = Get-ChildItem -LiteralPath $wd -Recurse -File |
            Where-Object { $_.LastWriteTimeUtc -gt $sealUtc } |
            Select-Object -First 1
        if ($null -ne $newer) {
            return $true
        }
    }
    return $false
}

function Assert-BrowserCleanWasmGlue {
    param([Parameter(Mandatory = $true)][string]$MjsPath)
    if (-not (Test-Path -LiteralPath $MjsPath)) {
        throw "W1-4 Gate Failed: Missing $MjsPath"
    }
    $mjsRaw = Get-Content -LiteralPath $MjsPath -Raw -Encoding UTF8
    if ($mjsRaw -match "(?m)^\s*import\s+.*\bfrom\s+['`"](?:node:)?module['`"]") {
        throw "W1-4 Gate Failed: $MjsPath contains a top-level Node-only static import from 'module' that breaks Browser Web Workers! Ensure -sENVIRONMENT=web,worker,node."
    }
    if ($mjsRaw -match "emscripten_fetch") {
        throw "W1-4 Gate Failed: $MjsPath contains forbidden emscripten_fetch glue!"
    }
    if ($mjsRaw -match "GL\.createContext|MAX_WEBGL_VERSION") {
        throw "W1-4 Gate Failed: $MjsPath contains forbidden WebGL context glue!"
    }
}

function Invoke-StepW1_4 {
    $ckpt = Join-Path $StateDir "W1-4-kernel-wasm.ready.json"
    $manifestPath = Join-Path $WasmSdkRoot "sdk-wasm-manifest.json"
    if ((-not $ForceRebuild) -and
        (Test-Path -LiteralPath $manifestPath) -and
        (Test-StepCheckpointReady -CheckpointPath $ckpt -WasmSdkRoot $WasmSdkRoot) -and
        (-not (Test-W1_4InputsNewerThanDist -CheckpointPath $ckpt))) {
        Assert-BrowserCleanWasmGlue -MjsPath (Join-Path $DistDir "tubecad_kernel.mjs")
        Write-Host "[SKIP W1-4: VERIFIED READY] $ckpt"
        return
    }

    . (Join-Path $PSScriptRoot "Enter-WasmEnv.ps1")
    $cfgLog = Join-Path $LogsDir "W1-4-kernel-configure.log"
    $bldLog = Join-Path $LogsDir "W1-4-kernel-build.log"

    $w1_1Json = Get-Content -LiteralPath (Join-Path $StateDir "W1-1-toolchain.ready.json") -Raw -Encoding UTF8 | ConvertFrom-Json
    $maxMemBytes = [int64]$w1_1Json.wasmMaxMemoryBytes
    if ($maxMemBytes -le 0) { $maxMemBytes = [int64]4294967296 }

    $kernelBuildDir = Join-Path $BuildRoot "kernel"
    Ensure-Directory -DirPath $kernelBuildDir
    Ensure-Directory -DirPath $DistDir

    $emcmakeBat = Join-Path $ToolchainDir "emsdk\upstream\emscripten\emcmake.bat"
    $emToolchain = "$WasmSdkRootFwd/toolchain/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
    $nodeExe = Join-Path $ToolchainDir "node\node.exe"
    $nodeExeFwd = "$WasmSdkRootFwd/toolchain/node/node.exe"
    $ninjaExe = Join-Path $ToolchainDir "ninja\ninja.exe"

    if ($ForceRebuild -or (-not (Test-CMakeCacheMatchesAbi -BuildDir $kernelBuildDir))) {
        Write-Host "=== [W1-4] Configuring TubeCAD Wasm Kernel ($RepoRootFwd -> $kernelBuildDir) ==="
        $kernelCfgArgs = @(
            $CMakeExe,
            "-G", "Ninja",
            "-S", $RepoRootFwd,
            "-B", $kernelBuildDir.Replace('\', '/'),
            "-DTUBECAD_ABI_CONTRACT_SHA256:STRING=$script:AbiContractSha256",
            "-DCMAKE_TOOLCHAIN_FILE=$emToolchain",
            "-DCMAKE_CROSSCOMPILING_EMULATOR=$nodeExeFwd",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_OBJECT_PATH_MAX=250",
            "-DCMAKE_JOB_POOLS=link=1",
            "-DCMAKE_JOB_POOL_LINK=link",
            "-DTUBECAD_WASM_SDK_ROOT=$WasmSdkRootFwd/install",
            "-DTUBECAD_WASM_DIST_DIR=$WasmSdkRootFwd/dist",
            "-DTUBECAD_WASM_MAX_MEMORY=$maxMemBytes"
        )
        Invoke-LoggedCommand -ExePath $emcmakeBat -Arguments $kernelCfgArgs -LogFile $cfgLog
    }

    Write-Host "=== [W1-4] Building tubecad_kernel_wasm (ninja -j3) ==="
    Invoke-LoggedCommand -ExePath $ninjaExe -Arguments @("-C", $kernelBuildDir, "-j3") -LogFile $bldLog

    # Ensure tubecad_kernel.d.ts is always byte-identical to src/wasm/tubecad_kernel.d.ts
    $srcDts = Join-Path $RepoRoot "src\wasm\tubecad_kernel.d.ts"
    $dstDts = Join-Path $DistDir "tubecad_kernel.d.ts"
    if ((-not (Test-Path -LiteralPath $dstDts)) -or ((Get-FileSha256Hex -FilePath $srcDts) -ne (Get-FileSha256Hex -FilePath $dstDts))) {
        Copy-Item -LiteralPath $srcDts -Destination $dstDts -Force
    }

    # Verify browser/worker ESM cleanliness (0 Node-only top-level imports, 0 emscripten_fetch, 0 WebGL glue)
    Assert-BrowserCleanWasmGlue -MjsPath (Join-Path $DistDir "tubecad_kernel.mjs")

    # Compress to .wasm.br (Brotli quality 11) and verify round-trip SHA-256
    Write-Host "=== [W1-4] Compressing tubecad_kernel.wasm -> tubecad_kernel.wasm.br (Brotli q=11) ==="
    $brotliScript = Join-Path $PSScriptRoot "compress_wasm_brotli.mjs"
    Invoke-LoggedCommand -ExePath $nodeExe -Arguments @($brotliScript) -LogFile $bldLog

    $repoCommit = (& $GitExe -C $RepoRoot rev-parse HEAD).Trim()
    $distArtifacts = @(
        "dist/tubecad_kernel.mjs",
        "dist/tubecad_kernel.wasm",
        "dist/tubecad_kernel.wasm.br",
        "dist/tubecad_kernel.d.ts"
    )
    Write-StepCheckpoint `
        -CheckpointPath $ckpt `
        -StepId "W1-4" `
        -WasmSdkRoot $WasmSdkRoot `
        -SourceCommit $repoCommit `
        -ExtraFields @{ wasmMaxMemoryBytes = $maxMemBytes } `
        -ArtifactRelPaths $distArtifacts

    # Emit global sdk-wasm-manifest.json atomically via .tmp -> Move-Item -Force
    $s1 = Get-Content -LiteralPath (Join-Path $StateDir "W1-1-toolchain.ready.json") -Raw -Encoding UTF8 | ConvertFrom-Json
    $s2 = Get-Content -LiteralPath (Join-Path $StateDir "W1-2-qtcore-wasm.ready.json") -Raw -Encoding UTF8 | ConvertFrom-Json
    $s3 = Get-Content -LiteralPath (Join-Path $StateDir "W1-3-occt-wasm.ready.json") -Raw -Encoding UTF8 | ConvertFrom-Json
    $s4 = Get-Content -LiteralPath $ckpt -Raw -Encoding UTF8 | ConvertFrom-Json

    $manifestObj = [ordered]@{
        schemaVersion      = 1
        specId             = "SPEC-WEB-P1-v1.0"
        generatedUtc       = [DateTime]::UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ")
        emsdkVersion       = "3.1.56"
        nodeVersion        = "v22.14.0"
        qtVersion          = "6.8.3"
        occtVersion        = "7.9.0"
        eigenVersion       = "3.4.0"
        abiContractString  = $script:AbiContractString
        abiContractSha256  = $script:AbiContractSha256
        wasmMaxMemoryBytes = $maxMemBytes
        steps              = [ordered]@{
            "W1-1" = $s1
            "W1-2" = $s2
            "W1-3" = $s3
            "W1-4" = $s4
        }
    }
    Write-AtomicUtf8File -FilePath $manifestPath -Content ($manifestObj | ConvertTo-Json -Depth 10)
    Write-Host "=== [W1-4 COMPLETE] Sealed $ckpt and $manifestPath ==="
}

$buildMutex = New-Object System.Threading.Mutex($false, "Local\TubeCAD_WebP1_BuildSdk_Mutex")
$mutexAcquired = $false
try {
    try {
        $mutexAcquired = $buildMutex.WaitOne()
    } catch [System.Threading.AbandonedMutexException] {
        $mutexAcquired = $true
    }

    switch ($Step) {
        "W1-1" { Invoke-StepW1_1 }
        "W1-2" { Invoke-StepW1_2 }
        "W1-3" { Invoke-StepW1_3 }
        "W1-4" { Invoke-StepW1_4 }
        "All"  {
            Invoke-StepW1_1
            Invoke-StepW1_2
            Invoke-StepW1_3
            Invoke-StepW1_4
        }
    }
} finally {
    if ($mutexAcquired) {
        try { $buildMutex.ReleaseMutex() } catch {}
    }
    $buildMutex.Dispose()
}
