# Gemeinsame Windows-/Android-Eingaben — Prüfung vom 28.11.

## Ergebnis

Der Release-Eingang besteht den Trockenlauf mit 1375 Dateien, 150 erforderlichen
Meshy-Laufzeitpaketen und Originalquellbelegen für 30 Modelle. Gewählte Profile:
`cruisers-and-raid-smart-factory-v1`, `smart-topology-debris-v1` und
`compact-rupture-v1`. Der Bericht hat bewusst `staged=false` und
`runtimeRenderVerified=false`: Es wurden hier noch keine Plattformpakete gebaut.

Nachweis: `D:/PaxAeterna-Work/ReleasePrep-20261128/paired-inputs-dry-run-r2.json`.

## Korrekturen

- Die acht ursprünglichen Basismodelle behalten ihre feste Liste von 40
  Laufzeitpaketen. Die sechs neuen Fraktionsfragmente werden über
  `--include-faction-debris` ausdrücklich aufgenommen: 30 Pakete und sechs
  native Importbelege. Die zuvor durch die veränderte Grundliste ausgelösten
  sieben Testfehler sind behoben; die alten Assertions wurden beibehalten.
- Die sechs neuen Quellen werden gegen ihre Smart-Topology-Aufträge, die
  tatsächlich erfolgreichen PBR-Aufträge, frische Provider-Exporte und die
  Blender-/Unreal-Receipts geprüft. Alle sechs frisch exportierten GLBs stimmen
  bytegleich mit den bereits eingebauten Quellen überein. Für diesen Block
  wurden keine kostenpflichtigen Meshy-Generierungen eingereicht.
- Die gemeinsame Cook-/Veröffentlichungsprüfung verlangt das gesamte neue
  Profil auf beiden Plattformen. Tests entfernen ein Trümmerpaket aus jeweils
  einem Plattform-Inventar bei weiterhin plausiblen Summenzählern; die Prüfung
  lehnt beide Fälle ab. Falsche oder fehlende Quellenbelege und zusätzliche
  Pakete werden ebenfalls abgelehnt.
- Der ursprüngliche Importer-Hash der Cruiser-/Fabrikbelege lautet
  `03acf50c6c571822a4d6e35c7c9f308376e4c18c660ef830427b8e013a051b5c`.
  Die heutige gemeinsame Datei enthält zusätzlich die sechs Fragmentrollen.
  Nach Entfernen genau dieses neuen Rollenblocks aus einer Arbeitskopie
  entstand wieder exakt der gespeicherte Hash. Die identischen historischen
  Bytes liegen jetzt unter
  `Assets/Generated/Meshy/20261128-cruisers-and-raid/importer-snapshots/`.
  Der Validator bindet ältere Importe an diesen festen Snapshot und prüft
  dessen Hash. Die heutigen Importfunktionen und alle alten Belege blieben
  unverändert. Ein veränderter oder fehlender Snapshot wird abgelehnt.

## Ausgeführte Prüfungen

- Meshy-Profile und symmetrische Plattform-Inventare: **22 Tests grün**.
- Cook-Validator: **17 Tests grün**.
- Windows-Archiv-Validator: **5 Tests grün**.
- Insgesamt **44 portable Tests** in diesen drei gezielten Läufen.
- Tatsächliche Quell-/Importprüfung: acht historische Basismodelle, danach
  alle 14 Basismodelle einschließlich neuer Fragmente, erfolgreich.
- Vollständiger Trockenlauf des Produktions-Stagers mit den aktuellen Dateien,
  einschließlich der zusätzlichen Cruiser, Archen, Anlagen und Fabrik, erfolgreich.

Diese portablen Tests und der Trockenlauf ersetzen keinen Unreal-Build,
keine visuelle Endabnahme, keinen APK-Start und keinen Crossplay-Lauf.

## Android

`build_android.ps1 -IncludeX64 -ValidateOnly` besteht mit:

- Unreal 5.8, SDK API 36, NDK 27.2.12479018, Java 21.
- Projektversion 0.7.4 / Android-Versioncode 7004.
- ARM64 und x64 sind als Bauziele vorhanden.
- ADB meldet `emulator-5576`, Modell `sdk_gphone64_x86_64`.
  Das ist kein Beleg für ein physisches ARM64-Gerät.

Es wurden keine Emulator-App ersetzt, kein APK installiert, keine Signierungsdaten
ausgegeben und kein Android-Build gestartet.

## Nachweise

Alle Laufnachweise dieses Blocks liegen unter
`D:/PaxAeterna-Work/ReleasePrep-20261128/`:

- `meshy-provenance-red.log`
- `meshy-staging-baseline.log`
- `debris-profile-red.log`
- `debris-profile-both-platforms-r2.log`
- `importer-snapshot-red.log`
- `importer-snapshot-green.log`
- `cook-verifier-regression.log`
- `archive-verifier-regression.log`
- `legacy-actual-source-verification.json`
- `all-meshy-actual-source-verification.json`
- `android-toolchain-validation.json`
- `adb-devices.txt`

Die frische Exportprüfung liegt zusätzlich im Projekt unter
`Assets/Generated/Meshy/20261128-faction-debris-smarttopology-r1/source-delivery-verification.json`.
Die ursprünglichen Quellen wurden nicht überschrieben.

## Fortsetzung

Die an den Nutzer übergebene Beta PID 42272 läuft weiterhin rechts. Die offene
Rückfrage zum regulären Ende bleibt bestehen. Vor dem Staging und Paketbau
muss der Arbeitsblock `2026-11-28-shockwave-readability-work.md` fertiggestellt
und im Spiel geprüft werden. Danach den Staging-Trockenlauf gegen den dann
aktuellen Quellstand wiederholen und denselben neuen Eingabesatz für beide
Plattformen verwenden. Bisher kein Commit, kein Push und kein neuer Release.
