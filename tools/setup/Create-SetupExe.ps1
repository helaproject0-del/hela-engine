param(
    [string]$OutputPath = 'D:\HELA-Engine-Setup.exe'
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$appSource = Join-Path $repoRoot 'dist\HELA-Engine-Setup\App'
$installerSource = Join-Path $PSScriptRoot 'iexpress\Install-SFX.ps1'
$workRoot = Join-Path $env:TEMP 'HELA-SetupExe-Build'

if (-not (Test-Path -LiteralPath (Join-Path $appSource 'HelaEngine.exe') -PathType Leaf)) {
    throw 'The staged engine is missing. Run tools\setup\Create-Setup.ps1 first.'
}
if (-not (Test-Path -LiteralPath $installerSource -PathType Leaf)) {
    throw 'The self-extracting installer script is missing.'
}
if (Test-Path -LiteralPath $OutputPath) {
    throw "Output already exists; choose another path or move it first: $OutputPath"
}
$payloadZip = Join-Path $workRoot 'HELA-Engine-App.zip'
$sedPath = Join-Path $workRoot 'HELA-Engine-Setup.sed'
if (-not (Test-Path -LiteralPath $workRoot)) {
    New-Item -ItemType Directory -Path $workRoot | Out-Null
}
if (-not (Test-Path -LiteralPath $payloadZip -PathType Leaf)) {
    Write-Host 'Packing the engine and its assets into the installer...'
    & tar.exe -a -c -f $payloadZip -C $appSource HelaEngine.exe assets
    if ($LASTEXITCODE -ne 0) {
        throw "Could not create the engine payload (tar exit code $LASTEXITCODE)."
    }
}
Copy-Item -LiteralPath $installerSource -Destination (Join-Path $workRoot 'Install-SFX.ps1') -Force

$sedContents = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=3
HideExtractAnimation=0
UseLongFileName=1
InsideCompressed=0
Compress=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=%InstallPrompt%
DisplayLicense=%DisplayLicense%
FinishMessage=%FinishMessage%
TargetName=%TargetName%
FriendlyName=%FriendlyName%
AppLaunched=%AppLaunched%
PostInstallCmd=%PostInstallCmd%
AdminQuietInstCmd=%AdminQuietInstCmd%
UserQuietInstCmd=%UserQuietInstCmd%
SourceFiles=SourceFiles
[Strings]
InstallPrompt=Install HELA Engine for this Windows user?
DisplayLicense=
FinishMessage=HELA Engine is installed. Open it from the Start menu.
TargetName=$OutputPath
FriendlyName=HELA Engine Setup
AppLaunched=powershell.exe -NoProfile -ExecutionPolicy Bypass -File Install-SFX.ps1
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
FILE0="HELA-Engine-App.zip"
FILE1="Install-SFX.ps1"
[SourceFiles]
SourceFiles0=$workRoot
[SourceFiles0]
%FILE0%=
%FILE1%=
"@
[IO.File]::WriteAllText($sedPath, $sedContents, [Text.Encoding]::ASCII)

# Keep IExpress temporary cabinet data beside the payload instead of filling
# the Windows system drive while generating this large standalone installer.
$previousTemp = $env:TEMP
$previousTmp = $env:TMP
$env:TEMP = $workRoot
$env:TMP = $workRoot
try {
    Write-Host 'Creating the single-file Setup.exe...'
    $iexpressProcess = Start-Process -FilePath "$env:WINDIR\System32\iexpress.exe" `
        -ArgumentList @('/N', $sedPath) -WindowStyle Hidden -PassThru -Wait
    if ($iexpressProcess.ExitCode -ne 0) {
        throw "IExpress failed (exit code $($iexpressProcess.ExitCode))."
    }
}
finally {
    $env:TEMP = $previousTemp
    $env:TMP = $previousTmp
}

if (-not (Test-Path -LiteralPath $OutputPath -PathType Leaf)) {
    throw 'IExpress finished without creating the Setup.exe file.'
}

$setupInfo = Get-Item -LiteralPath $OutputPath
Write-Host "Setup.exe created: $($setupInfo.FullName)"
Write-Host ('Installer size: {0:N0} MB' -f ($setupInfo.Length / 1MB))
