# Modern Pax Quality Implementation Plan

> **For agentic workers:** Execute this approved plan task-by-task with parallel agents on disjoint files and root-owned Unreal build/test processes. Use checkbox steps for progress.

**Goal:** Einen modernen, an Pax Imperia orientierten Spielabschnitt mit echten Blender-Assets, funktionierender Bedienung und belegter Performance liefern.

**Architecture:** PaxSim bleibt Regelautorität; Session, Szene und HUD werden wiederverwendet. Assetproduktion und Staging-Import liefern validierte Produktionsassets an die gemeinsame Bibliothek. Deterministische Szenarien und Regressionstests prüfen denselben Spielpfad.

**Tech Stack:** Unreal Engine 5.8.3 C++/Python, Blender 5.2.1 LTS Python, CMake/Ninja, Windows PowerShell.

**Spec:** `Docs/superpowers/specs/2026-11-16-modern-pax-quality-design.md`

## Global Constraints
- Windows 1080p als erste Referenz, Unreal 5.8.3, Blender 5.2.1 LTS.
- PaxSim bleibt enginefrei; aktuelle Hull-IDs und separate Schildverrechnung sind maßgeblich.
- Schiff LOD2 maximal 5.000 Dreiecke, drei LODs, UVs und Akzentmasken; Materialsektionen 1–2.
- Visuelle Bedienung ausschließlich auf dem rechten physischen Monitor.
- Keine kostenpflichtigen Provider, keine Installation zusätzlicher Game-Dev-CLI, keine fremden Prozesse beenden.
- Root serialisiert Engine-/Build-/Import-Läufe und prüft Prozesse sowie freien Platz davor. Unteragenten starten keine Unreal-Prozesse.

## Task 1: Regressionen und wiederverwendbare Bedienung
**Files:** `PaxOrbitCamera.*`, `PaxGalaxyPlayerController.*`, `PaxSelection.*`, `PaxGalaxyGameMode.*`, `PaxDemoRoundActor.*`, neuer `Source/PaxTests/PaxInteractionTests.cpp`.
**Interfaces:** Vorhandenes `SpawnGalaxy`, `BuildPlanning`, Orbit/Pan/Zoom/Apply; bestehende Getter erhalten.
- [x] Regressionsfälle vor Produktionsänderungen ergänzen: `Orbit->Zoom(1.0f)` muss die Camera-Komponente bewegen; Demo verwendet vorhandene Karte/HUD statt zusätzliche zu erzeugen.
- [x] Root baut Editor und führt die neuen Tests gegen Altstand aus; erwartete Fehler protokollieren.
- [x] Kameraänderungen anwenden, UI-plus-Spiel-Eingabe, Touch-Deprojektion/Auswahlfilter und idempotente gemeinsame Demo-Szene umsetzen.
- [x] Dieselben Tests nach Build grün prüfen; vorhandene Gameplay-/Demo-Tests erhalten.

## Task 2: Lokale Blender-Assets und messbare Budgets
**Files:** `Tools/blender/build_ships.py`, `build_planets.py`, gemeinsame Generatorhilfen, `Tools/blender/out`, `Tools/blender/source`, Texturen und Assetmanifest.
**Interfaces:** Bestehende Namen `CRV_Lance_01`, `CRL_Vigil_01`, `PLN_Rock_01`, `PLN_Ocean_01`, `PLN_Gas_01`; Exportgruppen LOD0/1/2 und Farblayer für Akzente erhalten.
- [x] Vorhandene Exporte gegen LOD2≤5000/3 LODs prüfen und Budgetverletzung protokollieren.
- [x] Zwei lesbare Hard-Surface-Schiffe und drei Planetentypen mit UVs, korrekten Normalen, Akzentmasken und gemeinsamer PBR-Oberfläche erzeugen; `.blend` speichern.
- [x] Blender im Hintergrund ausführen; jeden Export/Manifestwert auf Existenz, Dreiecke, Materialslots und Bounds prüfen.
- [x] Vorschau rendern und visuell prüfen; große Form/Silhouette vor Kleinteilen korrigieren.

## Task 3: Shader und ausfallsicherer Import
**Files:** `Tools/unreal/Materials/build_materials.py`, `Tools/unreal/Import/import_assets.py`, Python-Regressionen in `Tools/tests`.
**Interfaces:** Kanonische `/Game/Pax/{Ships,Planets,Materials,Station,Asteroids}`-Namen bleiben bestehen; PBR-Texturen und vorhandene Library-Parameter anschließen.
- [x] Python-Tests für fehlende/defekte FBX vor kanonischen Schreiboperationen sowie fehlerhafte LODs erstellen und Rotzustand belegen.
- [x] Alle Quellen vorprüfen, in temporären Content-Pfad importieren, LODs/Materialien validieren, alten Stand sichern und erst dann übernehmen; Fehlerstatus statt Log-Weiterlauf.
- [x] Route aus skalarem UV-Muster und RGB-Farbe bilden, Parameter anschließen; Hull-PBR und unterscheidbare Planetenoberflächen ergänzen.
- [x] Python-Regressionen grün; Root führt echten Fehlimport-Versuch und regulären Import aus und prüft Hashes/Assets/Shader.

## Task 4: Produktionsdarstellung, Details und Gefecht
**Files:** `PaxGalaxyMapActor.*`, `PaxSystemDetail.*`, `PaxLookDev.cpp`, `PaxRenderSettings.*`, `PaxRenderPipeline.cpp`, `PaxMaterialLibrary.*`, `PaxBattleSequence.*`, `PaxTests.cpp` und fokussierte neue Render-/Battle-Tests.
**Interfaces:** Bibliothek lädt gemeinsame Pflichtassets; `Advance`, `SkipToEnd` und Getter bleiben testbar; Darstellung bleibt vom Simulationskern getrennt.
- [x] Regression für Kamera-Weltdistanz und Systemwechsel, echte Ship-Meshes statt Kugeln, 3 LODs und begrenzte VFX erstellen; Rotzustand bestätigen.
- [x] Belichtung korrigieren, Komposition/Skalierung/Licht einstellen, echte Assets an Spiel/LookDev/Gefecht binden, Systemdetails bei Auswahlwechsel ersetzen.
- [x] VFX-Raumbezug/Pool/Lebensdauer korrigieren und Abschluss/Rückkehr implementieren.
- [x] Neue Tests grün; Pflichtasset-/Shaderfehler als Abnahmefehler behandeln.

## Task 5: Simulation, reproduzierbare Messung und Windows-Lieferung
**Files:** `Tools/cmake/PaxSimTest/PaxSimTest.cpp`, `Tools/ci`, fokussierter Benchmark-Actor/Runner, `Config`, Abnahmebericht.
**Interfaces:** Gleicher Seed/Kamera/Workload, 1080p, kein verstecktes Upscaling, feste Aufwärm-/Messzeit; Rohdaten erhalten.
- [x] Den bestehenden CTest-Fehler reproduzieren, alte capital3/x0- und Escort-Erwartungen auf aktuelle Regeln korrigieren; separate Schildverrechnung im vollständigen Kampf prüfen.
- [ ] Unveränderten Baseline-Stand mit festem Szenario messen, bevor Optimierungen beurteilt werden. Neue Benchmark-Instrumentierung kann nach identischer Methode auf Baseline und Kandidat laufen.
- [ ] Drei 60-Sekunden-Kandidatenläufe nach Aufwärmen; Framezeiten p50/p95/p99 und CPU/GPU-Messgrenzen dokumentieren; Aufwand nur anhand vergleichbarer Daten bewerten.
- [x] Gesamte Pax-Suite, CTest, Python-Tests und Shaderprüfung ausführen; neue Captures ansehen.
- [ ] Windows Development cook/package in eigenen Ausgabeordner; Build starten, Kamera/System/Gefecht/Skip/Rückkehr prüfen und Bildnachweise sichern.
- [ ] Unabhängigen Code-/Assetreview durchführen, berechtigte Befunde beheben und betroffene Checks erneut ausführen; finalen Status/Restgrenzen dokumentieren.
