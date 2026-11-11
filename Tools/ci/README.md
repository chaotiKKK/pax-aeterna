# PaxAeterna – CI- und Build-Skripte

Reproduzierbare Build-Einstiegspunkte für das PaxAeterna Remake (Meilenstein 1).

Alle Skripte verwenden absolute Pfade unter `F:\PaxAeterna` und damit Aufrufe, die
unabhängig vom aktuellen Arbeitsverzeichnis funktionieren.

## Übersicht

| Bereich | Pfad | Zweck |
| --- | --- | --- |
| Windows-Build | `Tools\ci\build_windows.ps1` (Kurzform: `Tools\ci\BuildWindows.bat`) | Unreal Editor-Build (UBT) des `PaxAeterna`-Game-Targets |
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

Das Skript setzt vor dem Build die Android-Umgebungsvariablen (Android SDK/NDK/JDK,
.NET-Runtime) und führt anschließend den Unreal Automation Tool aus:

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
│       └── __pycache\
├── blender\
└── cmake\
    └── PaxSimTest\
        ├── CMakeLists.txt
        ├── PaxSimTest.cpp
```

## Aktueller Stand

- Windows-Build (Task 5) und Android-APK (Task 6) waren zum Zeitpunkt der Dokumentation am
  UBT (UnrealBuildTool) blockiert; die Befehle und Umgebungsvariablen sind hier als
  reproduzierbare Referenz festgehalten.
