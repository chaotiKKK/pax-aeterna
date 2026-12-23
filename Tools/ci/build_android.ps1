[CmdletBinding()]
param(
    [string]$Project = '',
    [string]$Output,
    [string]$EngineRoot = $env:UE_ROOT,
    [string]$SdkRoot = $env:ANDROID_HOME,
    [string]$JavaHome = $env:JAVA_HOME,
    [ValidateSet('ETC2','ASTC')][string]$TextureFormat = 'ETC2',
    [ValidateRange(1,32)][int]$MaxParallelActions = 2,
    [switch]$Distribution,
    [switch]$IncludeX64,
    [switch]$ReuseCookedData,
    [switch]$SkipEditorBuild,
    [switch]$NoPCH,
    [switch]$SkipZenStore,
    [switch]$ValidateOnly
)

$ErrorActionPreference = 'Stop'

function Require-File([string]$Path, [string]$Purpose) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing $Purpose at $Path" }
}

function Test-SigningOnlyAndroidIni([string]$Path) {
    $RemainingKeys = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($Key in 'KeyStore','KeyAlias','KeyStorePassword','KeyPassword') {
        [void]$RemainingKeys.Add($Key)
    }
    $HasRuntimeSection = $false
    foreach ($Line in [IO.File]::ReadLines($Path)) {
        $Text = $Line.Trim()
        if (!$Text -or $Text.StartsWith(';')) { continue }
        if ($Text -ceq '[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]' -and !$HasRuntimeSection) {
            $HasRuntimeSection = $true
            continue
        }
        $Separator = $Text.IndexOf('=')
        if (!$HasRuntimeSection -or $Separator -lt 1 -or !$RemainingKeys.Remove($Text.Substring(0, $Separator).Trim())) {
            return $false
        }
    }
    return $HasRuntimeSection -and $RemainingKeys.Count -eq 0
}

function Test-Java21([string]$Path) {
    if (!$Path) { return $false }
    $Release = Join-Path $Path 'release'
    return (Test-Path -LiteralPath $Release -PathType Leaf) -and
        (Test-Path -LiteralPath (Join-Path $Path 'bin\java.exe') -PathType Leaf) -and
        [bool](Select-String -LiteralPath $Release -Pattern '^JAVA_VERSION="21(?:\.|")' -Quiet)
}

if ([string]::IsNullOrWhiteSpace($Project)) {
    $Project = Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject'
}
Require-File $Project 'Unreal project'
$Project = (Resolve-Path -LiteralPath $Project).Path
if ([IO.Path]::GetExtension($Project) -ne '.uproject') { throw 'Provide the path to a .uproject file.' }

$ProjectRoot = Split-Path -Parent $Project
$ProjectName = [IO.Path]::GetFileNameWithoutExtension($Project)
$ProjectConfig = Join-Path $ProjectRoot 'Config\DefaultGame.ini'
$AndroidConfig = Join-Path $ProjectRoot 'Config\Android\AndroidEngine.ini'
$PrivateSigningConfig = Join-Path $ProjectRoot 'Config\Android\GeneratedAndroidEngine.ini'
Require-File $ProjectConfig 'project release configuration'
Require-File $AndroidConfig 'standalone Android configuration'
if ($Distribution) {
    if (Test-Path -LiteralPath (Join-Path $ProjectRoot '.git')) {
        throw 'Build a signed distribution from a private staging copy so generated signing files stay out of the source checkout.'
    }
    Require-File $PrivateSigningConfig 'private generated Android signing configuration'
}
$VersionMatch = [regex]::Match((Get-Content -LiteralPath $ProjectConfig -Raw),
    '(?m)^\s*ProjectVersion\s*=\s*(?<major>\d{1,4})\.(?<minor>\d{1,3})\.(?<patch>\d{1,3})[ \t]*\r?$')
if (!$VersionMatch.Success) { throw 'ProjectVersion in Config/DefaultGame.ini must use major.minor.patch.' }
$Version = $VersionMatch.Value.Trim().Split('=')[1].Trim()
$VersionCode = [long]$VersionMatch.Groups['major'].Value * 1000000 +
    [int]$VersionMatch.Groups['minor'].Value * 1000 + [int]$VersionMatch.Groups['patch'].Value
if ($VersionCode -lt 1 -or $VersionCode -gt 2100000000) { throw 'The release version is outside the supported Android version-code range.' }
. (Join-Path $PSScriptRoot 'Get-PaxCookMapArgument.ps1')
$CookMapArgument = Get-PaxCookMapArgument -ProjectRoot $ProjectRoot

if (!$Output) {
    $ModeSuffix = if ($IncludeX64) { '-Universal' } else { '' }
    $Output = Join-Path $ProjectRoot "Saved\QualityUpgrade\Packages\PaxAeterna-$Version-Android-$TextureFormat$ModeSuffix"
}
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ((Test-Path -LiteralPath $Output -PathType Leaf) -or
    ((Test-Path -LiteralPath $Output -PathType Container) -and (Get-ChildItem -LiteralPath $Output -Force | Select-Object -First 1))) {
    throw "Android archive destination must be empty: $Output"
}

if (!$EngineRoot) { $EngineRoot = Join-Path $env:ProgramFiles 'Epic Games\UE_5.8' }
if (!$SdkRoot) { $SdkRoot = $env:ANDROID_SDK_ROOT }
if (!$SdkRoot) { $SdkRoot = Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
if (!$JavaHome -or (!$PSBoundParameters.ContainsKey('JavaHome') -and !(Test-Java21 $JavaHome))) {
    $JavaHome = @(
        (Join-Path $env:ProgramFiles 'Android\Android Studio\jbr')
        Get-ChildItem -LiteralPath (Join-Path $env:ProgramFiles 'Eclipse Adoptium') -Directory -Filter 'jdk-21*' -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | ForEach-Object FullName
    ) | Where-Object { Test-Java21 $_ } | Select-Object -First 1
}
if (!(Test-Java21 $JavaHome)) { throw 'An OpenJDK 21 installation is required. Set -JavaHome or JAVA_HOME.' }
$JavaHome = (Resolve-Path -LiteralPath $JavaHome).Path.TrimEnd('\')

$Engine = Join-Path $EngineRoot 'Engine'
$DotNetDir = Join-Path $Engine 'Binaries\ThirdParty\DotNet\10.0\win-x64'
$DotNet = Join-Path $DotNetDir 'dotnet.exe'
$AutomationTool = Join-Path $Engine 'Binaries\DotNET\AutomationTool\AutomationTool.dll'
Require-File $DotNet 'bundled .NET 10 host'
Require-File $AutomationTool 'Unreal AutomationTool'
Require-File (Join-Path $Engine 'Binaries\Android\UnrealGame-Android-Shipping-arm64.so') 'installed Unreal Android arm64 Shipping target'
if ($IncludeX64) {
    Require-File (Join-Path $Engine 'Binaries\Android\UnrealGame-Android-Shipping-x64.so') 'installed Unreal Android x64 Shipping target'
    Require-File (Join-Path $Engine 'Build\Android\Prebuilt\GenUniversalAPK\bin\GenUniversalAPK.jar') 'Unreal universal APK extractor'
}

$Ndk = Join-Path $SdkRoot 'ndk\27.2.12479018'
$AndroidTools = Join-Path $SdkRoot 'build-tools\36.1.0'
$Aapt = Join-Path $AndroidTools 'aapt.exe'
$ApkSigner = Join-Path $AndroidTools 'apksigner.bat'
Require-File (Join-Path $SdkRoot 'platforms\android-36\android.jar') 'Android SDK API 36'
Require-File (Join-Path $SdkRoot 'licenses\android-sdk-license') 'accepted Android SDK licenses'
Require-File (Join-Path $Ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe') 'Android NDK r27c'
Require-File $Aapt 'Android build-tools 36.1.0'
Require-File $ApkSigner 'Android APK signature verifier'

if ($ReuseCookedData) {
    # The ABI changes the native library and Gradle staging, not the
    # Android texture/shader cook. Use the active project's exact flavor.
    $CookedProject = Join-Path $ProjectRoot "Saved\Cooked\Android_$TextureFormat\$ProjectName"
    $CookedRegistry = Join-Path $CookedProject 'AssetRegistry.bin'
    $CookMetadata = Join-Path $CookedProject 'Metadata\CookMetadata.ucookmeta'
    Require-File $CookedRegistry "same-project Android $TextureFormat cooked asset registry"
    Require-File $CookMetadata "same-project Android $TextureFormat completed cook metadata"
    $Registry = Get-Item -LiteralPath $CookedRegistry
    $Metadata = Get-Item -LiteralPath $CookMetadata
    if ($Registry.Length -eq 0 -or $Metadata.Length -eq 0) { throw 'The Android cook metadata or asset registry is empty.' }
    $CookTime = $Registry.LastWriteTimeUtc
    $CookInputsChanged = (Get-Item -LiteralPath $Project).LastWriteTimeUtc -gt $CookTime
    foreach ($InputDirectory in 'Config','Content','Plugins','Source') {
        $InputPath = Join-Path $ProjectRoot $InputDirectory
        if (Test-Path -LiteralPath $InputPath -PathType Container) {
            $ChangedFile = Get-ChildItem -LiteralPath $InputPath -File -Recurse |
                Where-Object {
                    $_.LastWriteTimeUtc -gt $CookTime -and
                        ($_.FullName -ne $PrivateSigningConfig -or !(Test-SigningOnlyAndroidIni $_.FullName))
                } |
                Select-Object -First 1
            if ($ChangedFile) { $CookInputsChanged = $true; break }
        }
    }
    if ($CookInputsChanged) { throw 'Project inputs are newer than this Android cook. Run again without -ReuseCookedData.' }
}

[pscustomobject]@{
    Project = $Project; Version = $Version; AndroidVersionCode = $VersionCode; Output = $Output
    Engine = $Engine; Sdk = $SdkRoot; Ndk = $Ndk; Java = $JavaHome; TextureFormat = $TextureFormat
    Architectures = if ($IncludeX64) { 'arm64+x64' } else { 'arm64' }
    ReuseCookedData = [bool]$ReuseCookedData
    Signing = if ($Distribution) { 'Project distribution key' } else { 'Local Android debug key' }
}
if ($ValidateOnly) { return }

. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
if (@(Get-PaxUnrealProcesses).Count) { throw 'Another editor, Unreal build, Pax game or Blender process is active.' }
$UatArchive = $Output
if ($IncludeX64) {
    # AAB and Universal APK are both archived by UAT. Publish only the
    # verified one-file installer to the requested output directory.
    $UatArchive = Join-Path $ProjectRoot "Saved\AndroidUniversal\$([Guid]::NewGuid().ToString('N'))"
}
New-Item -ItemType Directory -Path $UatArchive -Force | Out-Null
New-Item -ItemType Directory -Path $Output -Force | Out-Null

$AndroidSection = '/Script/AndroidRuntimeSettings.AndroidRuntimeSettings'
$Architectures = if ($IncludeX64) { 'arm64+x64' } else { 'arm64' }
$CookArgument = if ($ReuseCookedData) { '-skipcook' } else { '-cook' }
$UbtArgs = "-NoUBTMakefiles -NoUBA -MaxParallelActions=$MaxParallelActions"
if ($NoPCH) { $UbtArgs += ' -NoPCH' }
$UatArgs = @(
    'BuildCookRun', "-project=$Project", '-noP4', '-platform=Android', '-clientconfig=Shipping',
    "-clientarchitecture=$Architectures", "-cookflavor=$TextureFormat", '-build', $CookArgument,
    $CookMapArgument,
    '-stage', '-pak', '-compressed', '-package', '-forcepackagedata', '-nodebuginfo',
    '-archive', "-archivedirectory=$UatArchive", '-unattended', '-utf8output',
    "-ini:Engine:[${AndroidSection}]:VersionDisplayName=$Version",
    "-ini:Engine:[${AndroidSection}]:StoreVersion=$VersionCode",
    "-ubtargs=$UbtArgs"
)
if ($IncludeX64) {
    $UatArgs += @(
        "-ini:Engine:[${AndroidSection}]:bEnableBundle=True",
        "-ini:Engine:[${AndroidSection}]:bEnableUniversalAPK=True",
        "-ini:Engine:[${AndroidSection}]:bBuildForArm64=True",
        "-ini:Engine:[${AndroidSection}]:bBuildForX8664=True"
    )
}
if ($SkipEditorBuild) { $UatArgs += '-skipbuildeditor' }
if ($SkipZenStore) { $UatArgs += '-AdditionalCookerOptions=-SkipZenStore' }
if ($Distribution) {
    $UatArgs += '-distribution'
    $UatArgs += "-ini:Game:[Staging]:+DisallowedConfigFiles=$ProjectName/Config/Android/GeneratedAndroidEngine.ini"
}

$BuildEnvironment = @{
    ANDROID_HOME = $SdkRoot
    ANDROID_SDK_ROOT = $SdkRoot
    NDKROOT = $Ndk
    NDK_ROOT = $Ndk
    JAVA_HOME = $JavaHome
    DOTNET_ROOT = $DotNetDir
    DOTNET_MULTILEVEL_LOOKUP = '0'
    PATH = "$DotNetDir;$SdkRoot\platform-tools;$AndroidTools;$JavaHome\bin;$env:PATH"
}
if ($Distribution) {
    # Unreal writes signing parameters into Gradle intermediates. Keep build
    # logs private as well and publish only the signed APK and its checksum.
    $PrivateBuildLogs = Join-Path $ProjectRoot "Saved\AndroidSigning\$([Guid]::NewGuid().ToString('N'))"
    New-Item -ItemType Directory -Path $PrivateBuildLogs | Out-Null
    $BuildEnvironment['uebp_LogFolder'] = Join-Path $PrivateBuildLogs 'UAT'
    $BuildEnvironment['uebp_FinalLogFolder'] = $BuildEnvironment['uebp_LogFolder']
}
$PreviousEnvironment = @{}
foreach ($Name in $BuildEnvironment.Keys) {
    $PreviousEnvironment[$Name] = [Environment]::GetEnvironmentVariable($Name, 'Process')
    [Environment]::SetEnvironmentVariable($Name, $BuildEnvironment[$Name], 'Process')
}
try {
    if ($Distribution) {
        & $DotNet $AutomationTool @UatArgs *> (Join-Path $PrivateBuildLogs 'console.log')
        if ($LASTEXITCODE -ne 0) { throw "Android distribution packaging failed with exit code $LASTEXITCODE. Private logs: $PrivateBuildLogs" }
    } else {
        & $DotNet $AutomationTool @UatArgs
        if ($LASTEXITCODE -ne 0) { throw "Android packaging failed with exit code $LASTEXITCODE." }
    }

    $ApkPattern = if ($IncludeX64) { '*_universal.apk' } else { '*.apk' }
    $Apks = @(Get-ChildItem -LiteralPath $UatArchive -Filter $ApkPattern -Recurse -File)
    if ($Apks.Count -ne 1) { throw "Expected one $ApkPattern, found $($Apks.Count) in $UatArchive." }
    $Apk = $Apks[0]
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $Archive = [IO.Compression.ZipFile]::OpenRead($Apk.FullName)
    try {
        $Data = $Archive.GetEntry('assets/main.obb.png')
        if (!$Data -or $Data.Length -eq 0 -or !$Archive.GetEntry('lib/arm64-v8a/libUnreal.so')) {
            throw 'The APK is missing the embedded cooked data or ARM64 Unreal library.'
        }
        if ($IncludeX64 -and !$Archive.GetEntry('lib/x86_64/libUnreal.so')) {
            throw 'The universal APK is missing the x86-64 Unreal library.'
        }
    } finally { $Archive.Dispose() }

    $Badging = & $Aapt dump badging $Apk.FullName
    if ($LASTEXITCODE -ne 0) { throw 'APK manifest inspection failed.' }
    $Package = $Badging | Select-String -Pattern '^package:' | Select-Object -First 1 -ExpandProperty Line
    if ($Package -notmatch "versionCode='$VersionCode'" -or $Package -notmatch "versionName='$([regex]::Escape($Version))'") {
        throw "Android manifest does not match project version $Version ($VersionCode)."
    }
    if ($Distribution -and ($Badging -match '^application-debuggable')) {
        throw 'The signed distribution APK is marked debuggable.'
    }
    & $ApkSigner verify --print-certs $Apk.FullName
    if ($LASTEXITCODE -ne 0) { throw 'APK signature verification failed.' }
    $ApkPath = $Apk.FullName
    if ($IncludeX64) {
        $ApkPath = Join-Path $Output $Apk.Name
        Copy-Item -LiteralPath $Apk.FullName -Destination $ApkPath
    }
    Get-FileHash -LiteralPath $ApkPath -Algorithm SHA256
} finally {
    foreach ($Name in $PreviousEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($Name, $PreviousEnvironment[$Name], 'Process')
    }
}
