# Chromatische Sternenkonsole — Implementation Plan

> **For agentic workers:** Die beaufsichtigten Subagents bearbeiten getrennte Seitenpakete; Root integriert, prüft und startet als einziger Unreal-/Build-Prozesse. Schritte und konkrete Belege in task_plan.md/progress.md fortführen.

**Goal:** Ein gemeinsames buntes Retro-UI mit stabilen Bedienelementen und flüssigen Übergängen für alle vorhandenen Seiten, Modi und Overlays.

**Architecture:** Bestehende Theme-/Slate-Grundbausteine zentral erweitern, ursprüngliche Pixelzeichen hinzufügen und alle Seiten migrieren. Bewegung verändert nur Darstellung, Datenupdates behalten Controls und Besitzregeln. Bestehende Native-/Render-/Pakethelfer um bisher nicht erfasste Seiten ergänzen.

**Tech Stack:** UE5.8.3 C++, UMG, Slate, vorhandene Engine-Schriften, native geometrische Icons, Python/PowerShell-QA.

**Spec:** `Docs/superpowers/specs/2026-11-25-chromatic-retro-ui-design.md`

## Global Constraints

- Projekt C:/PaxAeterna; Ausgaben C:/PaxBuilds; Version0.6.9; bestehende Saves und Protokolle erhalten.
- Gleiche Anatomie in beiden gespeicherten Theme-IDs; vorhandener ReducedMenuMotion-Schalter steuert alle neuen dekorativen Bewegungen.
- Native Controls behalten Mouse/Touch/Keyboard/Gamepad und feste Hitboxen. Keine global volatile Root.
- Source-Freeze aller betroffenen Owner vor Root-Build; keine parallelen Unreal-Prozesse. Sichtbare Tests rechts bzw erlaubte kleine Ein-Display-Ausnahme.

## Task1 — gemeinsame Grundbausteine (Root)

**Files:** `PaxUiTheme.h/.cpp`, `PaxUiStyle.cpp`, `PaxInterfacePaint.h`, `PaxHullPanel.cpp`, `PaxShellActionButton.h/.cpp`; neue `PaxUiGlyph.h/.cpp` und zugehörige native Prüfung.

**Interfaces:** Bestehende Theme-API bleibt. Ergänzungen `FPaxUiTheme::Violet()`, `MotionEnabled()`, `ActionColor(FName)` und statischer ursprünglicher Glyphenkatalog; Verbraucher verwenden vorhandene ApplyButton/Panel/Text/Metric.

- [ ] Tokens, abgestufte Rahmen, Action-Akzente und Pixelzeichen implementieren; alte Stilbibliothek delegieren lassen.
- [ ] Zeitlich begrenzte Hover-/Fokusdarstellung ohne Größen-/Hitboxwechsel und mit ReducedMotion aufbauen.
- [ ] Reale Paint-/Fokus-/Kontrast-/Hit-Geometrie prüfen, keine bloßen Spiegeltests der Farbkonstanten.

## Task2 — Kampagnenflächen und Retention (jump_preview)

**Files:** AppShell/CompactShell, Research, Shipyard, Empire, Outcome, Holo und taktische UI aus dem vollständigen Inventar; getrennte konkrete Ownership vor Mutation bestätigen.

**Interfaces:** Root-Grundthema konsumieren; keine neuen unabhängigen Paletten. UI-Updates müssen alle autoritativen Freigabeabhängigkeiten berücksichtigen.

- [ ] Alle Seiten/Modals/Choices/Meter auf gemeinsame Basis bringen und verfügbare Bildschirmfläche nutzen.
- [ ] Live-Refresh-Controls, Startzielrahmen und semantische Textrollen erhalten; Layout-/Fokusregression bei laufenden Snapshots prüfen.
- [ ] Fokus/Zurück, Themewechsel, offene Dropdowns, Karten-Labelstabilität und kleine Ansichten tatsächlich prüfen.

## Task3 — Survival-Oberfläche und Zustände (salvage_domain)

**Files:** `PaxSectorSurvivalWidget.h/.cpp`, `PaxSectorSurvivalMenuWidget.h/.cpp`, `PaxSurvivalEntry.cpp` und neue native HUD-/Touch-/Retentionfälle.

**Interfaces:** Gemeinsame Themebasis und bestehende LocalCoop-/Controller-Authority. P1/P2-Identität ist von Ressourcenfarben getrennt.

- [ ] Kompaktere Vitals/XP/Waffen und getrennte persönliche Shop-/Buildwerte, fokussierbare feste Aktionen und alle Pause/Lobby/Ergebniszustände migrieren.
- [ ] Layout bei Geometriewechsel, Shopformatierung bei echten Revisionen und coalesced Snapshot-Dirtiness aktualisieren.
- [ ] Touch im Shop/Pause neutralisieren; tatsächliche Shopbesitz-, Ready-, Solo/Couch-/Pause- und Layoutprüfungen erhalten.

## Task4 — technische Eingabe/Kamera und vollständige Nachweismatrix (battle_legibility_test_owner + Root)

**Files:** GameInput-Plattformkonfiguration, bestehender nativer Backendtest und eigener Hardwarebericht; SharedCamera-Tests/kleiner vorgeschlagener Flag-Fix; Präsentations-Capturer/CI-Wrapper.

- [ ] Angeschlossenen Controller über echte Engine-Schnittstelle und tatsächliche Ereignisse prüfen; unattendede/deaktivierte Eingabe nicht als Produktfehler behandeln.
- [ ] Kameratiefentest ausführen, nur bei bestätigter Ursache Flag-Fix anwenden und echte Projektionen erneut prüfen.
- [ ] Fehlende Capture-Zustände Save/Load/LAN/Empire/Outcome/Overlays ergänzen, beide Paletten und Viewports abdecken.

## Task5 — Integration, reale Abnahme und Lieferung (Root)

- [ ] Frischen Build und gezielte Regression ausführen, danach vollständige relevante Suite; alle erwarteten neuen Testnamen überprüfen.
- [ ] Screenshots sämtlicher Inventargruppen tatsächlich ansehen und festgestellte Fehler beheben.
- [ ] Reproduzierbare Performance-/Soak-Messungen, Windows-/Android-Paar, beide Crossplay-Modi, vollständigen Lauf und Archive abschließen.
- [ ] Nach gegenstandsweiser Abschlussprüfung vereinbarte GitHub-Veröffentlichung und APK-Zustellung; offene Hardwaregrenzen ausdrücklich belegen statt übergehen.
