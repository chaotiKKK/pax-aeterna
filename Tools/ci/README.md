# PaxAeterna – CI- und Build-Skripte

Reproduzierbare Build-Einstiegspunkte für das PaxAeterna Remake (Meilenstein 1, M3).

Alle Skripte verwenden absolute Pfade unter `F:\PaxAeterna` und damit Aufrufe, die
unabhängig vom aktuellen Arbeitsverzeichnis funktionieren.

## Übersicht

| Bereich | Pfad | Zweck |
| --- | --- | --- |
| Windows-Build | `Tools\ci\build_windows.ps1` (Kurzform: `Tools\ci\BuildWindows.bat`) | Unreal Build (UBT) des `PaxAeterna`-Game-Targets (Win64) |
| Android-APK | `Tools\ci\build_android.ps1` | Unreal Automation Tool (`BuildCookRun`) für Android |
| Bootstrap | `Tools\unreal\Bootstrap\bootstrap.py` | Graubild-Szene per Editor-Skript (`UnrealEditor-Cmd -ExecCmds`) |
| PaxSimTest | `Tools\cmake\PaxSimTest` | Eigenständiges C++-Testprogramm des PaxSim-Kerns (CMake, ohne Engine-Abhängigkeit) |
| Taktik-Balance | `Tools\ci\run_tactic_balance.ps1` | 3×200-Seed-Guardrail für alle Rassen-, Doktrin-Paarungen und AI-Profile, inkl. 95-%-CI und Replikatmatrizen |
| Audio-Audit | `Tools\ci\audit_audio.ps1` | 66 Cues: Quell-WAV, Manifest, Unreal-Loader und nicht-stille Waveform in einem fail-closed Lauf |
| Audio-Geräteprobe | `Tools\ci\test_audio_device.ps1` | Echte Wiedergabe aller 66 Cues über das lokale Audiogerät: 61 Ein-Schüsse, 5 Loops mit 2,5-s-Sustain, isoliertes `-UserDir` |

## Kanonischer Baum und Build-Spiegel

Kanonischer Baum für alle CI-, Build- und Release-Skripte ist `Development/Tools/ci/`.
`Project/Tools/ci/` ist der Laufzeit-Spiegel für Builds über `Project/PaxAeterna.uproject`.
Die im Skript `verify_build_release_mirror.ps1` gelisteten Build- und Release-Skripte
sind in beiden Bäumen byte-gleich zu halten. Die entfernten Sector-Survival-Skripte
`seal_survival_assets.py` und `test_survival_crossplay.py` dürfen in keinem der beiden
Bäume liegen. Die Prüfung läuft aus beiden Bäumen gleich:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Development/Tools/ci/verify_build_release_mirror.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Project/Tools/ci/verify_build_release_mirror.ps1
```

Im sauberen Zustand meldet sie `PASS build/release mirror identical: 17 scripts`
(Exit 0). Eine Abweichung, eine fehlende Kopie oder ein zurückgekehrtes Alt-Skript
führt zu `FAIL ...` und Exit 1.

Die Release-Tests `test_package_cook_maps.py`, `test_archive_windows_release.py` und
`test_verify_public_cook.py` unter `Project/Tools/tests/` entsprechen ebenfalls dem
Development-Stand; die früheren Sector-Survival-Tests wurden dort entfernt.

## Taktik-Balance-Guardrail

Der Harness prüft alle Rassen aus `FPaxCampaignCatalog::ExpandedRaces()` als
explizite Spieler-/Gegnerachse, 4 × 4 Doktrin-Paarungen über die Profile
`standard`, `aggressive` und `defensive` mit 200 Seeds je Zelle und standardmäßig
**drei unabhängigen Replikaten** (Default; Minimum 2, Maximum 20) und 600 Seeds
je Rassen-/Doktrin-/Profilzelle im Aggregat. Jedes Replikat
besitzt eine eigene Rassenmatrix und wird separat gegen die 33–67-%-Leitplanke
geprüft. Er schreibt maschinenlesbare Aggregat- und Replikatmatrizen (JSON/CSV)
mit Rassenachse und beendet sich bei einer Bandverletzung mit Exit-Code 1.
Jedes Replikat verwendet einen eigenen Seed-Block; das Haupt-JSON weist die
Disjunktheit der 9.600 Seeds und die Unterscheidbarkeit der 432-Zellen-Matrizen
im `audit`-Objekt nach. Methodik, Zielband, Audit und der negative Fehlerfall
stehen in [`Docs/TacticBalance.md`](../../Docs/TacticBalance.md).

```powershell
powershell -ExecutionPolicy Bypass -File Tools/ci/run_tactic_balance.ps1
```

Das Skript validiert nach dem Lauf sowohl `tactic-balance.json` als auch
`tactic-balance-replicates.json` mit `ConvertFrom-Json`. Zusätzlich prüft es
`pass`, das Unabhängigkeits-Audit (`seedBlocksDisjoint`, `seedOverlap == 0`,
`replicateMatricesDistinct`, `replicatesDifferFromAggregate`) und die Anzahl der
Replikate im Replikat-JSON. Jede Abweichung beendet das Skript mit Exit-Code 1.

Optional ohne erneute CMake-Konfiguration direkt:

```powershell
Tools/cmake/PaxSimTest/build-tactic-msvc/Release/PaxTacticBalance.exe `
  --seeds=200 --repeats=3 --seed-base=730000 --profiles=all `
  --out=Saved/Automation/TacticBalance-race-repeats-20261130
```

## Audio-Audit

Der kombinierte Audit prüft für alle 66 Cues im `EPaxAudioCue`-Enum die
Manifest-/Quelldatei, die dekodierte 48-kHz-Waveform (Peak, RMS, aktiver Anteil,
DC-Offset, Loop-Naht) und das tatsächliche Laden als `SoundWave` im Unreal-Editor.
Ein fehlendes `.uasset` beendet den Lauf mit Exit-Code 1 und nennt den Cue.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/ci/audit_audio.ps1 `
  -Output Saved/Automation/AudioAudit-neu `
  -Project C:/PaxAeterna/PaxAeterna.uproject
```

## Audio-Geräteprobe

`test_audio_device.ps1` startet im Standardmodus (ohne `-TitleCombat`/`-DisableAudio`) **alle 66 Cues** einzeln auf dem
echten Audiogerät: 61 Ein-Schüsse werden mit aktiver, spielender
`UAudioComponent`-Komponente, authored Dauer, Kanälen, Gerät und Component-ID
nachgewiesen; die fünf Loops `QuietSpace`, `CombatSpace`, `TitleSpace`,
`MusicGalaxy` und `MusicTension` müssen mindestens **2,5 Sekunden** anhaltend
spielen und werden als `sustainedPlaybackVerified` markiert. Der Report enthält
66 `cues`-Einträge, 66 geladene SoundWaves und keinen 10000-s-Dauerwert.
Während des Probe-Laufs werden reguläre Spiel-Cues unterdrückt, damit sie den
Sustain-Loop nicht aus dem SFX-Budget verdrängen.

```powershell
powershell -ExecutionPolicy Bypass -File Tools/ci/test_audio_device.ps1 `
  -Output C:/PaxAeterna/Saved/Automation/AudioDevice-Release-1.0.2-66cues.json `
  -DeadlineSeconds 240
```

`-TitleCombat` prüft weiterhin nur die drei Titelkampf-Cues. `-DisableAudio`
bleibt der negative `-nosound`-Fall und erwartet 66 angeforderte, 0
abgeschlossene Cues. Der Lauf ist ein Editor-Runtime-Nachweis; Shipping/Cooked
und ein menschlicher Hörtest sind damit nicht bewiesen.

Die logischen Audio-Tests laufen über den Qualitäts-Wrapper:

```powershell
powershell -ExecutionPolicy Bypass -File Tools/ci/test_quality.ps1 `
  -Filter Pax.Campaign.Audio `
  -Output Saved/Automation/AudioTests-neu `
  -Project C:/PaxAeterna/PaxAeterna.uproject
```

Busse, Cues, Betten, Ducking, Interaktionszuordnung, Fehlfall und die tatsächlich
beobachteten Ergebnisse stehen in
[`Docs/quality/Audio-Integration.md`](../../Docs/quality/Audio-Integration.md).

## Windows-Build

Voraussetzungen: Unreal Engine 5.8.3 (`C:\Program Files\Epic Games\UE_5.8`), .NET SDK.

```powershell
powershell -ExecutionPolicy Bypass -File "F:\PaxAeterna\Tools\ci\build_windows.ps1"
```

Das Skript ruft den UnrealBuildTool (`UnrealBuildTool.dll`) mit folgendem Befehl auf:

```text
dotnet UnrealBuildTool.dll -project=F:\PaxAeterna\PaxAeterna.uproject -target=PaxAeterna -platform=Win64 -configuration=Development -mode=Build
```

Ergebnis: `F:\PaxAeterna\Binaries\Win64\PaxAeterna\PaxAeterna.exe`

Kurzform:

```bat
F:\PaxAeterna\Tools\ci\BuildWindows.bat
```

## Android-APK

```powershell
powershell -ExecutionPolicy Bypass -File "F:\PaxAeterna\Tools\ci\build_android.ps1"
```

Das Skript setzt vor dem Build die Android-Umgebung (SDK/NDK/JDK, .NET-Runtime) und
führt anschließend den Unreal Automation Tool aus:

```text
BuildCookRun -project=F:\PaxAeterna\PaxAeterna.uproject -clientconfig=Development -platform=Android -noP4 -build -cook -stage -pak -archive -archivedirectory=F:\PaxAeterna\Saved\Staged
```

Ergebnis: APK wird über das UAT-Staging-Verfahren unter `F:\PaxAeterna\Saved\Staged` erzeugt.

## Bootstrap der Graubild-Szene

Editor-Start mit `-ExecCmds`, um das Bootstrap-Skript `Tools\unreal\Bootstrap\bootstrap.py`
für die Graubild-Szene auszuführen:

```text
UnrealEditor-Cmd.exe -Project="F:\PaxAeterna\PaxAeterna.uproject" -ExecCmds="py \"F:\PaxAeterna\Tools\unreal\Bootstrap\bootstrap.py\""
```

Alternativer Smoke-Test ohne Level-Operationen:

```text
UnrealEditor-Cmd.exe -ExecCmds="help"
```

## Headless-Screenshot und Console-Commands (M3, Task 8)

Das Modul `PaxGame` stellt `UPaxScreenshotLibrary::CaptureViewToPng` bereit
(SceneCapture2D → `UTextureRenderTarget2D` → `FImage` → PNG). Damit lassen sich
Bilder der Galaxiekarte ohne sichtbaren Game-Viewport erzeugen – für Automation-Tests,
Build-Beweise und Android-QA.

Das Editor-Modul `PaxEditor` registriert dafür zwei Console-Commands
(verfügbar in Editor-Play-In-Editor sowie in `-ExecCmds`-Läufen):

| Command | Wirkung |
| --- | --- |
| `Pax.Bootstrap` | Initialisiert die Graubild-Szene (Stern-Platzhalter, Idempotenz über `FPaxEditorCommand::SpawnedStars`) |
| `Pax.MapScreenshot [Dateipfad]` | Erstellt ein Headless-PNG der Galaxiekarte; ohne Argument unter `Saved\Screenshots\Map.png` |

Beispiel:

```text
UnrealEditor-Cmd.exe -Project="F:\PaxAeterna\PaxAeterna.uproject" -ExecCmds="Pax.Bootstrap; Pax.MapScreenshot; Quit" -nosplash -nosession -unattended -nopause -nop4
```

Der zugehörige Automation-Test `Pax.Screenshot.Capture` erzeugt
`F:\PaxAeterna\Saved\Screenshots\PaxScreenshotTest.png` (1280×720) und prüft,
dass die Datei existiert.

## PaxSimTest

```bash
cmake -S F:\PaxAeterna\Tools\cmake\PaxSimTest -B F:\PaxAeterna\Tools\cmake\PaxSimTest\build
cmake --build F:\PaxAeterna\Tools\cmake\PaxSimTest\build
ctest --test-dir F:\PaxAeterna\Tools\cmake\PaxSimTest\build
```

Das Testprogramm bindet die PaxSim-Quellmodule aus `F:\PaxAeterna\Source\PaxSim` ein und
baut ohne Engine-Abhängigkeit als eigenständige C++-Executable.

## Verzeichnisstruktur

```
F:\PaxAeterna\Tools\
├── ci\
│   ├── README.md
│   ├── BuildWindows.bat
│   ├── build_windows.ps1
│   └── build_android.ps1
├── unreal\
│   └── Bootstrap\
│       ├── bootstrap.py
│       └── __pycache__\
├── blender\
└── cmake\
    └── PaxSimTest\
        ├── CMakeLists.txt
        ├── PaxSimTest.cpp
```

## Aktueller Stand

- Windows-Build: erfolgreich (`PaxAeterna.exe`, geprüft in M3 Task 8, M4 und M5).
- Automation-Suite: **18/18 grün** (M3/M4 plus `Pax.Sim.Battle`, `Pax.Battle.Sequence`, `Pax.Battle.Tactics`).
- Android: `BuildCookRun` erfolgreich (ExitCode 0), Cook ohne Fehler; Ergebnis liegt
  unter `Saved\Staged\Android\PaxAeterna-arm64.apk` (inkl. `PaxAeterna-Android.pak`).

## Spielschleife (M4)

Ab Meilenstein 4 zeigt der Build eine echte 4X-Runde:

| Bereich | Datei(en) | Inhalt |
| --- | --- | --- |
| Regelkern | `Source/PaxSim/FPaxGameState.*` | `EndCycle()` (Einkommen, Unterhalt, Energie-Zähne, Forschung, KI, Sieg), 6 Gebäude, `FSimCycleReport` |
| Session | `Source/PaxGame/PaxSession.*` | `UPaxSessionSubsystem` als Fassade auf `FPaxGameState` |
| HUD | `Source/PaxGame/PaxHudFactory.*`, `PaxHudWidget.*` | Ressourcenleiste, Zyklustext, „Zyklus beenden" – komplett aus C++ |
| Panels | `Source/PaxGame/PaxInfoPanels.*` | System (Bau), Forschung (Flux/Aegis), Designer (Rumpf/Module), Diplomatie (Geschenk/Spionage/Krieg) |

Start (entwickelt/gepackt):

```text
F:\PaxAeterna\Saved\Staged\Windows\PaxAeterna.exe -windowed -ResX=1600 -ResY=900
```

Steuerung: Maus (Orbit RMB, Pan MMB, Zoom Rad, Auswahl LMB), Touch (1 Finger Orbit, 2 Finger Zoom, Tap Auswahl).
Der „Zyklus beenden"-Button rechnet Einkommen/Unterhalt/Forschung/KI und aktualisiert HUD + Panels.

Ein HUD-Nachweis liegt unter `F:\PaxAeterna\Saved\Screenshots\M4_Hud.png`.

## Gefecht (M5)

Ab Meilenstein 5 gibt es ein vollständig aufgelöstes Gefecht mit Taktikkarten, Rundenprotokoll und 3D-Sequenz:

| Bereich | Datei(en) | Inhalt |
| --- | --- | --- |
| Regelkern | `Source/PaxSim/FPaxSimTypes.h`, `FPaxGameState.*` | `FSimCombatRound`/`FSimCombatResult`, `ResolveBattle(...)`: Schilde, 20 % Streuung (LCG), Rückzug unter 20 %, Schild-Regeneration, Sieger, Rückschreiben der Verluste |
| 3D-Sequenz | `Source/PaxGame/PaxBattleSequence.*` | `APaxBattleSequenceActor`: 2×3 Schiffe (Engine-Sphere, emissiv), Zeitachse 1,2 s/Runde, Hüllen-Skalierung, Tracer, `Play`/`SkipToEnd`/`SetSpeed` |
| Taktik-UI | `Source/PaxGame/PaxBattleTacticsPanel.*` | Panel rechts: Halten (Fernband, Raketen ×2), Durchbruch (Nahband, Ionen ×2), Schirm (Verteidiger) + Ergebnis (Runden, Hüllen, Sieg) |
| Verdrahtung | `Source/PaxGame/PaxGalaxyGameMode.*` | `StartBattle(PlayerTactic)` rechnet, spawnt die Sequenz über dem System und aktualisiert Panel/HUD |

Taktik-Regeln (Design §2.5):

| Karte | Band | Effekt |
| --- | --- | --- |
| Halten | Fern | Raketenbucht (Modul 3) ×2 |
| Durchbruch | Nah | Ionenlanze (Modul 2) ×2, Raketenbucht ×1 |
| Schirm | – | Kapitalschiff (Rumpf 4) absorbiert, Geleitschiff (Rumpf 2) nimmt ×2 |

Ablauf im Spiel: Taktik-Panel rechts zeigt die Karten; ein Klick auf „Halten"/„Durchbruch"/„Schirm" löst das Gefecht aus. Der Log zeigt `Gefecht gestartet (Taktik <n>, <m> Runden)`, das Panel danach Runden/Hüllen/Sieg. Die Sequenz läuft als 3D-Playback über der Galaxiekarte (1,2 s pro Runde, `SkipToEnd`).

Integration (M5, Task 7):

- `FPaxGameState::SpawnStartingFleets()` – je Fraktion Kreuzer + Korvette; Aufruf in `EnsureFactions()`/`StartNewGame()`. Ohne diese Startflotten war das Gefecht im Spiel nicht erreichbar.
- `UPaxBattleTacticsPanel::StartBattle()` delegiert an `APaxGalaxyGameMode::StartBattle()` (der rechnet, spawnt die Sequenz und meldet über `ShowResult()` zurück). Fallback ohne GameMode für Automation-Tests.
- `ResultText` (Gefecht) und `StatusText` (Zyklus/Flotten/Relation) sind getrennt – `Refresh()` überschreibt das Ergebnis nicht mehr.
- `APaxGalaxyGameMode::EnsureSession()` erzeugt das Session-Subsystem notfalls transient (headless/testbar).

Tests: `Pax.Sim.Battle` (Determinismus, monotone Hüllen, Taktik-Effekt, Sieger), `Pax.Battle.Sequence` (Dauer/Play/Skip/Endhüllen), `Pax.Battle.Tactics` (Panel, Kartenwahl, Ergebnis), `Pax.Battle.GameMode` (Startflotten, GameMode-Sequenz, Skip, zweites Gefecht).

Hinweis: `PaxSim` bleibt engine-frei – kein `UE_LOG`/`TEXT`/`int32`; das prüft der CMake-Build `Tools\cmake\PaxSimTest`.

## AAA-Visuals (M7)

Meilenstein 7 bringt die durchgehende Art Direction: Render-Pipeline, Master-Materialien,
Blender-Meshes, UI-Style-System und Gefechts-Cinematic. Alles aus Code/Skript, keine
Blueprint-Assets.

| Bereich | Datei(en) | Inhalt |
| --- | --- | --- |
| Render-Pipeline | `Source/PaxGame/PaxRenderSettings.*`, `PaxRenderPipeline.*` | EV100 9.5, Bloom 0.35/-1, Saettigung 1.10, Kontrast 1.05, Vignette 0.35, Motion Blur 0/0.2; Volumetrics am `AExponentialHeightFog` |
| LookDev-Buehne | `Source/PaxGame/PaxLookDev.*` | `APaxLookDevActor::BuildStage(World, Mode)` (1=Karte, 2=Gefecht, 3=Detail/HUD); Console `Pax.LookDev <0-3>` (nur `!UE_BUILD_SHIPPING`) |
| Master-Materialien | `Tools/unreal/Materials/build_materials.py` | `M_PaxHull/Planet/Star/Nebula/Route` (Emissive-Fallback) nach `/Game/Pax/Materials` |
| Meshes | `Tools/blender/build_ships.py`, `build_planets.py`, `Tools/unreal/Import/import_assets.py` | Kitbash + Subsurf + Greebles, LOD0/1/2, Vertex-Farbe "Accent"; Import nach `/Game/Pax/{Ships,Planets,Station,Asteroids}` |
| Assets (Runtime) | `Source/PaxGame/PaxAssetLibrary.*`, `PaxMaterialLibrary.*` | Mesh-/Material-Loader mit Kandidatenpfaden und Fallback (Engine-Primitive/Emissive) |
| UI-Style | `Source/PaxGame/PaxUiStyle.*`, `PaxHudFactory.*` | Palette, Typo 28/22/16/13, Rounded-Box-Brushes, Zustaende (Pressed = dickere Akzentkante, Disabled = 35 %), `MotionSeconds()=0.12` |
| Gefechts-Cinematic | `Source/PaxGame/PaxBattleSequence.*` | Kamera-Dolly 2,5 s, 1,2 s/Runde, Speed 1x/2x/4x, `SkipToEnd`, Effekt-Pool (<=200), 6 Trueummer, Events `OnRoundPlayed`/`OnImpact`/`OnFleetDestroyed` |
| Speed/Skip-UI | `Source/PaxGame/PaxBattleTacticsPanel.*` | Tempo-Umschalter (1x/2x/4x) und Skip-Button, an die laufende Sequenz gebunden |

### Build & Nachweise

```powershell
# Materialien + Meshes importieren (Editor-Python)
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  -Project="F:\PaxAeterna\PaxAeterna.uproject" `
  -ExecutePythonScript="F:/PaxAeterna/Tools/unreal/Import/import_assets.py" `
  -unattended -nosplash -nop4

# Meshes neu bauen (Blender)
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background `
  --python F:\PaxAeterna\Tools\blender\build_ships.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background `
  --python F:\PaxAeterna\Tools\blender\build_planets.py
```

Beweis-Captures (1920x1080, mit Render-Pipeline):

| Datei | Modus | Inhalt |
| --- | --- | --- |
| `Saved\Screenshots\LookDev\map.png` | `Pax.LookDev 1` | Galaxiekarte: Stern + Korona, 3 Planeten, 2 Fraktionsschiffe |
| `Saved\Screenshots\LookDev\battle.png` | `Pax.LookDev 2` | Gefecht: zwei Formationen (je 3 Schiffe), Fraktions-Akzente |
| `Saved\Screenshots\LookDev\detail.png` | `Pax.LookDev 3` | Detail/HUD: eine Welt + Hero-Schiff |

Tests (Automation): `Pax.Render.Settings`, `Pax.Render.Pipeline`, `Pax.LookDev.Build`,
`Pax.LookDev.Capture`, `Pax.Material.Library`, `Pax.Asset.Meshes`, `Pax.Style.Contrast`,
`Pax.Style.Typo`, `Pax.Style.Panels`, `Pax.Battle.Cinematic`.

Performance-Ziel: >= 60 fps @ 1080p (`stat unit` / `stat gpu` im LookDev-Lauf).

## LAN-Multiplayer (M6)

Host-autoritatives LAN (Windows hostet, Windows + Android als Gäste). Der Host
besitzt den echten `FPaxGameState`, validiert Befehle und pusht Snapshots; Gäste
schicken nur Befehle und spielen Snapshots + Gefechtsprotokolle ab.

| Bereich | Datei(en) | Inhalt |
| --- | --- | --- |
| Snapshot (engine-frei) | `Source/PaxNet/FPaxNetTypes.h` | `FPaxNetSnapshot`: Zyklus, Ressourcen, Bevölkerung, Gebäude, Flotten, Fraktionen, Diplomatie, Forschung, Designs, Energie-Zähne, Gefechtsprotokolle |
| Konvertierung | `Source/PaxNet/PaxNetLibrary.*` | `ToSnapshot(FPaxGameState)`, `ValidateCommand(Snapshot, Command, FactionId, FactionB)` |
| Session (Gast) | `Source/PaxGame/PaxSession.*` | `UPaxSessionSubsystem::ApplySnapshot(Snapshot)` |
| Netzwerk-Gamemode | `Source/PaxGame/PaxNetGameMode.*` | `APaxNetGameMode`: Host-Autorität (`IsHostAuthority`), Server-RPCs (`ServerEndCycle/Build/ChooseResearch/SetDesign/Diplomacy/Battle`), Multicast (`MulticastPushSnapshotBytes`, `MulticastPushCombat`), `PushSnapshot()` |
| PlayerState | `Source/PaxGame/PaxNetPlayerState.*` | Fraktion + Host-Flag |
| Verbindungs-UI | `Source/PaxGame/PaxNetSessionWidget.*` | IP-Feld, Host/Beitritt-Buttons, Statuszeile (Styled, Task 4) |

### RPCs

| Richtung | RPC | Zweck |
| --- | --- | --- |
| Client → Server | `ServerEndCycle` | Zyklus beenden (Host rechnet) |
| Client → Server | `ServerBuild(SystemId, TypeId)` | Gebäude bauen |
| Client → Server | `ServerChooseResearch(PathId, DecisionId)` | Forschungsentscheidung |
| Client → Server | `ServerSetDesign(HullClassId, ModuleIds)` | Schiffsdesign speichern |
| Client → Server | `ServerDiplomacy(Action, FactionB, Value)` | Diplomatie/Spionage |
| Client → Server | `ServerBattle(PlayerTactic)` | Gefecht auslösen (Host rechnet) |
| Server → Clients | `MulticastPushSnapshotBytes(TArray<uint8>)` | Snapshot verteilen |
| Server → Clients | `MulticastPushCombat(int32 RoundCount)` | Gefechtsprotokoll-Signal |

### Regeln

- **Host-Autorität:** nur `IsHostAuthority()` rechnet; Gaste schicken Befehle, die
  der Host gegen `ValidateCommand` prüft (Fremdfraktion abgelehnt).
- **Snapshots statt Events:** robust gegen Packet Loss; Gefechtsprotokolle reisen
  separat für die 3D-Sequenz.
- **Standalone:** ohne Netzwerk läuft `APaxNetGameMode` als Host mit einem Spieler
  (Automation grün).

### Build & Tests

```powershell
# Editor-Build (inkl. PaxNet)
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" PaxAeternaEditor Win64 Development -Project="F:\PaxAeterna\PaxAeterna.uproject"

# Tests
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -Project="F:\PaxAeterna\PaxAeterna.uproject" -ExecCmds="Automation RunTests Pax; Quit" -TestExit="Automation Test Queue Empty" -nosplash -nosession -unattended -nopause -nop4 -ReportOutputPath="F:\PaxAeterna\Saved\Automation"
```

Tests: `Pax.Net.Snapshot`, `Pax.Net.Library`, `Pax.Net.Session`, `Pax.Net.Widget`,
`Pax.Net.Transport`.

### Bekannte Grenzen (Slice)

- IP-Eingabe statt UDP-Discovery.
- Kein Dedicated Server.
- Android baut mit, ist aber nicht auf einem Gerät verifiziert (M7 offen).
