# Rang 1: Ereignisse mit Entscheidungen

Datum: 2026-12-22. Profil `DecisionEventsVersion = 1` (nur erweiterter Katalog), Speicherformat 21.
Neues Spiel über `BuildShell` und der Matrixlauf aktivieren das Profil; alte Spielstände und
Test-Setups mit `0` behalten ihre bisherigen Formate und Regeln.

## Was neu ist

- **12 deterministische Ereignisse** in `FPaxCampaignEvents.cpp` (IDs 1..12) mit 2–3 Antworten
  (33 Optionen insgesamt). Titel, Erzähltext, Antwortlabel, Hinweis und Wirkung sind feste Daten.
- **Fester Zeitplan aus dem Seed:** erstes Ereignis `300 + Mix64(Seed ^ 0x4456454e5453) % 200`, Abstand danach
  `1200 + Mix64(Seed ^ (0x9e3779b97f4a7c15 * (EventId+1))) % 800` Ticks. Es ist immer höchstens ein Ereignis offen;
  nach einer Antwort sperrt eine 20-Tick-Sperre das nächste Ereignis; höchstens 12 Ereignisse.
  `ValidateDecisionEvents` prüft den gesamten Zeitplan exakt: Beginn, jeden Folgezeitpunkt
  `max(Erscheinen + Abstand, Antwort + 20)` und den nächsten Cursor.
- **Eine Wirkungsberechnung für Vorschau und Anwendung:** `FPaxCampaign::BuildDecisionPlan` rechnet
  den vollständigen Plan einmal aus: `Effect` (Bestände, Beziehung, Bevölkerung, Unruhe,
  Hüllenreparatur, Baufortschritt mit allen Grenzen), `HomePlanetId`, `bRelationUpdate` mit
  `RelationValueAfter` sowie die konkreten Listen `Repairs {ShipId, Amount}` und
  `JobSteps {JobId, Ticks}`. Die Vorschau liefert nur `BuildDecisionPlan(...).Effect`; `DoDecisionEvent`
  wendet denselben Plan an und läuft nicht mehr über Schiffe, Aufträge oder die Beziehung. Damit sind
  auch fehlende Beziehung (Startwert 20 + Wirkung), fehlende eigene Schiffe (Reparatur 0, kein No-op-Fehler)
  und ein voller Auftragsbestand (Auftrag bleibt bei 1 Tick, Fortschritt 0) in Vorschau und Anwendung
  identisch. Jede Antwort wirkt genau einmal (zweite Antwort wird abgewiesen, Zustand unverändert).
- **Kommando:** `EPaxCampaignCommandKind::DecisionEvent` (Wert 28; Payload `DefinitionId = EventId`,
  `Revision = OptionId`). `CanCommand` prüft Profil, offenes Ereignis, Event-ID, gültige Option je Ereignis
  (1..3), Eigentum und Partieende. Das Netzwerk prüft die Nutzlast in `IsWellFormed`.
- **Ereignisse:** neue Kinds `DecisionEventOpened` und `DecisionEventResolved` am Ende von
  `EPaxCampaignEventKind`; die bestehende Autopause-Maske bleibt bis `JumpDetected` unverändert.
- **Speicherformat 21:** `DecisionEvents` und `NextDecisionEventTick` nur mit Profil 1; `ValidateState`
  prüft Profil, Reihenfolge, Zeiten, gewählte Option, höchstens ein offenes Ereignis (nur am Listenende)
  und die 20-Tick-Sperre.
- **Oberfläche:** modale Ereigniskarte (`PaxDecisionEventScreen.cpp`) mit Erzähltext und je Antwort
  sichtbarer Wirkung; sie lässt sich nicht per Esc schließen. Titel, Erzähltext und Antworten liegen in
  einem Scrollbereich (`UScrollBox` in einer `USizeBox`), dessen Höhe aus der Fensterhöhe geklemmt wird
  (bei 720 px höchstens 580 px), sodass auch drei Antworten bei 150 % Textmaßstab vollständig erreichbar
  bleiben. Auf dem Galaxie-Bildschirm öffnet die Karte bei offenem Ereignis automatisch; auf dem
  Reich-Bildschirm bleibt sie zu und das Panel „Ereignisse & Entscheidungen“ (offen / Countdown / alle 12
  entschieden) führt über „Ereignis öffnen“ zur Karte. Chronik- und Lagebericht-Einträge (offenes Ereignis
  mit höchster Priorität im Lagebericht), Audio-Hinweis (`DecisionEventOpened → Warning`,
  `DecisionEventResolved → Confirm`). Die Hinweise erzeugt ausschließlich `ObserveEvents`; die Oberfläche
  löst keine eigenen Entscheidungshinweise aus. Der Warnhinweis ertönt beim Öffnen des Ereignisses (auch
  wenn die Karte auf dem Reich-Bildschirm erst später über „Ereignis öffnen“ erscheint); das Öffnen der
  Karte wiederholt ihn nicht.
- **Subsystem:** Ein offenes Ereignis pausiert die Uhr unabhängig von der Autopause-Maske; nach der
  Antwort wird die Pause nur dann gelöst, wenn kein Ereignis offen ist und die Pause vom Ereignis kam.
- **Matrix:** `PaxAiMatrix` aktiviert das Profil und beantwortet offene Ereignisse deterministisch
  (`Option = 1 + (Seed*7 + EventId*3) % OptionCount`). CSV/JSON/Aggregat zählen `decisionEvents`,
  `decisionEventsAnswered`, `meanDecisionEvents`, `meanDecisionEventsAnswered` und `runsWithAllDecisionEvents`.
- **Befehlszählung:** `PaxTp01BaselineTests` erwartet 29 Kommandos (vorher 28).
- **Hinweis Goldentest:** `Pax.Campaign.Rules.RivalGoalDifficulty` verlangte bei der Koloniewahl noch
  ein System ohne eigene Nachbarschaft. Die parallele Ausbreitungsregel vom 21.12. verlangt ein eigenes
  oder direkt benachbartes System; der Test filtert den erwarteten Zielplaneten jetzt mit derselben
  `IsColonizationFrontier`-Bedingung wie die Simulation. Die Live-Prüfung (Arche fliegt zum Ziel) bleibt.

## Prüfungen

- **Native Tests:** `cmake --build Campaign-FireControl-MSVC --config Release`, danach `ctest -C Release`:
  19/19 grün (Log: `Development/Docs/quality/rang1-final-ctest.log`), darunter `PaxDecisionEventsTest` mit
  7 Gruppen: Definitionen, Profil/Zeitfenster, Vorschau = Wirkung für alle 33 Optionen mit Einmaligkeit
  (inkl. Plan-Listen und Summen), Reparatur/Bau/Grenzen, **neu `UnifiedPlanEdges`** (fehlende Beziehung,
  geklemmte Beziehung ohne Wirkung: kein `bRelationUpdate`, fehlende eigene Schiffe, gemischter
  Auftragsbestand mit exakter Auftragszuteilung sowie reiner Vollauftragsbestand: Vorschau 0, kein
  Plan-Schritt, Anwendung lässt alle Aufträge bei 1 Tick),
  20-Tick-Sperre und vollständige 12-Ereignis-Partie mit Seed-Wiederholung,
  Kommandoprüfung/Validierung/Format 21 inklusive Speicher-/Lade-Rundreise. Die Kommandoprüfung deckt
  jetzt auch die Sperre nach entschiedenem Partieausgang ab.
- **Unreal-Build:** `Build-Editor.ps1 -Report Rang1r-Final` erfolgreich (`Editor-Rang1r-Final.log`).
- **Unreal-Tests:** Filter mit 18 Tests, `Rang1s-Final/index.json`: 18/18 erfolgreich, 0 Fehler.
  Enthalten: `Pax.Campaign.Rules.DecisionEvents`, `Pax.Campaign.UI.DecisionEventCard`, die drei neuen
  Tests `Pax.Campaign.UI.DecisionEventThreeAnswers`, `Pax.Campaign.UI.DecisionEventLayout` und
  `Pax.Campaign.Audio.DecisionEvents`, die 11 bisherigen Golden-Tests (u. a. Diplomatie-Karte,
  Rivalen-Ziel, Layoutmatrix, Kompaktmenü) sowie `Pax.Spec.TP01.AcceptanceBudgets` und
  `Pax.Spec.TP01.ScopeReport`.
  - `DecisionEventCard`: kein Panel ohne Profil, automatische Karte auf der Galaxie mit Pflichtpause,
    Wirkungstext je Antwort, Esc ohne Wirkung, Antwort mit exakt der Vorschauwirkung über alle
    Wirkungsfelder, Schließen, Chronik, Lagebericht, Reich-Panel; danach öffnet das zweite Ereignis auf dem Reich-Bildschirm **nicht**
    automatisch, das Panel zeigt „Offen: Energiespitze im Orbit“, „Ereignis öffnen“ ist aktiv und führt
    zur Karte mit drei Antwortknöpfen; Antwort 2 wird über die Karte gesetzt. Nach zwölf entschiedenen
    Ereignissen zeigt das Panel „Alle 12 Ereignisse entschieden.“ mit 12/12 und deaktiviertem
    Öffnen-Knopf.
  - `DecisionEventThreeAnswers`: drei frische Partien, je eine Antwort (1, 2, 3) des Drei-Antworten-Ereignisses
    2 per Knopf in der Oberfläche. Geprüft werden Anzeigetext = Vorschau = `BuildDecisionPlan(...).Effect`,
    gespeicherte Option sowie alle Zustandsänderungen (Energie, Legierungen, Einfluss, Beziehung,
    Bevölkerung, Unruhe, Hüllenreparatur über `Repairs`, Auftragsfortschritt über `JobSteps`). Für Antwort 3
    wird zuvor eine eigene Hülle beschädigt, damit die Reparatur sichtbar und nicht null ist.
  - `DecisionEventLayout`: 1280×720 bei Textmaßstab 100 % und 150 %. Die Karte öffnet zunächst bei
    1920×1080 und wird bei offener Karte auf 1280×720 verkleinert; die Höhenkappung wird dabei neu
    berechnet. Das Modal liegt vollständig im Viewport, der Scrollbereich ist vorhanden und höhenbegrenzt
    (gemessen: 482 px bei 100 %, 580 px bei 150 %; Scrollweg 481 px bzw. 802 px). Jeder Antworttext bleibt
    innerhalb der Scrollbreite, alle drei Knöpfe liegen im Scrollinhalt, lassen sich per Scrollen
    vollständig ins Sichtfeld bringen. Zusätzlich erhält Antwort 3 echten Slate-Navigationsfokus
    (`EFocusCause::Navigation`); der Fokus-Reveal scrollt sie mit Rand vollständig ins Sichtfeld. Danach
    wird Antwort 3 geklickt und gespeichert.
  - `Audio.DecisionEvents`: echte `FPaxCampaign` mit Profil 1; einziger Auslöseweg ist `ObserveEvents`
    (die Oberfläche ruft keine eigenen Entscheidungshinweise ab). Der erste Abschnitt prüft die Mappings
    `DecisionEventOpened → Warning` und `DecisionEventResolved → Confirm` samt Auslösung und ohne
    Doppelhinweis bei wiederholtem `ObserveEvents`. Derselbe Test prüft zusätzlich den realen Shell-Pfad
    in einer Standalone-Welt mit echten `UPaxCampaignSubsystem` und `UPaxGameAudioSubsystem`: Der
    Ereignisbeginn auf dem Reich-Bildschirm erzeugt genau einen hörbaren `Warning`-Hinweis (richtiger
    Sound-Pfad, positive Verstärkung); „Ereignis öffnen“ nach Ablauf der Family-Sperre erzeugt keinen
    zweiten Warnhinweis; der Antwortknopf der Karte erzeugt genau einen hörbaren `Confirm`-Hinweis,
    weitere Shell-Ticks keinen weiteren. Ein weiterer Abschnitt prüft den realen LAN-Pfad mit einem
    Standalone-Client (`NM_Client`), Host-Snapshots und derselben Shell: Der Snapshot mit dem offenen
    Ereignis öffnet die Karte und erzeugt genau einen hörbaren `Warning`-Hinweis. Der Client klickt den
    Antwortknopf; der Befehl bleibt bis zum Host-Snapshot offen und erzeugt vorher keinen `Confirm`.
    Erst der verzögerte aufgelöste Host-Snapshot (nach Ablauf der Confirm-Family-Sperre) schließt die
    Karte und erzeugt genau einen hörbaren `Confirm`-Hinweis.
  - Weiterhin geprüft: `SetAuthorityPause(false)` und `AcknowledgeEventPause()` heben die Pflichtpause
    eines offenen Ereignisses nicht auf.
- **Matrixlauf (frisch, endgültiger Stand):** 20 Seeds, 12 Zeilen, 240 Partien, 120 min Limit, 16 Threads,
  `failed=no` (Log und Daten unter `Development/Docs/quality/balance/event-ai-matrix/`: `run.log`,
  `ai-matrix.json`, `ai-matrix.csv`).
  Alle 240 Partien beantworteten 12/12 Ereignisse (`decisionEvents = decisionEventsAnswered = 12` je Partie,
  `runsWithAllDecisionEvents = 20` in allen 12 Aggregatzeilen).
  Seed-1-Wiederholungslauf (12 Zeilen, `seed-1-repeat/ai-matrix.json` und `seed-1-repeat/run.log`):
  0 Abweichungen über alle Zustands- und Zählerfelder, alle 12 `stateHash`-Werte identisch.
  Format-21-Speicher-/Lade-Rundreise ist in beiden Testebenen grün.
  `Frei`: 60/60 Partien offen, 0 Diplomatie-Aktionen (Spieler und Rivale), 0 Verträge; die Beziehung ändert
  sich in diesen Partien nur durch Ereigniswirkungen (Mittel 26,5), nicht durch Diplomatie.

| Stufe | Ziel | Spieler/Rivale | offen | Rivale-Ziel | mean min | rDip | pSys | rSys | rTech | Verträge | Ereignisse |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Rekrut | Frei | 0/0 | 20 | 0/20 | 120,0 | 0,0 | 2,2 | 2,2 | 66,8 | 0/20 | 12,0 |
| Rekrut | Vorherrschaft | 2/18 | 0 | 18/20 | 68,1 | 38,4 | 3,9 | 4,9 | 24,2 | 20/20 | 12,0 |
| Rekrut | Forschung | 20/0 | 0 | 0/20 | 64,2 | 13,1 | 1,0 | 4,0 | 42,0 | 20/20 | 12,0 |
| Rekrut | Wirtschaft | 7/13 | 0 | 13/20 | 58,5 | 10,3 | 1,0 | 2,7 | 36,5 | 20/20 | 12,0 |
| Offizier | Frei | 0/0 | 20 | 0/20 | 120,0 | 0,0 | 2,5 | 2,1 | 67,0 | 0/20 | 12,0 |
| Offizier | Vorherrschaft | 0/20 | 0 | 20/20 | 51,7 | 31,8 | 3,2 | 5,0 | 21,9 | 20/20 | 12,0 |
| Offizier | Forschung | 0/20 | 0 | 20/20 | 63,7 | 13,4 | 1,0 | 4,0 | 48,0 | 20/20 | 12,0 |
| Offizier | Wirtschaft | 0/20 | 0 | 20/20 | 52,3 | 13,4 | 1,0 | 4,0 | 40,0 | 20/20 | 12,0 |
| Admiral | Frei | 0/0 | 20 | 0/20 | 120,0 | 0,0 | 2,6 | 2,1 | 66,8 | 0/20 | 12,0 |
| Admiral | Vorherrschaft | 0/20 | 0 | 20/20 | 40,2 | 25,2 | 3,2 | 5,0 | 19,6 | 20/20 | 12,0 |
| Admiral | Forschung | 0/20 | 0 | 20/20 | 53,3 | 13,9 | 1,0 | 4,0 | 48,0 | 20/20 | 12,0 |
| Admiral | Wirtschaft | 0/20 | 0 | 20/20 | 43,8 | 13,9 | 1,0 | 4,0 | 40,0 | 20/20 | 12,0 |

Vergleich zur Matrix vor den Ereignissen (Rang 3): Forschung unverändert 64,2/63,7/53,3 min und
20/0/0 Spielersiege. Vorherrschaft 68,1/51,7/40,2 min statt 67,7/53,5/38,1; Rekrut-Spielersiege 2 statt 12.
Wirtschaft 58,5/52,3/43,8 min statt 55,9/48,6/40,7; Rekrut-Spielersiege 7 statt 4. Die Stufentrennung
bleibt in der mittleren Siegzeit monoton fallend (Rekrut > Offizier > Admiral) und in Rivale-Siegen
nicht fallend. Die Ereignisse wirken nur auf das Spieler-Reich; der Matrix-Bot wählt Antworten fest
aus Seed und Event-ID, nicht strategisch. Die Zahlen sind daher eine Determinismus- und Stabilitätsprobe,
keine Aussage über optimale menschliche Antworten.

## Nachbesserungen nach Audit

Das Audit fand keinen harten Blocker, aber mehrere Härtungspunkte. Umgesetzt und erneut geprüft:

- **LAN-Pause:** `SetAuthorityPause(false)` und `AcknowledgeEventPause()` heben die Pflichtpause eines
  offenen Ereignisses nicht mehr auf. Ein Spieler-Trennungsgrund überschreibt den Ereignisgrund nicht
  mehr; nach der Antwort bleibt die Trennungs-Pause erhalten (`bDecisionEventPaused`, `bPeerDisconnected`).
- **Deterministischer Zeitplan:** `ValidateDecisionEvents` prüft jetzt Beginn, Folgezeitpunkte und
  Cursor exakt gegen Seed und Abstand; verschobene Zeitpunkte oder Cursor werden als korrupt abgewiesen.
  Der Native-Test deckt beide Fälle ab.
- **Vorschau/Wirkung:** Eine fehlende Beziehung startet auch bei der Anwendung mit dem diplomatischen
  Startwert, wie in der Vorschau; damit ist der Randfall konsistent.
- **Englische Rahmentexte:** Die Optionszeile nutzt die übersetzte Formatvorlage (`%s · Wirkung: %s` →
  `%s · Effect: %s`) und der Tooltip eine eigene übersetzte Wirkungszeile. Ereignisinhalte bleiben deutsch.
- **Drei-Antworten-Pfad:** Der UI-Test prüft beim zweiten Ereignis alle drei Antwortknöpfe; der neue
  Test `DecisionEventThreeAnswers` wählt jede der drei Antworten einmal über die Oberfläche und
  vergleicht die tatsächliche Wirkung mit Vorschau und Plan.
- **Workspace-Schlüssel:** doppelte `ChosenOption`-Aufnahme entfernt.
- **Ein Berechnungspfad:** `ResolveDecisionEffect` wurde durch `BuildDecisionPlan` ersetzt; Vorschau und
  Anwendung teilen jetzt auch die konkreten Reparatur- und Auftragsschritte. Die Randfälle fehlende
  Beziehung, fehlende Einheiten und voller Auftragsbestand sind im nativen Test `UnifiedPlanEdges`
  abgedeckt.
- **Scroll und Panel-Pfad:** Die Karte hat einen höhenbegrenzten Scrollbereich und wird auf dem
  Reich-Bildschirm nicht mehr automatisch geöffnet, damit „Ereignis öffnen“ im Panel der reale Weg zur
  Karte ist. Der Layout-Test deckt 1280×720 mit 100 % und 150 % Textmaßstab ab.
- **Fokus und Größenänderung:** Der Modal-Scroll ist in die Fokus-Führung eingebunden; Tastatur- und
  Gamepad-Fokus scrollt die fokussierte Antwort ins Sichtfeld (mit echtem Slate-Navigationsfokus
  getestet). Die Höhenkappung der Karte folgt einer Änderung der Fenstergröße bei offener Karte über
  `RefreshDecisionEventCardBounds`.
- **Plan-Härtung:** `bRelationUpdate` und `HomePlanetId` werden nur gesetzt, wenn die Beziehung bzw.
  Bevölkerung/Unruhe tatsächlich eine Wirkung haben; der reine Vollauftragsbestand ist zusätzlich im
  nativen Test abgedeckt. Der doppelte Kommandohelfer in der UE-Testdatei ist entfernt.
- **Audio:** Die Oberfläche löst keine eigenen Entscheidungshinweise mehr aus; einziger Auslöseweg ist
  `ObserveEvents`. Der erweiterte Test prüft die Mappings `DecisionEventOpened → Warning` und
  `DecisionEventResolved → Confirm`, die Auslösung im realen Shell-Pfad (Standalone-Welt mit Karte,
  „Ereignis öffnen“ und Antwortknopf) und im realen LAN-Pfad mit Client-Antwortknopf und verzögertem
  Host-Snapshot; die Hinweise sind über den Cue-Sink mit passendem Asset-Pfad und positiver Verstärkung
  belegt, ohne Doppelhinweis.

Weiterhin nicht möglich: eine Sichtprüfung im sichtbaren Editorfenster (auf dieser Maschine nicht
startbar). Die Ereigniskarte und das Panel sollten im laufenden Spiel einmal auf Lesbarkeit und Layout
angesehen werden; die Widget-Automation belegt Geometrie und Bedienbarkeit, ersetzt aber keinen
optischen Eindruck.

## Grenzen

- Die Oberfläche wurde über Widget-Automation und tatsächlich arrangierte Slate-Geometrie geprüft
  (inklusive 1280×720 und 150 % Textmaßstab), aber nicht in einem sichtbaren Editorfenster besichtigt
  (Editor auf dieser Maschine nicht startbar). Die Karte, das Panel und die Texte sollten im laufenden
  Spiel einmal auf Lesbarkeit und Layout angesehen werden.
- Ereignistexte und Antwortlabels stammen aus der Simulation und sind deutsch; die englische
  Oberflächenübersetzung deckt die Rahmen- und Bedienhilfen ab, nicht die Ereignisinhalte.
- Die Matrix beantwortet Ereignisse automatisch; sie prüft nicht, ob ein menschlicher Spieler die
  Vorschau versteht oder ob die Wirkungen langfristig gut ausbalanciert sind.
- Das Profil ist opt-in. Bestehende Spielstände und Setups mit `DecisionEventsVersion = 0` bleiben bei
  ihren alten Formaten (16–20) und ohne Ereignisse; `Frei` bleibt ohne Zielwertung, und der Rivale führt
  dort keine KI-Diplomatie aus (`AdvanceAiDiplomacy` nur bei Ziel ≠ Frei). Im Matrixlauf hat `Frei`
  60/60 offene Partien, 0 Diplomatie-Aktionen von Spieler und Rivale und 0 Verträge; die mittlere
  Beziehung 26,5 entsteht allein aus Ereigniswirkungen. Die Spieler-Diplomatie ist in `Frei` nicht
  gesperrt; Ereignisse ändern auch in `Frei` den Beziehungswert.
