# Umsetzungskonzept: Top 3 aus dem Verbesserungskatalog

Stand: 23. Dezember 2026

Bezug: [Verbesserungskatalog vom 23.12.2026](2026-12-23-verbesserungskatalog.md)

Dieses Dokument beschreibt die **Umsetzung der drei bestbewerteten Vorschläge**
als Konzept. Es ist reine Planung: Es wurde **nichts davon implementiert**, und
der Quellcode wurde für dieses Dokument nicht geändert. Pfade in den
Dateilisten sind relativ zu `Development/Source`.

## Gemeinsame Leitlinien

- **Spielstand:** Nächstes freies Domänenformat ist **23**. Bestehende
  Format-22-Spielstände bleiben ladbar. Geschrieben wird 23, sobald mindestens
  ein Format-23-Merkmal aktiv ist (Autobau-Fokus ungleich 0 oder
  `ShipyardRepairVersion==1`); sonst bleibt es bei Format 22. Werden alle drei
  Punkte gemeinsam umgesetzt, teilen sie sich die Formatversion 23; die
  Feldbeschreibungen bleiben dabei getrennt.
- **LAN:** Neue Befehle werden **am Ende** von `EPaxCampaignCommandKind`
  angehängt, damit bestehende Zahlenwerte stabil bleiben. Der Host prüft jeden
  Befehl mit demselben `Can...`-Gate wie lokal und setzt `EmpireId` selbst.
  Es gibt keine neue RPC; `FromDomain`/`ToDomain` und der Snapshot-Pfad bleiben
  das Transportmittel.
- **Determinismus:** Änderungen an `State` werden nur über Befehle und
  `AdvanceOneTick` ausgelöst. Vorschauen sind lesend und verändern weder
  `StateHash` noch Zufall oder Ereignisse.
- **Quellspiegel:** Nach einer späteren Umsetzung muss `Development/Source`
  byte-gleich zu `Project/Source` gehalten werden.

---

## 1. Autobau-Schwerpunkt pro Kolonie (Top 1)

### Ziel und Verhalten

Jeder eigene, nicht zerstörte Planet erhält einen gespeicherten Schwerpunkt
`AutoBuildFocus`. „Ausgewogen“ ist der Standard und reproduziert exakt die
heutige Auswahl. Die anderen Schwerpunkte setzen passende Gebäudefamilien vor
die bestehende Reihenfolge; danach greifen die bisherige Reihenfolge und
zuletzt der übrige Katalog. `CanBuilding` bleibt in jedem Fall die letzte
Instanz für Tech, Kosten, Bauplätze und Warteschlangenregeln.

| Wert | Anzeige | Bevorzugte Präfixe |
| --- | --- | --- |
| 0 | Ausgewogen | `pb_kraft_`, `pb_mine_`, `pb_labor_`, `pb_farm_`, `pb_wohn_` (heute) |
| 1 | Energie | `pb_kraft_` |
| 2 | Forschung | `pb_labor_` |
| 3 | Industrie | `pb_mine_`, `pb_fabrik_`, `pb_raffinerie_` |
| 4 | Wohnen | `pb_wohn_` |

Der Schwerpunkt ändert keine laufenden Aufträge und umgeht keine Sperren. Bei
eingeschaltetem Autobau wirkt er ab dem nächsten Auslöser; läuft kein
Bauauftrag, darf der Wechsel wie beim Einschalten sofort einen passenden Auftrag
starten. Ein Wechsel auf „Ausgewogen“ setzt das Feld auf 0 zurück.

### Betroffene Dateien

- `PaxSim/FPaxCampaign.h`: Enum `EPaxColonyAutoBuildFocus`, Feld
  `AutoBuildFocus` in `FPaxCampaignPlanet`, Formatkonstante 23 und
  Deklarationen für `CanColonyAutoBuildFocus`/`DoColonyAutoBuildFocus`.
- `PaxSim/FPaxCampaign.cpp`: Gate und Anwendung des neuen Befehls,
  `CanCommand`/`ApplyCommand`-Weiche; bei aktivem Autobau optional sofortige
  Auswahl über `ChooseAutoBuildBuilding`.
- `PaxSim/FPaxCampaignEconomy.cpp`: `ChooseAutoBuildBuilding` bevorzugt die
  Präfixe des Planetenschwerpunkts und fällt danach auf die bisherige
  Reihenfolge zurück.
- `PaxSim/FPaxCampaignCodec.cpp`: Planet-Feld ab Format 23 lesen/schreiben,
  Formatwahl, `ValidateState`-Prüfung des Wertebereichs.
- `PaxGame/Private/PaxCampaignNetworking.cpp`: neuen Befehl in die
  `IsWellFormed`-Ausnahmeliste und in die Argumentprüfung aufnehmen;
  `PlanetId` trägt den Planeten, `DefinitionId` den Fokus 0–4.
- `PaxGame/Private/PaxAppShellWidget.cpp` und `PaxAppShellWidget.h`:
  Fokusauswahl im Planeteninspektor unter dem Autobau-Schalter, Aktualisierung
  von Beschriftung/Aktivierung in `RefreshPlanetInspector`, Weiterleitung im
  Aktionspfad.
- `PaxGame/Private/PaxUiTheme.cpp`: Texte für die fünf Schwerpunkte und
  Rückmeldungen auf Deutsch/Englisch.
- Tests: `PaxTests/PaxNextFeaturesTests.cpp`,
  `PaxTests/PaxExpandedWireTests.cpp` und gegebenenfalls
  `PaxTests/PaxCampaignSessionTests.cpp`/`PaxCampaignLanTest.cpp`.

### Auswirkung auf den Spielstand

- Neues Feld `AutoBuildFocus` im Planetendatensatz, nur ab Format 23. Es wird
  **hinter** `bAutoBuild` geschrieben; ältere Leser sehen das Feld nicht.
- Die Formatwahl schreibt 23 nur, wenn mindestens ein Planet einen Fokus
  ungleich 0 hat (oder ein anderes Format-23-Merkmal aktiv ist). Spielstände
  ohne Fokus bleiben Format 22; bestehende Format-22-Tests behalten ihre
  Gültigkeit.
- Beim Laden von Format 22 oder älter wird `AutoBuildFocus` auf 0 gesetzt.
  `ValidateState` lehnt Werte außerhalb 0–4 sowie einen Fokus ungleich 0 ohne
  `ColonyManagementVersion==1`, ohne erweiterten Katalog oder auf einem nicht
  eigenen/zerstörten Planeten als beschädigt ab.
- Kein neues Setup-Profil. Das bestehende Profil `ColonyManagementVersion==1`
  bleibt Voraussetzung; alte Partien ohne dieses Profil liefern `Locked`.
- Ein Save/Load-Roundtrip erhält den Fokus und liefert denselben `StateHash`.

### Auswirkung auf LAN

- Neuer Befehl `ColonyAutoBuildFocus` am Enum-Ende, Nutzlast nur `PlanetId` und
  `DefinitionId` (0–4); alle übrigen Zielfelder müssen leer/0 sein.
- Der Client sendet den Befehl wie andere Befehle an den Host. Der Host setzt
  `EmpireId` autoritativ, prüft `CanColonyAutoBuildFocus` und verteilt danach
  den üblichen Snapshot; der Fokus ist Teil des Planeten und braucht kein neues
  Wire-Feld und keine neue RPC.
- Ein Well-formed-Test deckt gültige Werte, fehlenden Planeten, Fokus >4 und
  unerwartete Zusatzfelder ab; ein Host mit Profil 0 lehnt den Befehl mit
  `Locked` ab. Der Live-LAN-Test wird um einen Client-Fokuswechsel ergänzt,
  wenn der bestehende Ablauf einen eigenen Planetenaufbau enthält; andernfalls
  genügt der Wire-/Session-Test plus Snapshot-Prüfung.

### Testplan

- **Regeln (`Pax.Campaign.ColonyManagement.AutoBuildFocus`):** Jeder Fokus
  wählt bei verfügbarem Katalog zuerst die passende Familie; bei gesperrter,
  ausgebauter oder unbezahlbarer Familie greift die Fallback-Reihenfolge.
  „Ausgewogen“ wählt wie bisher. Laufende Aufträge werden nicht verändert.
  Ungültiger Fokus, fremder Planet, Planet ohne Profil 1 und Autobau ohne Fokus
  werden korrekt abgelehnt.
- **Spielstand:** Format 23 bei Fokus ungleich 0, Format 22 ohne Fokus;
  Roundtrip erhält Planet, Fokus, Warteschlange und `StateHash`. Manipulierte
  Saves mit Fokus 5, Fokus auf fremdem Planeten oder Profil 0 werden als
  beschädigt abgelehnt. Ein Format-22-Save lädt mit Fokus 0.
- **LAN:** `Pax.Campaign.Network.ExpandedCommandWire` prüft
  `FromDomain`/`ToDomain`, `IsWellFormed` und die autoritative `EmpireId`;
  Session-Test prüft den Client-Befehl gegen den Host. Optional Live-LAN:
  Client setzt Fokus, Host bestätigt, Snapshot enthält denselben Wert, Hashes
  bleiben gleich.
- **UI:** `Pax.Campaign.UI.ColonyManagementControls` prüft sichtbare
  Fokusauswahl, korrekte Beschriftung nach Snapshot, deaktivierte Auswahl bei
  falschem Profil/fremdem Planeten und den ausgelösten Befehl. Kompakte
  Fenstergröße wird mitgeprüft.
- **Regression:** `Pax.Campaign` sowie bestehende Colony-Management- und
  Save-Fallback-Tests müssen grün bleiben.

---

## 2. Bezahlte Werftreparatur für Schiffe (Top 2)

### Ziel und Verhalten

Beschädigte eigene Schiffe lassen sich an einer eigenen Werft als Auftrag
reparieren. Die Reparatur ist ein neuer Werftauftrag mit Kosten, Dauer,
Werftplatzbindung, Storno und anteiliger Erstattung. Sie heilt nur die Hülle;
Schild, Besatzung, Munition und Treibstoff bleiben unverändert. Die vorhandene
Gefechtsreparatur (`reparatur` je Runde), die Feldreparatur-Fähigkeit 8017 und
Ereignisreparaturen bleiben unabhängig davon bestehen.

- **Auftragstyp:** `EPaxCampaignJobKind::Repair` wird am Enum-Ende ergänzt.
  Das Schiff ist während der Reparatur wie bei einem Refit für Bewegung, neue
  Werftaufträge sowie Bergung/Freihafen/Frontier-Nutzung gesperrt.
- **Voraussetzungen:** eigenes, nicht zerstörtes Werftplanet mit freiem
  Werftplatz (`HasShipyard` und `YardAvailable`), eigenes Schiff mit
  `0 < Hull < MaxHull`, im selben System, nicht im Transit, nicht im Gefecht
  und ohne laufenden Refit-/Reparaturauftrag. Wie beim Refit wird die
  Navigation des Schiffs beim Start gelöscht.
- **Kosten und Dauer:** werden beim Auftrag aus dem fehlenden Hüllenanteil
  berechnet. Vorschlag: Energie und Legierungen in Höhe von 50 % der
  Designbaukosten, multipliziert mit dem fehlenden Hüllenanteil (mindestens
  1 Energie und 1 Legierung); Dauer mindestens 4 Ticks und anteilig zur
  Bauzeit des Rumpfs (Richtwert 25 % der Bauzeit bei vollständig fehlender
  Hülle). Die Konstanten liegen zentral in `FPaxCampaignInternal.h` und werden
  in Tests/Simulation abgestimmt. Ein Auftrag stellt bei Abschluss die Hülle
  auf `MaxHull` wieder her; zwischenzeitliche Feldreparatur wird dabei
  gekappt.
- **Storno:** verwendet den bestehenden `CancelJob`-/`PaidCost`-Pfad mit
  Erstattung nach Restzeit. Bei Abschluss wird ein neues Ereignis
  `ShipRepaired` ausgelöst und im Ereignisstreifen/Audio gemeldet.
- **KI:** bleibt im ersten Schnitt unverändert; die KI nutzt die Reparatur
  nicht automatisch. Das hält den Umfang klein und verändert die bestehende
  KI-Balance nicht.

### Betroffene Dateien

- `PaxSim/FPaxCampaign.h`: `EPaxCampaignJobKind::Repair` am Enum-Ende,
  `EPaxCampaignEventKind::ShipRepaired` am Enum-Ende, Setup-Feld
  `ShipyardRepairVersion`, Deklarationen `CanRepairShip`/`DoRepairShip`.
- `PaxSim/FPaxCampaignInternal.h`: Reparaturkosten- und Zeitkonstanten sowie
  gemeinsamer Helfer für „Schiff hat einen Werftauftrag“ (Refit oder Repair).
- `PaxSim/FPaxCampaign.cpp`: `CanRepairShip`/`DoRepairShip`, `ShipJob`-Helfer
  auf beide Auftragsarten erweitern, `AdvanceOneTick` (Fortschritt,
  Abschluss, Hüllenwiederherstellung, Ereignis), `CanCommand`/`ApplyCommand`.
  Weitere Sperrprüfungen in `FPaxCampaignSalvage.cpp`,
  `FPaxCampaignFreePort.cpp` und `FPaxCampaignFrontier.cpp` auf den
  gemeinsamen Helfer umstellen.
- `PaxSim/FPaxCampaignCodec.cpp`: Format 23, Setup-Feld lesen/schreiben,
  Auftragsvalidierung für `Repair` (Schiff, Design/Revision, Planet, Werft,
  Kosten, kein Doppelauftrag), Ereignisvalidierung für `ShipRepaired`,
  Formatwahl und Abwärtskompatibilität.
- `PaxGame/Private/PaxCampaignNetworking.cpp`: neuen Befehl `RepairShip` am
  Enum-Ende in `IsWellFormed` aufnehmen und Argumente prüfen; `PlanetId` =
  Werftplanet, `ShipId` = Schiff, alle übrigen Felder leer/0.
- `PaxGame/Private/PaxShipyardScreen.cpp`: Reparaturbereich in „Bau &
  Umrüstung“ mit Knopf je beschädigtem eigenen Schiff, Kosten-/Dauerhinweis,
  `YardJobLabel` und `RefreshShipyardJobTimes` um „Reparatur“ erweitern.
- `PaxGame/Private/PaxAppShellWidget.cpp`: Aktion `RepairShip` an
  `DoRepairShip`/`RepairShip`-Befehl anbinden; Ereignisbeschriftung
  `ShipRepaired`; `RefreshPlanetJobs` beschriftet Reparaturjobs sinnvoll.
- `PaxGame/Private/PaxCampaignSubsystem.cpp`,
  `PaxCampaignBriefing.cpp`, `PaxCombatFeedbackScreen.cpp` und
  `PaxGameAudioSubsystem.cpp`: neues Ereignis in Text-/Audio-Zuordnung und
  Fertigstellungsvalidierung aufnehmen; Audio kann den vorhandenen
  Refit-/Bestätigungs-Cue wiederverwenden.
- `PaxGame/Private/PaxCompactShell.cpp` und gegebenenfalls
  `PaxCampaignPlaythrough.cpp`: `Setup.ShipyardRepairVersion = 1` für neue
  Partien setzen; `PaxUiTheme.cpp`: neue Texte.
- Tests: `PaxNextFeaturesTests.cpp` (Regeln, Save, UI),
  `PaxExpandedWireTests.cpp`, `PaxCampaignSessionTests.cpp` und bei Bedarf
  `PaxCampaignLanTest.cpp`.

### Auswirkung auf den Spielstand

- Neues Setup-Profil `ShipyardRepairVersion` (0/1; Voraussetzung: erweiterter
  Katalog, aktive Partie und `ColonyManagementVersion==1`, damit Storno und
  `PaidCost` verfügbar sind). Neue Partien setzen es auf 1; alte Saves laden
  mit 0 und können nicht reparieren.
- Format 23 (`ShipyardRepairFormatVersion`) wird bei
  `ShipyardRepairVersion==1` oder einem anderen aktiven Format-23-Merkmal
  geschrieben. Der Leser akzeptiert Format 22 weiterhin und setzt das Profil
  auf 0; das bestehende Format 22 bleibt für alte Partien unverändert.
- Ein `Repair`-Auftrag speichert `ShipId`, aktuelles `DesignId`/`DesignRevision`
  (für Anzeige und Prüfung), `PaidCost`, `TotalTicks` und `RemainingTicks`.
  `DefinitionId` bleibt 0. Die Validierung verlangt eigenen Werftplaneten mit
  Werft, eigenes Schiff im System, keinen Transit, kein Gefecht, gleiches
  aktuelles Design und keinen zweiten Werftauftrag für dasselbe Schiff.
- `ShipRepaired` ist ein neues Ereignis am Enum-Ende und wird nur mit
  `PlanetId` und `JobId` gültig gespeichert. Ein Save/Load-Roundtrip erhält
  Restzeit, Kosten und Schiffsstatus; `StateHash` bleibt gleich.

### Auswirkung auf LAN

- Neuer Befehl `RepairShip` am Enum-Ende. `FromDomain`/`ToDomain` übertragen
  `PlanetId` und `ShipId` bereits unverändert; es ist kein neues Wire-Feld
  nötig. `IsWellFormed` verlangt `PlanetId>0`, `ShipId>0` und lehnt jedes
  weitere gesetzte Zielfeld ab (insbesondere `DefinitionId`, `DesignId`,
  `Revision`, `DestinationSystemId`, `TargetShipId`, `BattleId`, `X`, `Y`,
  `Name`, `ModuleIds`, `ShipIds`, abweichende `HullId`/`CoreId`/`Tactic`).
- Der Host prüft `CanRepairShip` mit seiner `EmpireId`, zieht die Kosten nur
  bei Erfolg ab und verteilt den Snapshot. `CancelJob` ist bereits LAN-fähig
  und erstattet auch Reparaturaufträge anteilig; die Ablehnung `Locked` bei
  Profil 0 kommt aus demselben Gate.
- Der Client sieht den neuen Auftrag über den normalen Snapshot. Ein
  Host-/Client-Test prüft Befehl, Kostenabzug, Snapshot-Gleichstand, Storno
  und identische Hashes.

### Testplan

- **Regeln (`Pax.Campaign.Shipyard.Repair`):** Annahme für beschädigtes
  eigenes Schiff an eigener Werft; Ablehnung bei vollem Schiff, fehlender
  Werft, fremdem Planeten/Schiff, Transit, Gefecht, laufendem Refit/Repair,
  zu kleinem Werftplatz, fehlenden Ressourcen, Profil 0 und falschem Design.
  Kosten und Dauer sinken mit geringerem Schaden. Abschluss setzt `Hull` auf
  `MaxHull`, lässt Schild/Crew/Ammo/Fuel unverändert und entfernt den Auftrag.
  Ein zwischenzeitlicher Feldreparatur-Effekt führt nicht über `MaxHull`.
- **Sperren:** Schiff mit laufender Reparatur kann nicht bewegt, umgerüstet,
  kolonisiert oder für Bergung/Freihafen/Frontier verwendet werden; nach
  Abschluss oder Storno sind diese Aktionen wieder möglich.
- **Storno:** Vollerstattung bei unangetastetem Auftrag, anteilige Erstattung
  nach Fortschritt, Hülle bleibt unverändert, fremdes Reich kann nicht
  stornieren.
- **Spielstand:** Roundtrip mit aktivem und abgeschlossenem Reparaturauftrag
  (Format 23), Erhalt von `ShipId`, Restzeit, Kosten und `StateHash`;
  Format-22-Save lädt mit Profil 0; manipulierte Aufträge (fremdes Schiff,
  Transit, zweiter Auftrag für dasselbe Schiff, ungültige Kosten) werden als
  beschädigt abgelehnt.
- **LAN:** `Pax.Campaign.Network.ExpandedCommandWire` prüft `RepairShip`
  (gültig, fehlende IDs, Zusatzfelder); Session-Test mit Client-Befehl gegen
  Host inklusive Kostenabzug, Storno und Hash-Gleichstand. Optional Live-LAN:
  Client repariert ein beschädigtes eigenes Schiff, Host-Snapshot zeigt den
  Auftrag, Abschluss auf beiden Seiten identisch.
- **UI:** Automatisierungstest für Reparaturknopf nur bei beschädigtem Schiff,
  Tooltip mit Kosten/Dauer, deaktivierte Zustände, Auftragsbeschriftung
  „Reparatur“ und Storno-Knopf; kompakte Ansicht ohne Überlauf.
- **Regression:** `Pax.Campaign`, `Pax.Campaign.UI.ColonyManagementControls`
  und bestehende AutoResolve-/Refit-Tests bleiben grün.

---

## 3. Gefechtsprognose vor Angriff und Auto-Auflösung (Top 3)

### Ziel und Verhalten

Die Oberfläche zeigt vor einer Angriffsentscheidung und vor der
Auto-Auflösung eine **lesende Vorschau**. Sie verändert den Kampagnenzustand
nicht und speichert nichts. Zwei Bausteine genügen für den ersten Schnitt:

1. **Angriffsvorschau im Planeteninspektor:** Für ein feindliches Zielsystem
   werden die aktuell ausgewählten eigenen Schiffe und die derzeit erkannten
   feindlichen Schiffe sowie die sichtbare Planetenverteidigung verglichen.
   Angezeigt werden Schiffsanzahl, Hüllen- und Schildsummen, eine
   Feuerkraftsumme aus den installierten Waffenprofilen und eine Risikoklasse
   („günstig“, „ausgeglichen“, „riskant“, „stark unterlegen“, „unbekannt“).
   Nur Daten, die die Oberfläche heute schon zeigt, dürfen eingehen:
   `IsSystemDiscovered` und `CanDetectGalaxyShip` für Kontakte; verdeckte oder
   im Transit befindliche Flotten werden weder gezählt noch verraten.
2. **Auto-Auflösungsvorschau:** Für ein aktives Gefecht wird dieselbe
   deterministische Simulation wie in `AutoResolveBattle` auf einer **Kopie**
   des Zustands ausgeführt. Vor dem Bestätigungsdialog erscheinen der
   erwartete Sieger sowie die prognostizierten eigenen Verluste (zerstörte,
   verbliebene Schiffe und Hüllenverlust). Die echte Auflösung bleibt der
   bestehende `AutoResolve`-Befehl; die Vorschau liefert nur das Ergebnis der
   Kopie und darf keine Ereignisse auf dem Live-Zustand auslösen.

Die Vorschau ist bewusst **keine** Garantie für den taktischen Echtzeitkampf
und keine exakte Verlustzahl für den Angriff. Sie beantwortet die Frage
„Lohnt sich dieser Angriff, und was passiert bei Auto-Auflösung?“ mit
nachvollziehbaren, sichtbaren Annahmen. Das taktische HUD bleibt im ersten
Schnitt unverändert.

### Betroffene Dateien

- `PaxSim/FPaxCampaign.h`: lesende Ergebnistypen
  (`FPaxBattleForecast`, `FPaxAutoResolvePreview`, Risiko-Enum) und
  Deklarationen `PreviewAssaultForecast(int32_t EmpireId, int32_t PlanetId,
  const std::vector<int32_t>& OwnShipIds) const` sowie
  `PreviewAutoResolveBattle(int32_t EmpireId, int32_t BattleId) const`.
- `PaxSim/FPaxCampaignAdvancedCombat.cpp` oder eine neue Quelldatei
  `FPaxCampaignForecast.cpp` (dann Build-Eintrag in der PaxSim-Builddatei):
  Aggregation von Hülle, Schild, Waffenprofilen, sichtbaren Kontakten und
  Planetenverteidigung. `EstimateDesignCombat` bleibt für den
  Entwurfsvergleich bestehen und wird hier nicht als einzige Formel benutzt.
- `PaxSim/FPaxCampaignCombatFeedback.cpp`: Simulationsschleife aus
  `AutoResolveBattle` in einen internen Helfer zur Ausführung auf einer Kopie
  auslagern; `AutoResolveBattle` und `PreviewAutoResolveBattle` nutzen denselben
  Kern, damit die Vorschau deterministisch mit der echten Auflösung
  übereinstimmt. Die Vorschau darf `Emit` nur auf der Kopie zulassen und den
  Live-Zustand nicht berühren.
- `PaxGame/Private/PaxAppShellWidget.cpp` und `PaxAppShellWidget.h`:
  - Planeteninspektor: Prognosezeile(n) im Angriffsbereich, abhängig von
    `FleetSelection`, Zielsystem und Sichtbarkeit; keine Berechnung pro Frame
    ohne Bedarf.
  - `AskAutoResolveBattle`: Bestätigungstext um die Auto-Auflösungsprognose
    ergänzen; Vorschau beim Öffnen des Dialogs einmal berechnen und im
    Dialogzustand halten.
  - Keine neuen Schaltflächen und keine neue Befehlsart.
- `PaxGame/Private/PaxUiTheme.cpp`: Texte für Risikoklassen, Zeilen
  „Eigene Schiffe“, „Erkannte Gegner“, „Planetenverteidigung“,
  „Erwarteter Sieger“ und „Prognose (Kopie)“ auf Deutsch/Englisch.
- Tests: `PaxTests/PaxNextFeaturesTests.cpp` oder eine eigene
  `PaxBattleForecastTests.cpp`, `PaxTests/PaxSpecAcceptanceTests.cpp`
  (AutoResolve-UI), `PaxTests/PaxCampaignSessionTests.cpp` (Clientansicht).

### Auswirkung auf den Spielstand

- **Keine Formatänderung, kein neues Feld, keine Migration.** Die Vorschau
  ist ein abgeleiteter Wert und wird nicht serialisiert.
- `PreviewAssaultForecast` und `PreviewAutoResolveBattle` sind `const` und
  dürfen weder `State`, `StateHash` noch Ereignisse, RNG oder den Tick-Zähler
  verändern. Die Auto-Auflösungsvorschau arbeitet ausschließlich auf einer
  Kopie und ist durch `MaxBattleDurationTicks` begrenzt.
- Alte Spielstände, Format 22 und Format 23 werden gleich behandelt; es gibt
  keine neue Profilprüfung. Die Vorschau muss auch mit deaktiviertem
  Nebel (`GalaxyFogOfWarVersion==0`) und mit aktivem Nebel funktionieren.

### Auswirkung auf LAN

- **Keine neue RPC, kein neuer Befehl, keine Wire-Erweiterung.** Die
  Vorschau ist eine lokale, lesende Berechnung auf dem jeweils synchronisierten
  Zustand.
- Host und Client mit gleichem Zustand müssen dieselben Zahlen und dieselbe
  Auto-Auflösungsprognose liefern. Die tatsächliche Auflösung bleibt ein
  autoritativer `AutoResolve`-Befehl des Hosts; die Vorschau ersetzt ihn nicht.
- Im LAN-Test wird geprüft, dass die Vorschau auf Client und Host bei gleichem
  Snapshot übereinstimmt und dass ihre Berechnung den Clientzustand nicht
  verändert. Ein neuer Live-LAN-Schritt ist nicht erforderlich, weil kein
  neuer Befehl entsteht.

### Testplan

- **Zustandsfreiheit:** `StateHash`, Tick, Ereignisliste, `NextEventSequence`
  und `State.Jobs` sind vor und nach beiden Vorschauen identisch; auch
  mehrfaches Aufrufen ändert nichts. Die Auto-Auflösungsvorschau erzeugt keine
  Live-Ereignisse.
- **Sichtbarkeit:** Bei aktivem Nebel werden nicht entdeckte Systeme und
  `CanDetectGalaxyShip==false`-Kontakte nicht in Anzahl oder Summen gezählt.
  Ein entdeckter Kontakt erhöht die erkannte Gegnerseite; eigene Schiffe
  außerhalb der Auswahl werden nicht mitgerechnet. Die Vorschau verrät keine
  verdeckten Flotten oder deren Anzahl.
- **Plausibilität:** Leere Auswahl oder unbekanntes Ziel liefert „unbekannt“;
  eine stärkere eigene Auswahl verschlechtert die Risikoklasse nicht; mehr
  erkannte Gegner oder höhere Planetenverteidigung verbessert sie nicht;
  Waffen-, Schild- und Hüllenwerte stammen aus den installierten Modulen und
  gültigen Designrevisionen.
- **Auto-Auflösung:** Auf einem kontrollierten Gefecht stimmen Sieger,
  verbliebene Schiffe und kumulierter Hüllenverlust der Vorschau mit der
  anschließend ausgeführten `AutoResolveBattle`-Auflösung überein (gleiche
  deterministische Kopie). Für ungültige/beendete Gefechte oder fehlende
  Teilnahme liefert die Vorschau einen leeren/ungültigen Zustand, während der
  echte Befehl weiterhin seine bisherigen Fehler liefert.
- **Planetenangriff:** Eigene Auswahl gegen sichtbare Verteidiger und
  Planetenverteidigung; Schiffe im Transit werden nicht als sofort verfügbar
  gezählt; ein Angriff auf ein nicht entdecktes System zeigt keine versteckten
  Daten.
- **UI:** `Pax.Spec.UI.AutoResolve` prüft, dass der Bestätigungsdialog die
  Prognose anzeigt und der bestätigte Befehl weiterhin genau einmal
  `AutoResolve` sendet. Ein Planeteninspektortest prüft die Anzeige mit/ohne
  Auswahl und mit/ohne sichtbaren Kontakt sowie unveränderten `StateHash` nach
  dem Neuaufbau der Ansicht.
- **LAN:** Client- und Host-Vorschau sind bei gleichem synchronisiertem Zustand
  gleich; die Vorschau auf dem Client verändert dessen Zustand nicht.
- **Regression:** `Pax.Spec.Combat.AutoResolve`, `Pax.Spec.UI.AutoResolve` und
  die bestehenden Entwurfsvergleichstests bleiben unverändert grün.

---

## Empfohlene Reihenfolge der späteren Umsetzung

1. **Autobau-Schwerpunkt:** kleinster Eingriff, sofort sichtbarer Nutzen für
   die bestehende Automatik.
2. **Werftreparatur:** nutzt die vorhandene Auftrags-/Storno-Logik und schließt
   die größte Lücke bei der Flottenpflege.
3. **Gefechtsprognose:** keine Save-/LAN-Änderung, aber neuer lesender
   Rechenpfad und UI-Anbindung; daher zuletzt.

Alle drei Punkte bleiben bis zu einer ausdrücklichen Umsetzungsanweisung
unverändert als Konzept bestehen.
