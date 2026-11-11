# Pax Aeterna Remake - Android-APK Build (UAT BuildCookRun)
$ErrorActionPreference = 'Stop'

$UERoot = 'C:\Program Files\Epic Games\UE_5.8'
$AutomationTool = "$UERoot\Engine\Binaries\DotNET\AutomationTool\AutomationTool.dll"
$DotNetDir = "$UERoot\Engine\Binaries\ThirdParty\DotNet\10.0\win-x64"
$Project = 'F:\PaxAeterna\PaxAeterna.uproject'
$ArchiveDir = 'F:\PaxAeterna\Saved\Staged'

# Android-SDK / NDK / JDK (Umgebung des UE-Android-Toolchains)
$env:ANDROID_HOME = 'C:\Users\HP\AppData\Local\Android\Sdk'
$env:ANDROID_SDK_ROOT = 'C:\Users\HP\AppData\Local\Android\Sdk'
$env:NDKROOT = 'C:\Users\HP\AppData\Local\Android\Sdk\ndk\27.2.12479018'
$env:NDK_ROOT = 'C:\Users\HP\AppData\Local\Android\Sdk\ndk\27.2.12479018'
$env:JAVA_HOME = 'C:\Program Files\Eclipse Adoptium\jdk-21.0.12.101-hotspot'
$env:DOTNET_ROOT = $DotNetDir
$env:DOTNET_MULTILEVEL_LOOKUP = '0'
$env:DOTNET_ROLL_FORWARD = 'LatestMajor'
$env:PATH = "$DotNetDir;$env:ANDROID_HOME\platform-tools;$env:ANDROID_HOME\build-tools\36.0.0;$env:ANDROID_HOME\ndk\27.2.12479018;$env:JAVA_HOME\bin;$env:PATH"

& dotnet $AutomationTool 'BuildCookRun' "-project=$Project" '-clientconfig=Development' '-platform=Android' '-noP4' '-build' '-cook' '-stage' '-pak' '-archive' "-archivedirectory=$ArchiveDir"

if ($LASTEXITCODE -ne 0) { exit 1 }
exit 0
