# Mission 2026-12-19: Schnellzugriff und Forschungsanzeige 2.0

Bezug: Release 1.0.9, Arbeitsbranch `codex/pax-ui-flight-updates`. Die Änderungen sind Teil dieses Releases; der Forschungsziel-Planer erweitert Schnellzugriff und Anzeige um direkte Zielaktionen, `Schritt k/N` und `wartet auf <Projekt>` (siehe `2026-12-19-forschungsziel-planer.md`).

## Ziel

Das Spiel soll sich schneller und hochwertiger anfühlen, ohne Simulation, Spielstände oder Netzwerkprotokoll zu verändern. Umgesetzt sind zwei sichtbare Verbesserungen, die auf vorhandenen Systemen aufsetzen.

## Schnellzugriff

- Die Fußzeile hat rechts eine Schaltfläche „Suchen“ (`QuickJumpOpen`, 74 px breit). Sie und die Tastenkombination **Strg+K** öffnen ein modales Suchfeld über der laufenden Ansicht. Die Schaltfläche ist nur in Kampagnen-Arbeitsbereichen sichtbar (nicht auf Titelseite, Neues Spiel, Speichern, Laden, Optionen oder in der Abschlussbilanz); `OpenQuickJump` prüft denselben Bereich zusätzlich selbst.
- Das reine, lesende Modell `PaxQuickJump` (`PaxQuickJump.h/.cpp`) durchsucht:
  - alle Arbeitsbereiche (Galaxiekarte, Forschung, Schiffswerft, Flotten, Reich sowie Speichern, Laden, Optionen, Hauptmenü),
  - eigene Kolonien und eigene Schiffe,
  - bekannte Systeme,
  - alle Forschungsprojekte des Katalogs, der die Kampagne regelt (erweitertes oder ursprüngliches Regelprofil), einschließlich gesperrter Ziele. Während ein Projekt läuft, gelten andere erreichbare Projekte weiter als verfügbar; nur wirklich fehlende Voraussetzungen oder fremde Bauweisen heißen gesperrt.
- Die Suche faltet Groß-/Kleinschreibung, Umlaute und doppelte Leerzeichen (`Trägheit` wird zu `tragheit`), prüft Schlüsselwörter auf Deutsch und Englisch und sortiert deterministisch nach exakter Übereinstimmung, Präfix, Teilstring, Titeltreffern und Kürze. Die sichtbare Liste zeigt höchstens sechs Treffer.
- Ohne Eingabe erscheinen die fünf Hauptbereiche und die erste eigene Kolonie; die erste Zeile führt mit Enter zur Galaxiekarte. Mit Eingabe erscheinen auch Systeme und Forschungsziele.
- Enter öffnet den ersten Treffer, Esc oder „Schließen“ schließt das Fenster, ein Klick auf eine Zeile springt direkt:
  - Bereich: bestehender `ShowScreen`-Wechsel (Galaxiekarte zusätzlich mit `ShowGalaxyOverview`),
  - Kolonie: `ShowPlanet`,
  - Schiff: Galaxiekarte mit `SetSelectedShipContext`,
  - System: `SelectSystem`, Galaxiekarte und `OnSystemFocusRequested` wie im Gefechtsbericht,
  - Forschung: Forschungsansicht mit `SelectResearch`.
- Die Oberfläche nutzt die vorhandenen Modal-Bausteine (`ModalHost`, `ModalFrame`, `OpenModal`/`CloseModal`) und die vorhandenen Klick-/Bestätigungstöne. Die Trefferliste liegt in einem scrollbaren Bereich mit begrenzter Höhe, damit Eingabe, Treffer und Schließen-Knopf auch auf kleinen Ansichten erreichbar bleiben. Die Trefferzeilen sind normale `UPaxShellActionButton` mit zwei Zeilen (Titel und Art · Detail); das Suchfeld erhält beim Öffnen den Fokus, sodass die vorhandene Gamepad-Texteingabe es erfassen kann. Vor dem Sprung werden Kolonie, Schiff, System und Forschung gegen den aktuellen Zustand geprüft.

## Forschungsanzeige 2.0

- Unter der Metazeile der großen Anzeige oben mittig sitzt ein echter `UProgressBar` (`CurrentResearchProgress`, 320×7 px, `HitTestInvisible`). Er zeigt den exakten Anteil der bezahlten Forschungsarbeit statt des gerundeten Prozentwerts; im Leerlauf und nach Abschluss ist er ausgeblendet.
- Bei laufender Forschung nennt die Metazeile zusätzlich die Restzeit aus `GetResearchEtaTicks` als `noch ca. M:SS`. Bei Pause liefert die Simulation keine ETA; der Balken wechselt dann auf die Sekundärfarbe.
- Ist ein Forschungsziel gesetzt und läuft der erweiterte Katalog, zeigt die Metazeile die noch fehlenden Schritte aus `GetResearchGoalPath` (`Weg: noch N Schritte` bzw. `Weg: noch 1 Schritt`). Die Zahl sinkt mit jedem abgeschlossenen Voraussetzungsschritt.
- Wechselt das aktive Projekt oder endet ein Ziel, startet ein kurzer, geeaster Farbpuls des Titels (`PaxUiMotion::ResearchBannerPulse`, 0,5 s, Elfenbein → Ruhefarbe). Der Puls ändert nur die Farbe, nie Skalierung oder Layout; bei reduzierter Bewegung bleibt er aus. Der Ruhezustand wird über `NativeTick` wiederhergestellt. Beim Binden einer neuen oder geladenen Kampagne werden Puls, Schlüssel und Schnellzugriff-Zustand zurückgesetzt.
- Seit dem Forschungsziel-Planer nennt die Anzeige zusätzlich `Schritt k/N` und bei einem anderen laufenden Projekt `wartet auf <Projekt>`; die Beispiele unten zeigen den Stand der ersten Banner-Mission.
- Alle Texte sind als Vorlagen in `PaxUiTheme.cpp` auch auf Englisch hinterlegt. Es gibt keine neuen Audiodateien.

## Nachweis

- Editor-Build `Resume-20261216/Build-Editor.ps1 -Report QuickJumpBanner5`: `Result: Succeeded`.
- Lauf `QuickJumpBanner-Regression3` (22 Tests, 0 Fehler):
  - `Pax.Campaign.UI.QuickJumpSearch` – Faltung von Umlauten, deterministische Vorschläge, Forschungsprojekt mit Umlaut (`Trägheitsfusion`), gesperrtes Ziel, Bereichs-, Kolonie-, Schiffs- und Systemsuche, Ergebnislimit, leere Treffermenge sowie laufendes Projekt („läuft“) und anderes erreichbares Projekt („verfügbar“ statt „gesperrt“).
  - `Pax.Campaign.UI.QuickJumpFlow` – Fußzeilenknopf, Ausblenden und Sperren auf der Titelseite, leere Suche (6 Treffer), leere Treffermenge ohne Navigation, Enter auf Forschungsziel, Klick auf Kolonie, Schiff, System und Bereich, Schließen-Knopf, Modalzustand.
  - `Pax.Campaign.UI.QuickJumpLegacyCampaign` – ursprüngliches Regelprofil durchsucht nur den alten Katalog, findet kein erweitertes Projekt und springt über den Treffer in die Forschungsansicht.
  - `Pax.Campaign.UI.ResearchBannerProgress` – Leerlauf ausgeblendet, Balkenanteil gleich bezahlter Arbeit, ETA, Rückgang der Wegschritte inklusive Singular, Abschlussanzeige, Pulsmathematik und Rückkehr zur Ruhefarbe, reduzierte Bewegung.
  - Regression: `ResearchGoalAndBanner`, `ResearchGoalBannerLayout`, `ResearchGoalOutcomeFeedback`, `ResearchGoalPreviewRecommendations`, `ResearchVisibleLayout`, `DynamicEnglishLocalization`, `FooterFeedback`, `ResourceHeader`, `CompactChrome`, `CommandFlow`, `StartupFrameCatchUp`, `ScopeReport`.
- `ResearchGoalAndBanner` zeigt in der Metazeile während der Kette z. B.:
  `Forschung · 0 % · noch ca. 7:54 · Ziel: Asteroidenbergbau · Weg: noch 5 Schritte`.

## Nicht geprüft

- Die tatsächliche Darstellung des Schnellzugriffs, des Fußzeilenknopfs, der neuen Fortschrittsleiste und des Farbpulses wurde nicht in einem laufenden Fenster betrachtet; die Tests prüfen Widgetbaum, Sichtbarkeit, Werte und Farben, aber keine Pixel.
- Maus-, Touch- und Gamepad-Bedienung des neuen Modals wurden nicht auf Gerät getestet; die Tastenkombination Strg+K sowie die Scroll- und Fokusnavigation wurden nicht simuliert. Der Öffnen-Knopf, der Schließen-Knopf und die Ergebnisaktionen wurden über die echten Aktionspfade geprüft.
- Akustik wurde nicht gehört; es wurden keine neuen Audiodateien erzeugt und kein ElevenLabs-Lauf durchgeführt (`ELEVENLABS_API_KEY` nicht gesetzt).
- Kein neuer Spielstand, kein neuer Befehl, keine Netzwerkänderung; bestehende Spielstände bleiben unberührt.
