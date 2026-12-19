# Mission 2026-12-19: Forschungsziel-Planer

Bezug: Release 1.0.9, Arbeitsbranch `codex/pax-ui-flight-updates`. Die Änderungen
sind Teil dieses Releases.

## Ziel

Der Spieler setzt ein beliebiges Forschungsziel, auch ein noch nicht erforschtes
oder gesperrtes. Das Spiel erforscht danach selbstständig alle nötigen
Vorarbeiten in geordneter Folge, bis das Ziel erreicht ist. Unerreichbare Ziele
werden klar benannt und nicht stillschweigend ignoriert. Die große Anzeige oben
zeigt das Ziel mit Planfortschritt und bleibt abwählbar.

## Reiner Planer

- `FPaxResearchGoalPlanner` (`Source/PaxSim/FPaxResearchGoalPlanner.h/.cpp`) hängt
  weder von Slate noch von der Kampagne ab. Eingabe sind der Zielkatalog, die
  abgeschlossenen Projekte, das laufende Projekt, Pause, Regelprofil und
  Bauweise; Ausgabe ist `FPaxResearchGoalPlanView`.
- Die transitive Hülle wird deterministisch in Voraussetzungsreihenfolge gebildet
  (Voraussetzungen zuerst, Ziel zuletzt). `FullPath` enthält auch bereits
  erforschte Projekte, `Steps` nur die noch fehlenden. Erforschte Schritte
  werden übersprungen und in `CompletedInClosure` gezählt.
- Läuft ein Projekt, das zur Hülle gehört, steht es in `Steps` vorn und wird
  zuerst zu Ende geforscht; `bActiveInPlan` und `CurrentStepOrdinal` beschreiben
  das nachvollziehbar. Läuft ein anderes Projekt, setzt der Planer
  `bBlockedByOtherProject` und ändert die Reihenfolge nicht. Pause wird über
  `bPaused` gemeldet.
- `EPaxResearchGoalBlocker` unterscheidet unbekanntes Projekt, Regelprofil,
  fremde Bauweise und unerreichbare Voraussetzung. Ein bereits erforschtes Ziel
  liefert `bGoalReached` mit leerer Schrittliste und vollem Abschlusszähler.
- Die Kampagne bindet den Planer über `FPaxCampaign::PlanResearchGoal` an.
  `GetResearchGoalPath` liefert `Plan.Steps`. `GetResearchGoalQueuePlan` nutzt denselben
  Planer je Warteschlangenziel, sodass Vorschau, Banner und Ausführung dieselbe
  Reihenfolge verwenden; die frühere zweite Pfadberechnung ist entfernt.
  `CanResearchGoal` lehnt unerreichbare Voraussetzungspfade mit der bestehenden
  Meldung „Das Forschungsziel ist mit den vorhandenen Voraussetzungen nicht
  erreichbar.“ ab.

## Oberfläche und Ablauf

- Forschungsansicht: Bei gesetztem Ziel nennt die Zusammenfassung
  `Forschungsziel: <Name> · Schritt k/N · M Schritte offen`. Ist das gewählte
  Projekt nicht erreichbar, erscheint die Zeile `ResearchGoalUnreachable` in
  Korallfarbe mit dem konkreten Grund; die Zielschaltfläche bleibt deaktiviert
  und erklärt den Grund im Tooltip. Ein gesetztes Ziel zeigt weiterhin
  „Forschungsziel entfernen“.
- Schnellzugriff: Jede Trefferzeile für Forschung bietet im erweiterten
  Regelprofil eine zweite Aktion `QuickJumpGoal`. Sie setzt ein Ziel, entfernt
  das Kopfziel, entfernt ein Warteschlangenziel oder fügt ein Ziel zur
  Warteschlange hinzu und nutzt dieselbe `ResearchControl`-Befehlswahl wie die
  Forschungsansicht. Eine Ablehnung schließt das Fenster nicht, sondern zeigt
  den Grund in `QuickJumpFeedback`. Erfolg schließt das Fenster und bestätigt
  die Aktion in der Statuszeile.
- Große Anzeige oben: Bei gesetztem Ziel ergänzt die Metazeile
  `Schritt k/N`; läuft ein anderes Projekt, folgt `wartet auf <Projekt>`. Die
  bisherige Anzeige mit Prozentwert, ETA, `Weg: noch N Schritte`, Fortschritts-
  balken, Farbpuls, reduzierter Bewegung und Abschluss-/Abbruchmeldung bleibt
  unverändert erhalten. Das Ziel bleibt über die Forschungsansicht und den
  Schnellzugriff abwählbar.
- Die automatische Kette arbeitet weiterhin in `AdvanceExpandedResearch` über
  die bestehende Command-Schicht. Ein gesetztes Ziel ersetzt ein anderes
  laufendes Projekt wie bisher; Pause und das laufende geplante Projekt werden
  im Planer und in der Anzeige erklärt. Nach Erreichen des Ziels werden Ziel,
  Warteschlange und aktives Projekt sauber geleert. Es gibt keinen neuen Befehl
  und kein neues Save-Format; die bestehenden 28 Befehlswerte und Save-Format
  17/18 bleiben gleich.

## Übersetzungen

Das Projekt führt genau zwei Sprachen: Deutsch (Index 0) und Englisch (Index 1,
`FPaxLocalization::LanguageLabel`). Es gibt keine dritte Sprache. Alle neuen
Vorlagen (`Schritt %d/%d`, `wartet auf %s`, `Forschungsziel gesetzt: %s`,
`Aus Warteschlange entfernt: %s`, `Zur Warteschlange hinzugefügt: %s`, die
Zusammenfassung mit Schritt und die Ablehnungsgründe) sind in `PaxUiTheme.cpp`
auf Deutsch und Englisch hinterlegt. Die bestehenden Vorlagen bleiben erhalten.

## Nachweis

- Editor-Build `Resume-20261216/Build-Editor.ps1 -Report ResearchGoalPlanner9`:
  `Result: Succeeded`.
- Neue Tests in `PaxResearchGoalPlannerTests.cpp`:
  - `Pax.Campaign.Sim.ResearchGoalPlannerOrder` prüft transitive Reihenfolge,
    Determinismus, Überspringen erforschter Schritte, laufendes geplantes
    Projekt (auch mit anderer unabhängiger Lücke zuerst), laufendes fremdes
    Projekt, Pause, Zielende mit vollem Abschlusszähler, fehlende und fremde
    Voraussetzungen, fremde Bauweise, Regelprofil und unbekanntes Projekt.
  - `Pax.Campaign.Sim.ResearchGoalPlannerCampaignChain` nutzt die echte
    Kampagne mit `ind_bergbau_3`: manuelles Erforschen des ersten Schritts,
    fremdes laufendes Projekt als Blocker, Setzen über `ResearchControl`,
    Pause mit unverändertem Forschungsfortschritt, Fortsetzen und vollständige
    automatische Kette auf der echten Simulationsuhr bis zum sauberen Ende.
  - `Pax.Campaign.Sim.ResearchGoalPlannerRunningStep` startet eine geplante
    Voraussetzung vor dem Ziel, setzt dann das Ziel, prüft Erhalt von Arbeit
    und laufendem Projekt und den automatischen Start des nächsten Schritts.
  - `Pax.Campaign.UI.ResearchGoalPlannerFlow` nutzt echte Widgets und Aktionen:
    Setzen in der Forschung, Banner mit `Ziel:` und `Schritt k/N`, Abschluss des
    ersten Schritts mit automatischem Start und Fortschritt `k+1/N`, Entfernen
    über die Forschung, direktes Setzen und Entfernen über den Schnellzugriff
    sowie Hinzufügen zur und Entfernen aus der Warteschlange über den
    Schnellzugriff, sichtbare Begründung und deaktivierte Aktion bei fremder
    Bauweise, `QuickJumpFeedback` bei bereits erforschtem Projekt.
  - `Pax.Campaign.UI.ResearchGoalPlannerEnglish` prüft die englischen Vorlagen
    für Schritt, Warten, Statusmeldungen, die englische Forschungsziel-
    Zusammenfassung, Banner-Metazeile, unerreichbaren Grund und
    `QuickJumpFeedback`.
- Regression `ResearchGoalPlanner-Tests4` (10 Tests, 0 Fehler) umfasst alle
  fünf neuen Planer-Tests sowie `ResearchGoalQueue`,
  `ResearchGoalQueueSaveResume`, `ResearchGoalStartFlow`,
  `ResearchGoalAndBanner` und `ExpandedResearchFlow`.
- Abschlussregression `ResearchGoalPlanner-FinalRegression` (77 Tests,
  0 Fehler) umfasst die Planer- und Flow-Tests, alle ResearchGoal- und
  Schnellzugriff-Tests, Lokalisierung, Startschutz, Auto-Erkundung,
  Lagebericht/Chronik, Bedrohungsmusik, Abschlussbilanz, Update-Vertragstests
  und `ScopeReport`.
- Frühere Regression `ResearchGoalPlanner-Regression1` (25 Tests, 0 Fehler):
  `ResearchGoalAndBanner`, `ResearchGoalBannerLayout`,
  `ResearchGoalOutcomeFeedback`, `ResearchGoalPreviewRecommendations`,
  `ResearchGoalQueue`, `ResearchGoalQueueSaveResume`, `ResearchGoalSaveResume`,
  `ResearchGoalStartFlow`, `QuickJumpSearch`, `QuickJumpFlow`,
  `QuickJumpLegacyCampaign`, `ResearchBannerProgress`,
  `DynamicEnglishLocalization`, `ResearchVisibleLayout`, `StartupFrameCatchUp`,
  `CompactChrome`, `CommandFlow`, `FooterFeedback`, `InstrumentLayout`,
  `ResourceHeader`, `ShipyardPreviewLayout` und `ScopeReport`.
- Beispielhafte Banner-Metazeile im Flow-Test:
  `Forschung · 0 % · noch ca. 7:55 · Ziel: Asteroidenbergbau · Schritt 2/6 · Weg: noch 5 Schritte`.
- `diff -qr Development/Source Project/Source` ist leer.

## Nicht geprüft

- Die tatsächliche Darstellung der neuen Zeile `ResearchGoalUnreachable`, der
  Schnellzugriff-Zielschaltfläche, von `QuickJumpFeedback` und der erweiterten
  Banner-Metazeile wurde nicht in einem laufenden Fenster betrachtet; die Tests
  prüfen Widgetbaum, Texte, Sichtbarkeit und echte Aktionspfade, keine Pixel.
- Maus-, Touch- und Gamepad-Bedienung der neuen Schaltflächen wurde nicht auf
  Gerät getestet.
- Akustik wurde nicht gehört; es wurden keine neuen Audiodateien erzeugt und
  `ELEVENLABS_API_KEY` ist nicht gesetzt.
