# Gefechte und Bedienung: Implementation Plan

> Für die Ausführung: Subagents bearbeiten die unten ausdrücklich getrennten Dateien. Root integriert, überprüft und startet sämtliche nativen Engine-/Build-/Paketprozesse. Die bereits vom Benutzer gewünschte Subagent-Ausführung wird beibehalten.

**Goal:** Die genehmigten Teile „2 & 3“ als tatsächlich spielbaren, getesteten Combat-/UI-Ausbau liefern.

**Architecture:** PaxSim zeichnet echte begrenzte Schuss- und Abschlussdaten auf. Renderer, Audio und UMG lesen dieselben Daten; alle Spielbefehle bleiben autoritativ. Gemeinsames ID-Routing verbindet Forschungsfreischaltung, Ereignis und nächste Aktion.

**Tech Stack:** UE 5.8.3 C++/UMG, bestehende PaxSim-C++-Domain, CMake-Portabilitätstests, Unreal Automation, vorhandene lokale Modelle/Audio.

**Spec:** `Docs/superpowers/specs/2026-11-17-gefechte-bedienung-design.md`.

## Global Constraints

- Freigabe: ausschließlich Gefechte/Schiffsgefühl und Bedienung/Rückmeldung. Keine KI-, Wirtschafts-, Forschungsbalance-, Discovery- oder Campaign-Outcome-Änderung.
- Legacy-1–4-Fixtures bleiben mit Feedbackversion 0 byte-/hashstabil. Neue Feedbackversion 1 benutzt Format 5, unveränderte Simulationsregeln und PhysicalWorld-Hash.
- Höchstens 512 Shotrecords, 16 Berichte, 4.096 Teilnehmerdetails und 200 sichtbare Effekte. 2-MiB-Savegrenze bleibt bestehen.
- Keine kostenpflichtigen Assetjobs, kein öffentlicher Upload, keine fremden Prozesse stoppen, keine persönlichen Saves überschreiben. Sichtbare Tests ausschließlich rechts.
- 0.4.0-Release und seine Nachweise unverändert lassen. Keine automatischen Commits oder Pushes; der gemeinsame Checkout enthält umfangreiche autorisierte Änderungen.
- Vor jedem Unreal-Prozess Guard/Ownership und C-/F-Headroom prüfen. Änderungen vor nativen Builds kurz gemeinsam einfrieren; nur Root startet Engine/Build/Paket.

## Task 1: Echter Datenvertrag und RED-Prüfungen (code_audit)

**Files:** `Source/PaxSim/FPaxCampaign.h`, neue `FPaxCampaignCombatFeedback.cpp`, `Tools/cmake/PaxCampaignTest/CombatFeedbackTests.cpp`, nötige CMake-Quellenliste.

**Interfaces:** `FPaxCampaignShotRecord`, `FPaxCampaignBattleReport`, `GetCombatShotJournal() const`, `GetLastCombatShotSequence()`, `GetBattleReport(int32_t)`, `GetBattleReports() const`; neues `FPaxCampaignSetup::CombatFeedbackVersion` mit Default 0. Konkrete Feldnamen an Root und UI-Owner senden, bevor diese konsumieren.

- [ ] Reale Tests zuerst anlegen: zwei Waffen/Salven, Treffer/Fehlschuss/Abfangen, gedeckelter Schaden, Schuss ohne verfügbare Munition, unveränderte Gameplay-Ergebnisse bei Feedback an/aus.
- [ ] Nur erforderliche Contract-/leere Abfrageschnittstellen hinzufügen und Root den begrenzten CMake-RED-Lauf nennen. Nicht aus einem Compilerfehler einen beobachteten Verhaltensfehler machen.
- [ ] Root prüft den erwarteten tatsächlichen RED-Befund und friert den Dateibesitz für den Lauf ein.

Beispiel für die unabhängig herzuleitende Verhaltensprüfung:

```cpp
// Fixture enthält zwei wirklich feuernde Module; ein drittes ist außer Reichweite.
// Die literal erwarteten Slot-/Salvenzahlen stammen aus dieser Fixture.
Require(ShotsFor(SourceId, FirstSlot).size() == 2);
Require(ShotsFor(SourceId, OutOfRangeSlot).empty());
Require(ActualHullDamage <= StartingTargetHull);
```

## Task 2: Telemetrie, Berichte, Codec und GREEN (code_audit)

**Files:** Domainheader/-helper, `FPaxCampaignAdvancedCombat.cpp`, `FPaxCampaignCombat.cpp`, `FPaxCampaignAbilities.cpp`, `FPaxCampaign.cpp`, `FPaxCampaignCodec.cpp`; portable Tests. Root besitzt nötige äußere Save-Envelope-Anpassung.

**Consumes:** tatsächliches `ResolveHit`, bestehende Battle-/Ship-/Eventdaten.
**Produces:** festes Ringjournal, vollständige Seitenaggregate und unveränderliche Abschlussberichte; Format-5-Roundtrip; echte Event-PlanetId/JobId.

- [ ] Daten unmittelbar im vorhandenen FireAt/ResolveHit erfassen, ohne zusätzlichen Roll und ohne Änderung der Kampfregeln.
- [ ] Einen gemeinsamen Abschlusshelfer an alle bestehenden Abschlusswege anbinden; nicht zuordenbaren Dauerwirkungsschaden separat kennzeichnen.
- [ ] Event-PlanetId/JobId optional ergänzen und bei tatsächlichem Bauabschluss setzen; alte EntityId-Semantik erhalten.
- [ ] Format 5 streng und begrenzt schreiben/lesen; Feedbackversion 0 erhält alte Serialisierung. Validator prüft IDs, Sequenzen, Grenzen und Summen.
- [ ] Zusätzliche reale Tests: Ringverdrängung bei exakten Aggregaten, Report nach Reparatur/Umrüstung unverändert, Rückzug/diplomatisches Ende/gegenseitige Vernichtung, geteilte Tickblöcke deterministisch, korrupter Datensatz atomar abgelehnt, Fortsetzung nach Save/Load.
- [ ] Root führt portable GREEN- und Legacy-Fixture-Läufe aus. Danach unabhängiger Review durch final_review.

## Task 3: UI-RED, Freischaltungswege und Ereigniskarten (holo_world)

**Files:** `PaxAppShellWidget.h/.cpp`, `PaxCompactShell.cpp`, `PaxResearchScreen.cpp`, `PaxShipyardScreen.cpp`, `PaxCampaignSubsystem.h/.cpp`; gezielte neue UI-Testdateien in `Source/PaxTests`. Keine Änderungen an Domain, Renderer, Kamera oder Audio.

**Interfaces:** Privates gemeinsames `NavigateUnlock(Kind, DefinitionId)` hält ID, Scope, Angebotsseite und Hervorhebung. Domainreport/-journal werden ausschließlich gelesen. `Setup.CombatFeedbackVersion=1` nur für neue normale UI-Partien setzen.

- [ ] Native Tests zuerst: bestehender Entwurf bleibt nach Forschungs-Rumpflink erhalten; konkretes Orbitalgebäude landet am eigenen Planeten im Orbitfilter; Modulnavigation verändert keinen Entwurf.
- [ ] Root baut und beobachtet den UI-RED-Lauf nach gemeinsamen Sourcefreeze.
- [ ] Gemeinsames ID-Routing implementieren; explizite Übernahme prüft einen Kandidaten und erhält den bisherigen Entwurf bei Fehler.
- [ ] Flache Ereignisleiste unter Header einbauen: 3 Karten bei Full HD, 2 plus weitere bei 1280. Generation/Sequenz deduplizieren; bei Ersatz/Laden neu primen, keine fremden Forschungserfolge anzeigen.
- [ ] Echte Event-PlanetId bei Bauabschluss verwenden; bei Legacyereignis ohne Ort ausdrücklich Systemkontext anbieten.
- [ ] Native Tests durch tatsächliche Abschlüsse ergänzen: Karte führt zur richtigen Objekt-ID, Refresh verdoppelt nicht, Kampagnenersatz räumt auf, GC erhält Text/Row-Lebensdauer. Keine reinen Quelltext-/Labelspiegeltests.

## Task 4: Entwurfsvergleich, Aufträge und Gefechtsbilanz (holo_world)

**Files:** dieselben UI-Dateien; ggf. neue fokussierte `PaxCombatFeedbackScreen.cpp` als Shell-Methodenimplementierung. Domain liefert ein benanntes nominales Waffenprofil; bestehende GetDesign*-APIs liefern die übrigen Werte.

- [ ] Ausgangsentwurf getrennt halten; konkrete Werte und Deltas für Schutz, Bewegung, Energie, Slots, Masse, Kosten und Unterhalt darstellen.
- [ ] Waffenprofil als nominale Salven-/Reichweiten-/Zyklusinformation benennen; keine endgültigen DPS oder Siegchancen erfinden.
- [ ] Ausgewählte Flotten zeigen einen dauerhaft aus der Domain abgeleiteten Auftrag mit echtem Ziel/Status und aktiver Taktik. Aktionsbuttons verwenden bestehende Campaign-Commands.
- [ ] Reportansicht auf bestehender Battle-Arbeitsfläche: tatsächliche Verluste/Überlebende/Schaden und erlaubte Folgeaktionen. Abgeschlossenes Gefecht setzt die Live-Kamera nicht erneut aktiv.
- [ ] Reale Tests für Änderung/Fehler/Navigation/Reportbindung und beide Stil-/Auflösungsvarianten ausführen lassen; Review durch final_review.

## Task 5: Renderer, Handgefühl und Audio (Root)

**Files:** `PaxCampaignVisualsActor.h/.cpp`, `PaxCampaignVisualMarkers.cpp`, `PaxCampaignBattleCamera.cpp`, `PaxGameAudioSubsystem.h/.cpp`, gezielte native Visual-/Audiotests. Nötige Save-Envelope-/Capture-/Versionsanpassungen separat und eng.

- [ ] Native Verhaltensprüfungen zuerst: nur tatsächliche neue Shotsequenz spielt ab; außerhalb Reichweite/ohne Munition kein erfundener Schuss; Reset/Load spielt Journal nicht erneut ab; Pausen halten Effekte an; 200er-Budget bleibt eingehalten.
- [ ] Nach tatsächlichem RED Cooldown-Heuristik durch Shotcursor ersetzen. Familien über Katalogdefinition auf vorbereitete Strahl-/Projektil-/Plasma-/Treffer-/Explosionsdarstellungen abbilden; vorhandene slotgenaue Mündungen verwenden.
- [ ] Feedbackversion 0 behält den bisherigen visuellen Fallback; dafür eine echte Legacy-Gefechtsvisualprüfung ergänzen. Version 1 verarbeitet Cursorlücken ohne erfundene Schüsse, Replay oder unbeschränktes Aufholen; ausgelassene LAN-Snapshots gezielt prüfen.
- [ ] Vorbereitung und Wiederverwendung der Effektplätze; normale Frames erzeugen keine Komponenten. Visuelle Bewegung bleibt auf dem wirklichen Weg, Kamera bleibt frei steuerbar.
- [ ] Begrenzte Schuss-/Treffercues aus den bereits kanonischen Sounds ergänzen, Effektebus und vorhandene Gain-/Debounce-/Voice-Regeln beachten. Bei gleicher Sequenz keine Wiederholung.
- [ ] Native GREEN-/Lifecycle-/Hotpath-Prüfung und unabhängigen Rendererreview durchführen.

## Task 6: Gemeinsame Abnahme und neue Windows-Lieferung (Root)

- [ ] Reviews abarbeiten; Änderungen außerhalb des freigegebenen Scopes ausschließen und Source/Content neu versiegeln. Forschungsquellendrift erneut nur lesend prüfen.
- [ ] Frischen Editor/UHT/Compile inklusive neuer Dateien nachweisen; ganze relevante native Suite und portable/Python-Checks ausführen.
- [ ] Neues Shipping-Paket erstellen; gekochter Assetaudit, UI-Soak, realer Audioprobe/Negativfall und Save-/LAN-Fortsetzung mit Feedbackversion 1.
- [ ] Neue Bilder in beiden Stilen und Größen sowie drei Läufe je kontrolliertem Performance-Szenario erzeugen und tatsächlich prüfen. Echte Gefechtsszene muss Waffen-/Trefferunterschiede und Bericht zeigen.
- [ ] Sichtbarer Spieltest ausschließlich rechts, nur ohne Konflikt mit der Benutzerpartie; Ergebnis und Grenzen ehrlich dokumentieren.
- [ ] Neue Abnahme, Anleitung, Manifest, ZIP-SHA und unabhängigen vollständigen ZIP-/frischen Entpackvergleich erstellen. Die 0.4.0-Lieferung bleibt unverändert.

## Next Step

Domain-Owner legt die konkreten Contracttypen und RED-Tests vor; UI-Owner legt zunächst ausschließlich seine reproduzierenden RED-Tests an. Root startet den ersten begrenzten Testlauf nach Sourcefreeze.
