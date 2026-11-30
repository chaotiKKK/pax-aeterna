# Compact UI and Physical World Implementation Plan

**Goal:** Den ausdrücklich beauftragten UI-Neuentwurf samt physikalischen Systemdaten implementieren, real testen und als geprüftes Windows-Paket ausliefern.

**Architecture:** Portable versionierte Physik im PaxSim-Modul; eine gemeinsame invertierbare Weltprojektion; kompakte native UMG-Oberfläche und separate Frontend-Präsentation mit persistenter Konfiguration. Legacy-Simulation und historische Messszenarien behalten ihren Vertrag.

**Tech Stack:** Unreal5.8 C++, UMG/Slate, portable C++20, Python, PowerShell, vorhandene eigene Blender-Assets.

**Spec:** F:/PaxAeterna/Docs/superpowers/specs/2026-11-17-compact-ui-physical-world.md

## Global Constraints

- Exakter Studioname: SeBBos chaotiKKK Game Studio; ProjectVersion0.4.0.
- Keine fremden Prozesse, keine sichtbaren Anwendungen außerhalb des rechten Monitors.
- Root startet und prüft alle Engineprozesse nach Prozess-/Platzgate.
- Legacy Format3/Rules1 und existierende Benchmarks unverändert interpretierbar.
- Kein Commit/Push; vorhandene Nutzerarbeit erhalten.

## Aufgaben und Zuständigkeit

- [ ] Domainagent: FPaxCampaign.h/.cpp/Codec und neues reines Physikmodul. Zuerst aussagekräftige Tests für Kreisbahn, Exzentrizität, Periodenverhältnisse, HZ, deterministische4–8Planeten, ausgeglichene Starts, alteFixtures und Format4-Grenzen. Root kompiliert und führt sie aus. Dann begrenzte Keplerauswertung, Generator und Validierung implementieren.
- [ ] Weltagent: PaxSystemProjection, Map/SystemDetail/HoloTable/Navigation/Visuals, OrbitCamera und Orders. Zuerst Projektionsroundtrip/Kamerakontext/Objektisolation testen. Danach alle Verbraucher mit derselben Datenprojektion verbinden und beide Ansichten samt invertierten Befehlen integrieren.
- [ ] UIagent: AppShell, Theme, HoloSystemWidget, Research, Shipyard, Astrolabe. Zuerst echte1920/1280-Geometrie, Intro-Skip und State-Erhalt testen. Danach kompakte Shell, beide Themes, Textmenü/Intro, Optionsauswahl und präzise UI-Hitregionen implementieren.
- [ ] Root: PaxGameUserSettings, PaxTitleSceneActor, Konfigurationsmetadaten und Controller-Lifecycle. Tests für persistente begrenzte Optionen, aktive/inaktive Präsentationsuhr, tatsächlich verschiedene Planet-/Wolkenbewegung und Titelszene ohne Kampagnentick. Erst Stub-RED, dann reale eigeneMeshes/Materialien/Kamera/Licht integrieren.
- [ ] Root: FleetHotkeys-Altleaf in FleetHotkeys.Bindings umbenennen, damit native Automation alte und neue Eingabefälle tatsächlich ausführt. Neue UI-Weltklicks und Title-Ring-Sichtbarkeit testen.
- [ ] Integration: vollständiger Editorbuild/nativePax, MSVCCTest/Python, reale Rendercaptures und sichtbare Bedienung rechts. Fehler ursächlich korrigieren, keine Sollwerte bloß zum Bestehen ändern.
- [ ] Release: Originalkatalogdrift prüfen, neuen Quellseal erzeugen, frischen Shippingcook erstellen. Tatsächliche Assets, isolierte UI-/Save-/Load-Flows, erweitertes LAN und drei kontrollierte Performancewiederholungen im neuen Paket prüfen. Vorherige Paketnachweise klar historisch halten.
- [ ] Auslieferung: Windows-Verzeichnis mit Anleitung/Starter, Manifest und einzeln streamgeprüftemZIP samt SHA256 erstellen; Bericht mit tatsächlichen Grenzen und verifizierten Pfaden aktualisieren.

## Gemeinsame Schnittstellen

UI konsumiert UPaxGameUserSettings::GetPaxSettings(), Get/SetInterfaceTheme(int32), Get/SetReducedMenuMotion(bool), Get/SetPhysicalScaleView(bool); UI ruft SaveSettings nach Benutzeränderung. Controller konsumiert Shell::IsFrontEndPresentationActive(), IsStudioIntroActive(), IsPointerOverControls(DesktopPosition). Titelszene SetPresentationActive(active,reducedMotion) steuert Sichtbarkeit/Animation. Domain-/Projektionsagenten veröffentlichen ihre exakten C++-Signaturen vor Verbraucheränderungen direkt aneinander und anRoot.
