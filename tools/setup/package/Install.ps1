$ErrorActionPreference = 'Stop'

$packageApp = Join-Path $PSScriptRoot 'App'
$engineExe = Join-Path $packageApp 'HelaEngine.exe'
if (-not (Test-Path -LiteralPath $engineExe -PathType Leaf)) {
    throw 'HelaEngine.exe is missing. Extract the full setup ZIP before installing.'
}

$localPrograms = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs'
$installRoot = Join-Path $localPrograms 'HELA Engine'
New-Item -ItemType Directory -Path $installRoot -Force | Out-Null

& robocopy.exe $packageApp $installRoot /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Host
$copyCode = $LASTEXITCODE
if ($copyCode -ge 8) {
    throw "Could not copy HELA Engine files (robocopy exit code $copyCode). Close the engine and try again."
}

$programsMenu = Join-Path ([Environment]::GetFolderPath('StartMenu')) 'Programs\HELA Engine'
New-Item -ItemType Directory -Path $programsMenu -Force | Out-Null
$shortcutPath = Join-Path $programsMenu 'HELA Engine.lnk'
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = Join-Path $installRoot 'HelaEngine.exe'
$shortcut.WorkingDirectory = $installRoot
$shortcut.IconLocation = Join-Path $installRoot 'HelaEngine.exe'
$shortcut.Description = 'HELA Engine'
$shortcut.Save()

Write-Host 'HELA Engine installed successfully.'
Write-Host "Install folder: $installRoot"
Write-Host 'Open it from Start > HELA Engine > HELA Engine.'
