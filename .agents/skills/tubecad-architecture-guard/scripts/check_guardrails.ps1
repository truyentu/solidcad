param(
    [string]$RepoRoot = "",
    [string]$BaselinePath = ""
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($RepoRoot)) {
    $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..\..")).Path
} else {
    $RepoRoot = (Resolve-Path $RepoRoot).Path
}

if ([string]::IsNullOrWhiteSpace($BaselinePath)) {
    $BaselinePath = Join-Path $PSScriptRoot "guardrails_baseline.json"
} else {
    $BaselinePath = (Resolve-Path $BaselinePath).Path
}

if (-not (Test-Path -LiteralPath $BaselinePath)) {
    Write-Error "GUARDRAIL_CONFIG_ERROR: Baseline file not found: $BaselinePath"
    exit 2
}

$baseline = Get-Content -LiteralPath $BaselinePath -Raw -Encoding UTF8 | ConvertFrom-Json
$maxCpp = [int]$baseline.limits.maxCppLines
$maxHeader = [int]$baseline.limits.maxHeaderLines

$ratchetMap = @{}
if ($null -ne $baseline.oversizedFileRatchet) {
    foreach ($prop in $baseline.oversizedFileRatchet.PSObject.Properties) {
        $ratchetMap[$prop.Name] = [int]$prop.Value
    }
}

$legacyCoreVtkSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
foreach ($p in $baseline.legacyCoreVtkAllowlist) {
    [void]$legacyCoreVtkSet.Add($p)
}

$violations = New-Object System.Collections.Generic.List[string]
$scannedFiles = 0
$scanRoots = @("src", "libs")

$qtWidgetPattern = '#\s*include\s*[<"](QtWidgets|QWidget|QMainWindow|QDialog|QApplication|QDockWidget|QToolBar|QMenuBar|QStatusBar|QMessageBox|QFileDialog|QAbstractButton|QPushButton|QToolButton|QCheckBox|QRadioButton|QLabel|QLineEdit|QTextEdit|QPlainTextEdit|QSpinBox|QDoubleSpinBox|QComboBox|QSlider|QSplitter|QStackedWidget|QTabWidget|QTreeWidget|QTreeView|QListWidget|QListView|QTableWidget|QTableView|QScrollArea|QGroupBox|QFrame|QLayout|QBoxLayout|QVBoxLayout|QHBoxLayout|QGridLayout|QFormLayout|QAction|QMenu|QGraphicsView|QGraphicsScene|QInputDialog|QProgressDialog|QStyle|QOpenGLWidget|QVTKOpenGL)'
$qtGuiPattern = '#\s*include\s*[<"](QtGui|QGuiApplication|QPainter|QPixmap|QImage|QIcon|QMouseEvent|QKeyEvent|QWheelEvent|QFontMetrics|QPalette)'
$vtkPattern = '#\s*include\s*[<"]vtk'
$deadStubPattern = 'TODO_STUB|not implemented yet|throw\s+std::logic_error\s*\(\s*"not implemented'

function Test-ExcludedPath {
    param([string]$RelPath, [object[]]$Subpaths)
    $padded = "/" + $RelPath
    foreach ($sub in $Subpaths) {
        if ($padded.IndexOf($sub, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) {
            return $true
        }
    }
    return $false
}

function Test-HasPrefix {
    param([string]$RelPath, [object[]]$Prefixes)
    foreach ($pref in $Prefixes) {
        if ($RelPath.StartsWith($pref, [System.StringComparison]::OrdinalIgnoreCase)) {
            return $true
        }
    }
    return $false
}

foreach ($dirName in $scanRoots) {
    $fullDir = Join-Path $RepoRoot $dirName
    if (-not (Test-Path -LiteralPath $fullDir)) { continue }

    $files = Get-ChildItem -LiteralPath $fullDir -Recurse -File | Where-Object {
        $_.Extension -in @(".cpp", ".h", ".hpp")
    }

    foreach ($file in $files) {
        $rel = $file.FullName.Substring($RepoRoot.Length + 1).Replace('\', '/')
        if (Test-ExcludedPath -RelPath $rel -Subpaths $baseline.excludedSubpaths) {
            continue
        }

        $scannedFiles++
        $contentLines = @(Get-Content -LiteralPath $file.FullName)
        $lineCount = $contentLines.Count
        $isCpp = ($file.Extension -eq ".cpp")
        $limit = if ($isCpp) { $maxCpp } else { $maxHeader }

        # 1. File size & legacy ratchet check
        if ($ratchetMap.ContainsKey($rel)) {
            $ratchetCap = $ratchetMap[$rel]
            if ($lineCount -gt $ratchetCap) {
                $violations.Add("BASELINE_RATCHET_VIOLATION: $rel grew from baseline cap $ratchetCap to $lineCount lines (legacy files may only stay equal or shrink).")
            }
        } elseif ($lineCount -gt $limit) {
            $violations.Add("FILE_SIZE_VIOLATION: $rel has $lineCount lines (limit is $limit for $($file.Extension)). Split into smaller cohesive modules.")
        }

        # 2. Strict layer boundary checks
        $inStrictNoGuiOrVtk = Test-HasPrefix -RelPath $rel -Prefixes $baseline.strictNoGuiOrVtkPrefixes
        $inStrictNoQtWidgets = Test-HasPrefix -RelPath $rel -Prefixes $baseline.strictNoQtWidgetsPrefixes
        $inStubCheck = Test-HasPrefix -RelPath $rel -Prefixes $baseline.stubCheckPrefixes

        for ($i = 0; $i -lt $lineCount; $i++) {
            $line = $contentLines[$i]
            $lineNum = $i + 1

            if ($inStrictNoGuiOrVtk) {
                if ($line -match $qtWidgetPattern) {
                    $violations.Add("LAYER_BOUNDARY_VIOLATION: ${rel}:${lineNum} includes QtWidgets inside headless Layer 1/2 ($($line.Trim())).")
                }
                if ($line -match $qtGuiPattern) {
                    $violations.Add("LAYER_BOUNDARY_VIOLATION: ${rel}:${lineNum} includes QtGui inside headless Layer 1/2 ($($line.Trim())).")
                }
                if ($line -match $vtkPattern) {
                    $violations.Add("LAYER_BOUNDARY_VIOLATION: ${rel}:${lineNum} includes VTK inside headless Layer 1/2 ($($line.Trim())).")
                }
            }

            if ($inStrictNoQtWidgets) {
                if ($line -match $qtWidgetPattern) {
                    $violations.Add("LAYER_BOUNDARY_VIOLATION: ${rel}:${lineNum} includes QtWidgets inside src/core ($($line.Trim())).")
                }
                if (($line -match $vtkPattern) -and (-not $legacyCoreVtkSet.Contains($rel))) {
                    $violations.Add("LAYER_BOUNDARY_VIOLATION: ${rel}:${lineNum} introduces a NEW VTK dependency in src/core ($($line.Trim())).")
                }
            }

            if ($inStubCheck -and ($line -match $deadStubPattern)) {
                $violations.Add("DEAD_STUB_VIOLATION: ${rel}:${lineNum} contains a prohibited dead stub marker ($($line.Trim())).")
            }
        }
    }
}

Write-Output "TubeCAD Architecture Guardrails scanned $scannedFiles first-party C++ files under: $RepoRoot"
Write-Output "Baseline ratchet entries: $($ratchetMap.Count) | Legacy src/core VTK allowlist: $($legacyCoreVtkSet.Count)"

if ($violations.Count -gt 0) {
    Write-Output "FAIL: Detected $($violations.Count) architecture guardrail violation(s):"
    foreach ($v in $violations) {
        Write-Output "  - $v"
    }
    exit 1
}

Write-Output "PASS: 0 architecture guardrail violations."
exit 0
