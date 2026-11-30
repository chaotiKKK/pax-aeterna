param(
    [Parameter(Mandatory=$true)][string]$PackageRoot,
    [Parameter(Mandatory=$true)][string]$AcceptanceReceipt,
    [string]$ReleaseName = 'PaxAeterna-Windows-2026-11-17',
    [ValidateSet('0.4.0','0.5.0')][string]$ReleaseVersion = '0.4.0'
)
$ErrorActionPreference = 'Stop'
if ($ReleaseName -notmatch '^[A-Za-z0-9_-]+$') { throw 'ReleaseName must be one plain directory name.' }
$source = [IO.Path]::GetFullPath((Join-Path $PackageRoot 'Windows'))
$releaseRoot = 'F:\PaxAeterna\Releases'
$destination = [IO.Path]::GetFullPath((Join-Path $releaseRoot $ReleaseName))
if (-not $destination.StartsWith($releaseRoot + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Invalid release destination.' }
if (-not (Test-Path -LiteralPath (Join-Path $source 'PaxAeterna.exe'))) { throw 'Packaged launcher is missing.' }
if (-not (Test-Path -LiteralPath (Join-Path $source 'PaxAeterna\Content\Paks'))) { throw 'Cooked content is missing.' }
$shippingBinary = Join-Path $source 'PaxAeterna\Binaries\Win64\PaxAeterna-Win64-Shipping.exe'
if (-not (Test-Path -LiteralPath $shippingBinary)) { throw 'The actual Shipping game executable is missing.' }
$cookedFiles = @(Get-ChildItem -LiteralPath (Join-Path $source 'PaxAeterna\Content\Paks') -File | Where-Object { $_.Extension -in @('.pak','.utoc','.ucas') -and $_.Length -gt 0 })
if (-not $cookedFiles.Count) { throw 'Cooked package files are missing or empty.' }
if (-not (Test-Path -LiteralPath (Join-Path $source 'Engine\Extras\Redist\en-us\vc_redist.x64.exe'))) { throw 'The x64 runtime prerequisite installer is missing.' }
$archive = $destination + '.zip'
if ((Test-Path -LiteralPath $destination) -or (Test-Path -LiteralPath $archive)) { throw 'Release exists; choose a new name.' }
$assetProvenance = 'F:\PaxAeterna\Assets\UserImports\2026-11-17'
$consentPath = Join-Path $assetProvenance 'UserConsent.json'
$consent = Get-Content -LiteralPath $consentPath -Raw | ConvertFrom-Json
if ($consent.status -ne 'explicitly_accepted_for_local_windows_package' -or $consent.scope -ne 'LocalWindowsPackage' -or @($consent.approved_source_identities).Count -ne 8) { throw 'The documented local model-source exception is missing or has a different scope.' }
$licenseInputs = @('ATTRIBUTION.md','UserConsent.json','LICENSES\kenney-interface-sounds-License.txt','LICENSES\kenney-sci-fi-sounds-License.txt')
foreach ($relative in $licenseInputs) {
    if (-not (Test-Path -LiteralPath (Join-Path $assetProvenance $relative) -PathType Leaf)) { throw "Required third-party notice is missing: $relative" }
}
$brandingProvenance='F:\PaxAeterna\Assets\UserImports\2026-11-17-Branding\branding-provenance.json'
if ((Get-FileHash -LiteralPath $brandingProvenance -Algorithm SHA256).Hash.ToLowerInvariant() -ne 'e6ce853515cecc540fb7e1f32f81816585b038f8da29eff01cfb23f85943dc82') {throw 'The supplied studio-logo provenance changed.'}
$combatRelease=$ReleaseVersion -eq '0.5.0'
$acceptanceReport=if($combatRelease){'F:\PaxAeterna\Docs\quality\2026-11-17-0.5-Combat-UI-Abnahme.md'}else{'F:\PaxAeterna\Docs\quality\2026-11-17-0.4-UserAssets-Abnahme.md'}
$deliveryGuide=if($combatRelease){'F:\PaxAeterna\Docs\quality\Windows-Spielabschnitt-0.5.txt'}else{'F:\PaxAeterna\Docs\quality\Windows-Spielabschnitt.txt'}
if (-not (Test-Path -LiteralPath $acceptanceReport -PathType Leaf)) {throw 'The current asset-package acceptance report is missing.'}
if (-not (Test-Path -LiteralPath $deliveryGuide -PathType Leaf)) {throw 'The release-specific player guide is missing.'}
$accepted=Get-Content -LiteralPath $AcceptanceReceipt -Raw|ConvertFrom-Json
if ($combatRelease) {
    if ($accepted.schema -ne 2 -or $accepted.releaseVersion -ne $ReleaseVersion -or -not [IO.Path]::GetFullPath($accepted.report).Equals($acceptanceReport,[StringComparison]::OrdinalIgnoreCase)) {throw 'The acceptance receipt does not target this release and its combat/UI report.'}
    if (-not $accepted.guide -or -not [IO.Path]::GetFullPath($accepted.guide).Equals($deliveryGuide,[StringComparison]::OrdinalIgnoreCase) -or $accepted.guideSHA256 -ne (Get-FileHash -LiteralPath $deliveryGuide -Algorithm SHA256).Hash.ToLowerInvariant()) {throw 'The 0.5.0 player guide differs from its accepted bytes.'}
} elseif ($accepted.releaseVersion -and $accepted.releaseVersion -ne $ReleaseVersion) {throw 'The acceptance receipt targets a different release version.'}
if ($accepted.status -ne 'accepted_for_local_windows_delivery' -or -not [IO.Path]::GetFullPath($accepted.packageWindows).Equals($source,[StringComparison]::OrdinalIgnoreCase)) {throw 'Final acceptance is not ready or belongs to another package.'}
if ($accepted.shippingSHA256 -ne (Get-FileHash -LiteralPath $shippingBinary -Algorithm SHA256).Hash.ToLowerInvariant()) {throw 'The accepted executable differs from the candidate.'}
$candidateFiles=@(Get-ChildItem -LiteralPath $source -File -Recurse)
if (-not $accepted.packageFiles -or @($accepted.packageFiles).Count -ne $candidateFiles.Count -or @($accepted.packageFiles.path|Sort-Object -Unique).Count -ne $candidateFiles.Count) {throw 'The accepted complete package membership differs from the candidate.'}
foreach ($row in $accepted.packageFiles) {
    $path=[IO.Path]::GetFullPath((Join-Path $source $row.path))
    if (-not $path.StartsWith($source+'\',[StringComparison]::OrdinalIgnoreCase) -or -not (Test-Path -LiteralPath $path -PathType Leaf) -or (Get-Item -LiteralPath $path).Length -ne $row.bytes -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $row.sha256) {throw "The accepted complete package differs: $($row.path)"}
}
if ($accepted.reportSHA256 -ne (Get-FileHash -LiteralPath $acceptanceReport -Algorithm SHA256).Hash.ToLowerInvariant()) {throw 'The report differs from its final accepted bytes.'}
$requiredEvidence=@('native-tests','asset-audit','audio-device','audio-disabled','shipping-soak','lan','performance','intro-capture','visible-gameplay','source-seal')
if ($combatRelease) {
    $requiredEvidence+=@('candidate-build','combat-captures')
    if (@($accepted.evidence).Count -ne $requiredEvidence.Count) {throw 'The 0.5.0 receipt does not contain exactly its required evidence kinds.'}
}
foreach ($kind in $requiredEvidence) {
    if (@($accepted.evidence|Where-Object {$_.kind -eq $kind}).Count -ne 1) {throw "Final acceptance evidence is missing or ambiguous: $kind"}
}
foreach ($proof in $accepted.evidence) {
    if ((Get-FileHash -LiteralPath $proof.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $proof.sha256) {throw "Accepted evidence changed: $($proof.kind)"}
    if ($proof.runnerPath -and (Get-FileHash -LiteralPath $proof.runnerPath -Algorithm SHA256).Hash.ToLowerInvariant() -ne $proof.runnerSHA256) {throw "Accepted process runner changed: $($proof.kind)"}
    if ($proof.sealPath -and (Get-FileHash -LiteralPath $proof.sealPath -Algorithm SHA256).Hash.ToLowerInvariant() -ne $proof.sealSHA256) {throw 'The accepted source seal changed.'}
    if ($combatRelease -and $proof.kind -eq 'candidate-build') {
        foreach ($prefix in @('sourceSeal','sourceVerification','buildLog')) {
            $path=$proof.($prefix+'Path');$hash=$proof.($prefix+'SHA256')
            if (-not $path -or -not $hash -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $hash) {throw "The accepted candidate build dependency changed: $prefix"}
        }
    }
    if ($combatRelease -and $proof.kind -eq 'combat-captures') {
        if (@($proof.artifacts).Count -ne 24 -or @($proof.artifacts.path|Sort-Object -Unique).Count -ne 24) {throw 'The accepted combat capture dependency list must contain all 24 distinct artifacts.'}
        foreach ($artifact in $proof.artifacts) {
            if (-not $artifact.path -or -not $artifact.sha256 -or (Get-FileHash -LiteralPath $artifact.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $artifact.sha256) {throw 'An accepted combat capture dependency changed.'}
        }
    }
    if ($combatRelease -and $proof.kind -eq 'performance') {
        if (@($proof.artifacts).Count -ne 26 -or @($proof.artifacts.path|Sort-Object -Unique).Count -ne 26) {throw 'The accepted performance dependency list must contain two summaries and all 24 distinct raw artifacts.'}
        foreach ($artifact in $proof.artifacts) {
            if (-not $artifact.path -or -not $artifact.sha256 -or (Get-FileHash -LiteralPath $artifact.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $artifact.sha256) {throw 'An accepted performance dependency changed.'}
        }
    }
    if ($combatRelease -and $proof.kind -eq 'lan') {
        if (@($proof.artifacts).Count -ne 18 -or @($proof.artifacts.path|Sort-Object -Unique).Count -ne 18) {throw 'The accepted LAN dependency list must contain all 18 distinct actual stages.'}
        foreach ($artifact in $proof.artifacts) {
            if (-not $artifact.path -or -not $artifact.sha256 -or (Get-FileHash -LiteralPath $artifact.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $artifact.sha256) {throw 'An accepted LAN stage changed.'}
        }
    }
}
if ($combatRelease) {
    $buildEvidence=@($accepted.evidence|Where-Object {$_.kind -eq 'candidate-build'})[0]
    $candidateBuild=Get-Content -LiteralPath $buildEvidence.path -Raw|ConvertFrom-Json
    if ($candidateBuild.schema -ne 1 -or $candidateBuild.kind -ne 'PaxCandidateBuildReceipt' -or $candidateBuild.valid -ne $true -or $candidateBuild.releaseVersion -ne $ReleaseVersion -or $candidateBuild.shippingSHA256 -ne $accepted.shippingSHA256 -or $candidateBuild.testedPackageSHA256 -ne $accepted.testedPackageSHA256 -or $candidateBuild.runtimeInputDigest -ne $accepted.runtimeInputDigest -or $candidateBuild.buildCompleted -ne $true -or $candidateBuild.buildExitCode -ne 0 -or -not [IO.Path]::GetFullPath($candidateBuild.packageWindows).Equals($source,[StringComparison]::OrdinalIgnoreCase)) {throw 'The 0.5.0 candidate build no longer matches the accepted package and runtime inputs.'}
}
$assetEvidence=@($accepted.evidence|Where-Object {$_.kind -eq 'asset-audit'})[0]
$assetAudit=Get-Content -LiteralPath $assetEvidence.path -Raw|ConvertFrom-Json
if (-not $assetAudit.valid -or -not $assetAudit.shipping -or -not $assetAudit.requiresCookedData -or $assetAudit.expected -ne $assetAudit.processed -or $assetAudit.failed -ne 0 -or $assetAudit.soundCount -ne 173) {throw 'Final acceptance lacks a complete cooked asset/audio audit.'}
if (-not [IO.Path]::GetFullPath($assetAudit.executable).Equals([IO.Path]::GetFullPath($shippingBinary),[StringComparison]::OrdinalIgnoreCase)) {throw 'The cooked asset audit belongs to another executable.'}
if ((Get-Content -LiteralPath $acceptanceReport -Raw).Contains('Noch kein freigegebener Liefernachweis')) {throw 'The report is still explicitly an unapproved draft.'}
New-Item -ItemType Directory -Path $destination -Force | Out-Null
Get-ChildItem -LiteralPath $source -Force | Copy-Item -Destination $destination -Recurse
Copy-Item -LiteralPath $deliveryGuide -Destination (Join-Path $destination 'LESEN.txt')
Copy-Item -LiteralPath $acceptanceReport -Destination (Join-Path $destination 'PRUEFBERICHT.md')
Copy-Item -LiteralPath $AcceptanceReceipt -Destination (Join-Path $destination 'ABNAHME.json')
$licenseDestination = Join-Path $destination 'Drittanbieter'
New-Item -ItemType Directory -Path (Join-Path $licenseDestination 'LICENSES') | Out-Null
foreach ($relative in $licenseInputs) {
    Copy-Item -LiteralPath (Join-Path $assetProvenance $relative) -Destination (Join-Path $licenseDestination $relative)
}
Copy-Item -LiteralPath $brandingProvenance -Destination (Join-Path $licenseDestination 'StudioLogo-Provenienz.json')
@'
LIZENZSTAND DER BEREITGESTELLTEN ASSETS

Dieses Windows-Paket ist fuer die lokale Verwendung des Auftraggebers erstellt.
Die beiden Kenney-Soundpakete sind CC0; die unveraenderten Lizenztexte liegen
in LICENSES. Fuer die sieben GLB-Modellquellen und das ISS-Archiv wurden keine
Lizenznachweise mitgeliefert. Ihr Lizenzstand bleibt unbekannt. Der Auftraggeber
hat die Uebernahme genau dieser acht Quellen fuer sein lokales Paket ausdruecklich
akzeptiert. Die Quellnamen und SHA256-Werte stehen in UserConsent.json.
Damit wird keine Lizenz zur oeffentlichen Weiterverbreitung behauptet.

ATTRIBUTION.md beschreibt die Herkunft und den unveraenderten Lizenzstand.
Das zusaetzlich bereitgestellte Studiologo wurde auf ausdruecklichen Wunsch
unveraendert uebernommen; StudioLogo-Provenienz.json verzeichnet seine Identitaet.
Auch fuer das Logo wird keine unabhaengig gepruefte oeffentliche Lizenz behauptet.
'@ | Set-Content -LiteralPath (Join-Path $licenseDestination 'LIZENZSTAND.txt') -Encoding utf8
@'
@echo off
cd /d "%~dp0"
start "" "%~dp0PaxAeterna.exe" -nosplash -windowed -ResX=1920 -ResY=1080 -WinX=1920 -WinY=0 -ForceRes -ini:Game:[/Script/EngineSettings.GeneralProjectSettings]:bUseBorderlessWindow=True
'@ | Set-Content -LiteralPath (Join-Path $destination 'PaxAeterna-rechter-Monitor.cmd') -Encoding ascii
$files = @(Get-ChildItem -LiteralPath $destination -File -Recurse | Sort-Object FullName)
$manifest = @($files | ForEach-Object {
    [ordered]@{path=[IO.Path]::GetRelativePath($destination,$_.FullName).Replace('\','/');bytes=$_.Length;sha256=(Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash.ToLowerInvariant()}
})
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $destination 'SHA256-Dateien.json') -Encoding utf8
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($destination,$archive,[IO.Compression.CompressionLevel]::Optimal,$false)
$zip = [IO.Compression.ZipFile]::OpenRead($archive)
try {
    if (-not ($zip.Entries | Where-Object {$_.FullName -eq 'PaxAeterna.exe'})) { throw 'ZIP launcher missing.' }
    foreach ($file in $manifest) {
        $entry = $zip.GetEntry($file.path)
        if (-not $entry -or $entry.Length -ne $file.bytes) { throw "ZIP entry mismatch: $($file.path)" }
        $stream = $entry.Open()
        try {
            $hash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream)).ToLowerInvariant()
            if ($hash -ne $file.sha256) { throw "ZIP hash mismatch: $($file.path)" }
        } finally { $stream.Dispose() }
    }
} finally { $zip.Dispose() }
$archiveHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash.ToLowerInvariant()
"$archiveHash  $([IO.Path]::GetFileName($archive))" | Set-Content -LiteralPath ($archive + '.sha256') -Encoding ascii
[ordered]@{directory=$destination;archive=$archive;files=$files.Count;bytes=(Get-Item -LiteralPath $archive).Length;sha256=$archiveHash;zipEntriesVerified=$manifest.Count} | ConvertTo-Json
