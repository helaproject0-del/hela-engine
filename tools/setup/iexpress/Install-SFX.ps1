$ErrorActionPreference = 'Stop'

$payload = Join-Path $PSScriptRoot 'HELA-Engine-App.zip'
if (-not (Test-Path -LiteralPath $payload -PathType Leaf)) {
    throw 'The HELA Engine payload is missing from this setup package.'
}

$installRoot = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs\HELA Engine'
New-Item -ItemType Directory -Path $installRoot -Force | Out-Null

$tar = Join-Path $env:WINDIR 'System32\tar.exe'
if (-not (Test-Path -LiteralPath $tar -PathType Leaf)) {
    throw 'Windows tar.exe is missing. Install current Windows updates and try again.'
}

Write-Host 'Installing HELA Engine. Please wait...'
& $tar -xf $payload -C $installRoot
if ($LASTEXITCODE -ne 0) {
    throw "Could not extract HELA Engine files (tar exit code $LASTEXITCODE)."
}

$engineExe = Join-Path $installRoot 'HelaEngine.exe'
if (-not (Test-Path -LiteralPath $engineExe -PathType Leaf)) {
    throw 'Installation did not produce HelaEngine.exe.'
}

$programsMenu = Join-Path ([Environment]::GetFolderPath('StartMenu')) 'Programs\HELA Engine'
New-Item -ItemType Directory -Path $programsMenu -Force | Out-Null
$shortcutPath = Join-Path $programsMenu 'HELA Engine.lnk'
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $engineExe
$shortcut.WorkingDirectory = $installRoot
$shortcut.IconLocation = $engineExe
$shortcut.Description = 'HELA Engine'
$shortcut.Save()

Write-Host 'HELA Engine is installed. Open it from the Start menu.'
