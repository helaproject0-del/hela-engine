param(
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$distRoot = Join-Path $repoRoot 'dist'
$packageName = 'HELA-Engine-Setup'
$stageRoot = Join-Path $distRoot $packageName
$zipPath = Join-Path $distRoot "$packageName.zip"
$markerPath = Join-Path $stageRoot '.hela-setup-stage'

function Invoke-Robocopy {
    param([string[]]$Arguments)

    & robocopy.exe @Arguments | Out-Host
    $copyCode = $LASTEXITCODE
    if ($copyCode -ge 8) {
        throw "Copy failed (robocopy exit code $copyCode)."
    }
}

if (-not $SkipBuild) {
    Write-Host 'Building HELA Engine (Release)...'
    & cmake --build (Join-Path $repoRoot 'build') --config Release --target HelaEngine --parallel 6
    if ($LASTEXITCODE -ne 0) {
        throw "Engine build failed (exit code $LASTEXITCODE)."
    }
}

$executableCandidates = @(
    (Join-Path $repoRoot 'build\HelaEngine.exe'),
    (Join-Path $repoRoot 'build\Release\HelaEngine.exe')
)
$executable = $executableCandidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
if (-not $executable) {
    throw 'Could not find build\HelaEngine.exe. Build the engine first.'
}

if (-not (Test-Path -LiteralPath $distRoot)) {
    New-Item -ItemType Directory -Path $distRoot | Out-Null
}

if (Test-Path -LiteralPath $stageRoot) {
    $resolvedStage = (Resolve-Path -LiteralPath $stageRoot).Path
    $resolvedDist = (Resolve-Path -LiteralPath $distRoot).Path
    $expectedStage = [IO.Path]::GetFullPath((Join-Path $resolvedDist $packageName))
    if ($resolvedStage -ne $expectedStage -or -not (Test-Path -LiteralPath $markerPath -PathType Leaf)) {
        throw "Refusing to remove an unmarked or unexpected staging folder: $resolvedStage"
    }
    $markerContents = Get-Content -LiteralPath $markerPath -Raw
    if ($markerContents.Trim() -ne 'HELA Engine setup staging folder') {
        throw 'Staging-folder marker does not match; refusing to remove it.'
    }
    Remove-Item -LiteralPath $resolvedStage -Recurse -Force
}

New-Item -ItemType Directory -Path $stageRoot | Out-Null
Set-Content -LiteralPath $markerPath -Value 'HELA Engine setup staging folder' -Encoding Ascii
New-Item -ItemType Directory -Path (Join-Path $stageRoot 'App') | Out-Null

Copy-Item -LiteralPath $executable -Destination (Join-Path $stageRoot 'App\HelaEngine.exe')

$assetsSource = Join-Path $repoRoot 'assets'
$assetsDestination = Join-Path $stageRoot 'App\assets'
Invoke-Robocopy @(
    $assetsSource,
    $assetsDestination,
    '/E',
    '/XF', 'recent_projects.txt', 'gemini_api_key.txt',
    '/R:1', '/W:1', '/NFL', '/NDL', '/NJH', '/NJS', '/NP'
)

$setupSource = Join-Path $PSScriptRoot 'package'
Copy-Item -LiteralPath (Join-Path $setupSource 'Install.bat') -Destination $stageRoot
Copy-Item -LiteralPath (Join-Path $setupSource 'Install.ps1') -Destination $stageRoot
Copy-Item -LiteralPath (Join-Path $setupSource 'README-SETUP.txt') -Destination $stageRoot
Remove-Item -LiteralPath $markerPath -Force

if (Test-Path -LiteralPath $zipPath) {
    Remove-Item -LiteralPath $zipPath -Force
}

Write-Host 'Creating setup ZIP...'
Push-Location $distRoot
try {
    & tar.exe -a -c -f $zipPath $packageName
    if ($LASTEXITCODE -ne 0) {
        throw "ZIP creation failed (tar exit code $LASTEXITCODE)."
    }
}
finally {
    Pop-Location
}

if (-not (Test-Path -LiteralPath $zipPath -PathType Leaf)) {
    throw 'Setup ZIP was not created.'
}

# Keep a marker in the disposable staging tree so a later package build can
# identify and replace only this exact, known staging folder.
Set-Content -LiteralPath $markerPath -Value 'HELA Engine setup staging folder' -Encoding Ascii

$zipInfo = Get-Item -LiteralPath $zipPath
Write-Host "Setup package created: $($zipInfo.FullName)"
Write-Host ('Package size: {0:N0} MB' -f ($zipInfo.Length / 1MB))
