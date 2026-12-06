param([Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]+$')][string]$RunId)
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
Set-Location -LiteralPath $repo
$sdk = Join-Path $repo "out/mini-cad-sdk/$RunId"
$logs = Join-Path $repo "debug_output/mini-cad-sdk/$RunId"
$peer = 'C:/Users/admin/Documents/coding_project/general_asking/laser_asking/out/sdk'
$vs = 'C:/Program Files/Microsoft Visual Studio/2022/Community'
$cmake = "$vs/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
$git = "$vs/Common7/IDE/CommonExtensions/Microsoft/TeamFoundation/Team Explorer/Git/cmd/git.exe"
$utf8 = New-Object Text.UTF8Encoding($false)
$modules = @('CommonCore','CommonDataModel','CommonExecutionModel','FiltersCore',
 'FiltersSources','FiltersGeometry','InteractionStyle','InteractionWidgets',
 'RenderingCore','RenderingOpenGL2','RenderingUI','RenderingLOD',
 'RenderingAnnotation','GUISupportQt','IOGeometry')
New-Item -ItemType Directory -Force -Path $sdk,$logs | Out-Null
function Save-Json([string]$Path, $Value) {
 [IO.File]::WriteAllText($Path, (ConvertTo-Json -InputObject $Value -Depth 16), $utf8)
}
function Invoke-SdkNative {
 param([string]$Label,[string]$Exe,[string[]]$Arguments,[int]$Expected=0)
 if (!(Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Native executable missing: $Exe" }
 $started = [DateTime]::UtcNow.ToString('o')
 $file = Join-Path $logs ($Label + '-' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff') + '.log')
 $oldPreference = $ErrorActionPreference
 $output = @()
 try {
  $ErrorActionPreference = 'Continue'
  $global:LASTEXITCODE = -9999
  $output = @(& $Exe @Arguments 2>&1 | ForEach-Object {
   $line = [string]$_
   Write-Host $line
   $line
  })
  $code = $LASTEXITCODE
 } finally { $ErrorActionPreference = $oldPreference }
 [IO.File]::WriteAllLines($file, [string[]]$output, $utf8)
 $record = [ordered]@{label=$Label;exe=$Exe;arguments=$Arguments;cwd=$repo;
  startedUtc=$started;endedUtc=[DateTime]::UtcNow.ToString('o');
  exit=$code;expected=$Expected;log=$file}
 [IO.File]::AppendAllText((Join-Path $logs 'commands.jsonl'),
  (($record | ConvertTo-Json -Compress -Depth 8) + [Environment]::NewLine), $utf8)
 if ($code -ne $Expected) { throw "$Label exit $code, expected $Expected; see $file" }
 [pscustomobject]@{lines=$output;exit=$code;log=$file}
}
function Get-SdkFileHash([string]$Path) {
 $stream = [IO.File]::OpenRead($Path)
 $sha = [Security.Cryptography.SHA256]::Create()
 try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') }
 finally { $stream.Dispose(); $sha.Dispose() }
}
function Get-Tree([string]$Root,[string[]]$Skip=@()) {
 $base = [IO.Path]::GetFullPath($Root).TrimEnd('\','/')
 @(Get-ChildItem -LiteralPath $base -Recurse -File -Force | ForEach-Object {
  $rel = $_.FullName.Substring($base.Length+1).Replace('\','/')
  if (($rel.Split('/')[0]) -notin $Skip) {
   [pscustomobject]@{file=$rel;bytes=$_.Length;
    sha256=(Get-SdkFileHash $_.FullName)}
  }
 } | Sort-Object file)
}
function Require-SameTree($A,$B,[string]$Name) {
 $left = ConvertTo-Json -InputObject @($A) -Depth 8 -Compress
 $right = ConvertTo-Json -InputObject @($B) -Depth 8 -Compress
 if ($left -cne $right) { throw "Tree mismatch: $Name" }
}
function Copy-VerifiedTree([string]$Name,[string]$From,[string]$To,[string[]]$Skip=@()) {
 if (Test-Path -LiteralPath $To) { throw "Destination exists: $To; review or use a new run-id" }
 $before = Get-Tree $From $Skip
 Save-Json (Join-Path $logs "tree-$Name-source.json") $before
 New-Item -ItemType Directory -Path $To | Out-Null
 Get-ChildItem -LiteralPath $From -Force | Where-Object { $_.Name -notin $Skip } |
  ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $To -Recurse -Force }
 $after = Get-Tree $To
 Require-SameTree $before $after $Name
 Require-SameTree $before (Get-Tree $From $Skip) "$Name source changed during copy"
 Save-Json (Join-Path $logs "tree-$Name-copy.json") $after
}
function App-Snapshot {
 $boundary = Get-Content -Raw -Encoding UTF8 -LiteralPath "$repo/debug_output/mini-cad-g0-00/20261108_123001_483/source-before.json" | ConvertFrom-Json
 @($boundary | ForEach-Object {
  $path = Join-Path $repo $_.file
  if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing source: $path" }
  [pscustomobject]@{file=$_.file;sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
 } | Sort-Object file)
}
function Assert-Assets {
 foreach ($name in @('qt','occt','thirdparty')) {
  $dir = @{qt='qt';occt='occt-vc144-64';thirdparty='3rdparty-vc14-64'}[$name]
  $saved = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $logs "tree-$name-copy.json") | ConvertFrom-Json
  Require-SameTree $saved (Get-Tree (Join-Path $sdk $dir)) $name
 }
}
