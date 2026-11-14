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

- Windows-Build: erfolgreich (`PaxAeterna.exe`, geprüft in M3 Task 8 und M4).
- Automation-Suite: **15/15 grün** (`Pax.Camera.Orbit`, `Pax.Editor.Commands`,
  `Pax.GalaxyMap.Routes`, `Pax.GalaxyMap.Stars`, `Pax.Game.Bootstrap`, `Pax.Hud.Bind`,
  `Pax.Hud.Factory`, `Pax.Input.Bindings`, `Pax.Panel.Diplomacy`, `Pax.Panel.ResearchDesigner`,
  `Pax.Panel.System`, `Pax.Planets.Zoom`, `Pax.Screenshot.Capture`, `Pax.Selection.Trace`,
  `Pax.Session.Facade`).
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
