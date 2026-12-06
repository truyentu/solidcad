param([string]$RunId='20261109_p2_01')
$ErrorActionPreference='Stop'
$repo=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
Set-Location -LiteralPath $repo
$vswhere="${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs=if(Test-Path -LiteralPath $vswhere) { (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath).Trim().Replace('\','/') } else { 'C:/Program Files/Microsoft Visual Studio/2022/Community' }
$cmake=if(Test-Path -LiteralPath 'C:/Program Files/CMake/bin/cmake.exe') { 'C:/Program Files/CMake/bin/cmake.exe' } else { "$vs/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe" }
$ctest=if(Test-Path -LiteralPath 'C:/Program Files/CMake/bin/ctest.exe') { 'C:/Program Files/CMake/bin/ctest.exe' } else { "$vs/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/ctest.exe" }
$vsGit="$vs/Common7/IDE/CommonExtensions/Microsoft/TeamFoundation/Team Explorer/Git/cmd/git.exe"
$git=if(Test-Path -LiteralPath $vsGit) { $vsGit } elseif(Test-Path -LiteralPath 'C:/Program Files/Git/cmd/git.exe') { 'C:/Program Files/Git/cmd/git.exe' } else { (Get-Command git -ErrorAction Stop).Source.Replace('\','/') }
$logs=Join-Path $repo "debug_output/mini-cad-p2/$RunId"
$manifest=Join-Path $repo 'out/mini-cad-sdk/20261108_p1_01/sdk-manifest.json'
$utf8=New-Object Text.UTF8Encoding($false)
New-Item -ItemType Directory -Force -Path $logs | Out-Null
function Save-Json([string]$Path,$Value) {
 [IO.File]::WriteAllText($Path,(ConvertTo-Json -InputObject $Value -Depth 16),$utf8)
}
function Invoke-BuildNative {
 param([string]$Name,[string]$Executable,[string[]]$Arguments,[int[]]$Expected=@(0))
 $stamp=Get-Date -Format 'yyyyMMdd_HHmmss_fff'
 $stdout=Join-Path $logs "$Name-$stamp.stdout.log"
 $stderr=Join-Path $logs "$Name-$stamp.stderr.log"
 $started=[DateTime]::UtcNow.ToString('o')
 $oldPreference=$ErrorActionPreference
 try {
  $ErrorActionPreference='Continue'
  $global:LASTEXITCODE=-9999
  & $Executable @Arguments 1> $stdout 2> $stderr
  $nativeExit=$LASTEXITCODE
 } finally { $ErrorActionPreference=$oldPreference }
 $record=[ordered]@{name=$Name;executable=$Executable;arguments=$Arguments;cwd=(Get-Location).Path;
  startedUtc=$started;endedUtc=[DateTime]::UtcNow.ToString('o');exit=$nativeExit;
  stdout=$stdout;stderr=$stderr}
 [IO.File]::AppendAllText((Join-Path $logs 'commands.jsonl'),
  (($record | ConvertTo-Json -Depth 6 -Compress)+[Environment]::NewLine),$utf8)
 Write-Host "$Name exit=$nativeExit; $stdout"
 if($nativeExit -notin $Expected) { throw "$Name failed: $nativeExit; inspect $stdout and $stderr" }
 [pscustomobject]$record
}
function Source-Snapshot {
 $paths=@(& $git -c core.quotepath=false ls-files --cached --others --exclude-standard -- .gitignore CMakeLists.txt cmake src libs tests apps resources tools)
 if($LASTEXITCODE -ne 0) { throw 'Source inventory failed' }
 # Build helpers can be ignored by global Git rules; they still define build inputs.
 foreach($directory in @('cmake','tools/mini-cad-build')) {
  $full=Join-Path $repo $directory
  if(Test-Path -LiteralPath $full -PathType Container) {
   $paths+=@(Get-ChildItem -LiteralPath $full -Recurse -File | ForEach-Object {
    $_.FullName.Substring($repo.Length+1).Replace('\','/')
   })
  }
 }
 @($paths | Sort-Object -Unique | ForEach-Object {
  if(Test-Path -LiteralPath $_ -PathType Leaf) {
   [pscustomobject]@{file=$_;sha256=(Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash}
  } elseif(!(Test-Path -LiteralPath $_ -PathType Container)) {
   [pscustomobject]@{file=$_;sha256='MISSING_AT_SNAPSHOT'}
  }
 })
}
function Configure-Args([string]$Build) {
 @('-S',$repo,'-B',$Build,'-G','Visual Studio 17 2022','-A','x64',
 '-DTUBECAD_BUILD_NEW_LIBS=ON','-DTUBECAD_BUILD_TESTS=ON',
 '-DTUBECAD_USE_NEW_MODEL=ON','-DTUBECAD_USE_SOLVESPACE=ON',
 '-DTUBECAD_USE_NEW_GEOMETRY=OFF','-DTUBECAD_USE_NEW_VIEWER=OFF',
 "-DTUBECAD_SDK_MANIFEST=$manifest")
}
