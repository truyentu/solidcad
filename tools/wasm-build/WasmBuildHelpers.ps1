# tools/wasm-build/WasmBuildHelpers.ps1
# Shared SHA-256 checkpoint, logging, zip extraction & zero-deletion helpers for Build-WasmSdk.ps1.

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$script:AbiContractString = "wasm32|emscripten-3.1.56|-O3 -flto -fwasm-exceptions -msimd128|NO_DISABLE_EXCEPTIONS"

function Get-StringSha256Hex {
    param([Parameter(Mandatory = $true)][string]$Text)
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($Text)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $hash = $sha.ComputeHash($bytes)
        return ([System.BitConverter]::ToString($hash)).Replace("-", "").ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

function Get-FileSha256Hex {
    param([Parameter(Mandatory = $true)][string]$FilePath)
    return (Get-FileHash -LiteralPath $FilePath -Algorithm SHA256).Hash.ToLowerInvariant()
}

$script:AbiContractSha256 = Get-StringSha256Hex -Text $script:AbiContractString

function Ensure-Directory {
    param([Parameter(Mandatory = $true)][string]$DirPath)
    if (-not (Test-Path -LiteralPath $DirPath)) {
        [void](New-Item -ItemType Directory -Path $DirPath -Force)
    }
}

function Invoke-LoggedCommand {
    param(
        [Parameter(Mandatory = $true)][string]$ExePath,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$LogFile,
        [string]$WorkingDirectory = ""
    )
    Ensure-Directory -DirPath (Split-Path -Parent $LogFile)
    $utf8NoBom = [System.Text.UTF8Encoding]::new($false)
    $cmdPreview = "`"$ExePath`" " + ($Arguments -join " ")
    $header = "[$([DateTime]::UtcNow.ToString('o'))] EXEC: $cmdPreview`r`n"
    [System.IO.File]::AppendAllText($LogFile, $header, $utf8NoBom)

    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $writer = New-Object System.IO.StreamWriter($LogFile, $true, $utf8NoBom)
    $writer.AutoFlush = $true
    try {
        if (-not [string]::IsNullOrWhiteSpace($WorkingDirectory)) {
            Push-Location -LiteralPath $WorkingDirectory
        }
        & $ExePath @Arguments 2>&1 | ForEach-Object {
            $line = if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.ToString() } else { [string]$_ }
            Write-Host $line
            $writer.WriteLine($line)
        }
        $exitCode = $LASTEXITCODE
    } finally {
        $writer.Dispose()
        if (-not [string]::IsNullOrWhiteSpace($WorkingDirectory)) {
            Pop-Location
        }
        $ErrorActionPreference = $prevEap
    }

    if ($exitCode -ne 0) {
        throw "Command failed with exit code $exitCode : $cmdPreview (see log: $LogFile)"
    }
}

function Test-StepCheckpointReady {
    param(
        [Parameter(Mandatory = $true)][string]$CheckpointPath,
        [Parameter(Mandatory = $true)][string]$WasmSdkRoot
    )
    if (-not (Test-Path -LiteralPath $CheckpointPath)) {
        return $false
    }
    try {
        $json = Get-Content -LiteralPath $CheckpointPath -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($json.schemaVersion -ne 1 -or $json.state -ne "READY") {
            return $false
        }
        if ($json.abiContractSha256 -ne $script:AbiContractSha256) {
            Write-Host "[CHECKPOINT INVALIDATED] ABI contract hash changed for $CheckpointPath"
            return $false
        }
        if ($null -eq $json.artifacts -or $json.artifacts.Count -eq 0) {
            return $false
        }
        foreach ($art in $json.artifacts) {
            $fullPath = Join-Path $WasmSdkRoot ($art.relPath.Replace('/', '\'))
            if (-not (Test-Path -LiteralPath $fullPath)) {
                Write-Host "[CHECKPOINT MISS] Missing artifact: $($art.relPath)"
                return $false
            }
            $item = Get-Item -LiteralPath $fullPath
            if ([int64]$item.Length -ne [int64]$art.byteLength) {
                Write-Host "[CHECKPOINT MISS] Size mismatch on $($art.relPath)"
                return $false
            }
            $actualHash = Get-FileSha256Hex -FilePath $fullPath
            if ($actualHash -ne $art.sha256) {
                Write-Host "[CHECKPOINT MISS] SHA-256 mismatch on $($art.relPath)"
                return $false
            }
        }
        return $true
    } catch {
        return $false
    }
}

function Write-AtomicUtf8File {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][string]$Content
    )
    Ensure-Directory -DirPath (Split-Path -Parent $FilePath)
    $tmpPath = "$FilePath.tmp"
    [System.IO.File]::WriteAllText($tmpPath, $Content, [System.Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $tmpPath -Destination $FilePath -Force
}

function Write-StepCheckpoint {
    param(
        [Parameter(Mandatory = $true)][string]$CheckpointPath,
        [Parameter(Mandatory = $true)][string]$StepId,
        [Parameter(Mandatory = $true)][string]$WasmSdkRoot,
        [Parameter(Mandatory = $true)][string[]]$ArtifactRelPaths,
        [string]$SourceCommit = "",
        [hashtable]$ExtraFields = @{}
    )
    Ensure-Directory -DirPath (Split-Path -Parent $CheckpointPath)
    $artifactsList = New-Object System.Collections.Generic.List[object]
    foreach ($rel in $ArtifactRelPaths) {
        $normRel = $rel.Replace('\', '/')
        $full = Join-Path $WasmSdkRoot ($normRel.Replace('/', '\'))
        if (-not (Test-Path -LiteralPath $full)) {
            throw "Cannot seal checkpoint $StepId : missing artifact $full"
        }
        $fi = Get-Item -LiteralPath $full
        if ($fi.Length -le 0) {
            throw "Cannot seal checkpoint $StepId : empty artifact $full"
        }
        $artifactsList.Add([ordered]@{
            relPath    = $normRel
            byteLength = [int64]$fi.Length
            sha256     = (Get-FileSha256Hex -FilePath $full)
        })
    }

    $payload = [ordered]@{
        schemaVersion     = 1
        stepId            = $StepId
        state             = "READY"
        completedUtc      = [DateTime]::UtcNow.ToString("yyyy-MM-ddTHH:mm:ssZ")
        emsdkVersion      = "3.1.56"
        abiContractString = $script:AbiContractString
        abiContractSha256 = $script:AbiContractSha256
        sourceCommit      = $SourceCommit
    }
    foreach ($k in $ExtraFields.Keys) {
        $payload[$k] = $ExtraFields[$k]
    }
    $payload["artifacts"] = $artifactsList

    $jsonText = $payload | ConvertTo-Json -Depth 8
    Write-AtomicUtf8File -FilePath $CheckpointPath -Content $jsonText
}

function Expand-ZipStripTopFolder {
    param(
        [Parameter(Mandatory = $true)][string]$ZipPath,
        [Parameter(Mandatory = $true)][string]$DestinationDir,
        [AllowEmptyString()][string]$StripPrefix = ""
    )
    Ensure-Directory -DirPath $DestinationDir
    $archive = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        foreach ($entry in $archive.Entries) {
            $relName = $entry.FullName.Replace('\', '/')
            if ($StripPrefix.Length -gt 0 -and $relName.StartsWith($StripPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                $relName = $relName.Substring($StripPrefix.Length)
            }
            if ([string]::IsNullOrWhiteSpace($relName)) {
                continue
            }
            $outPath = Join-Path $DestinationDir ($relName.Replace('/', '\'))
            if ($relName.EndsWith("/")) {
                Ensure-Directory -DirPath $outPath
            } else {
                Ensure-Directory -DirPath (Split-Path -Parent $outPath)
                [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $outPath, $true)
            }
        }
    } finally {
        $archive.Dispose()
    }
}

function Test-CMakeCacheMatchesAbi {
    param([Parameter(Mandatory = $true)][string]$BuildDir)
    $ninjaFile = Join-Path $BuildDir "build.ninja"
    $cacheFile = Join-Path $BuildDir "CMakeCache.txt"
    if ((-not (Test-Path -LiteralPath $ninjaFile)) -or (-not (Test-Path -LiteralPath $cacheFile))) {
        return $false
    }
    $raw = Get-Content -LiteralPath $cacheFile -Raw -Encoding UTF8
    return $raw.Contains("TUBECAD_ABI_CONTRACT_SHA256:STRING=$($script:AbiContractSha256)")
}
