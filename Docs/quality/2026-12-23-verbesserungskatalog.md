# Verbesserungskatalog: Gameplay, Look & Feel und Spielspaß

Stand: 23. Dezember 2026

Dieser Katalog bewertet den aktuellen Quellstand **einschließlich** der neuen
Bauwarteschlange, des Auftragsstornos mit anteiliger Erstattung und des
optionalen Kolonie-Autobaus (Save-Format 22). Er ist eine Planungsgrundlage:
Alle Vorschläge sind **nicht umgesetzt**, und der Quellcode wurde für dieses
Dokument nicht geändert. Die drei Top-3-Vorschläge sind im
[Umsetzungskonzept Top 3](2026-12-23-umsetzungskonzept-top3.md) mit Dateien,
Spielstand-/LAN-Auswirkungen und Testplan konkretisiert.

Die Empfehlungen stammen aus einer Prüfung von Simulation, Kampagnen-UI,
Netzwerkpfad, Speicherformat und vorhandenen Qualitätsberichten. Jede Aussage
zum Ist-Zustand ist mit Dateien oder Symbolen belegt. Die Reihenfolge folgt dem
Verhältnis aus erwartetem Nutzen und grobem Aufwand; die drei stärksten
Kandidaten sind ausdrücklich als **Top 3** markiert.

Aufwandsskala (inklusive Save-/LAN-Kompatibilität und Tests):

- **S:** kleine, klar abgegrenzte Änderung
- **M:** mittlere Änderung mit mehreren Systemen oder Formatpflege
- **L:** größere Änderung mit Balance-, Inhalts- oder mehreren UI-Pfaden

## Rangfolge auf einen Blick

| Rang | Empfehlung | Bereich | Aufwand | Kernnutzen |
| --- | --- | --- | --- | --- |
| **1 (Top 3)** | Autobau-Schwerpunkt pro Kolonie | Gameplay / Spielspaß | S–M | Automatik folgt der eigenen Strategie statt einer festen Reihenfolge |
| **2 (Top 3)** | Bezahlte Werftreparatur für Schiffe | Gameplay | M | Beschädigte Schiffe werden mit Ressourcen und Zeit wieder einsatzfähig |
| **3 (Top 3)** | Gefechtsprognose vor Angriff und Auto-Auflösung | Gameplay / Look & Feel | M–L | Angriffe und Auto-Auflösung werden zu informierten Entscheidungen |
| 4 | Mehr und lageabhängige Entscheidungsereignisse | Spielspaß | M | Mittel- und Endspiel bleiben abwechslungsreich und reagieren auf die Lage |
| 5 | Rivalen-Diplomatie mit echter Kriegsgefahr | Gameplay / Spielspaß | M | Verträge bleiben wertvoll, weil der Rivale sie auch aufkündigen kann |
| 6 | Föderations-Partieziel | Gameplay / Spielspaß | M–L | Diplomatie wird zu einem eigenen, friedlichen Siegweg |
| 7 | Warteschlange umsortieren und Gesamtaufwand zeigen | Gameplay | S | Umplanen ohne Storno und Neuanlage; Gesamtkosten und -dauer auf einen Blick |
| 8 | Farbenblind-Modus mit farbunabhängigen Markern | Look & Feel | M | Informationen bleiben auch ohne Farbunterscheidung lesbar |

---

## 1. TOP 3 — Autobau-Schwerpunkt pro Kolonie

**Bereich:** Gameplay / Spielspaß  
**Aufwand:** S–M

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaignEconomy.cpp`: `ChooseAutoBuildBuilding` wählt strikt
  nach der festen Präfixreihenfolge `pb_kraft_`, `pb_mine_`, `pb_labor_`,
  `pb_farm_`, `pb_wohn_`, danach nach Katalogreihenfolge.
- `Source/PaxSim/FPaxCampaign.h`: `FPaxCampaignPlanet` speichert nur
  `bAutoBuild`; der Befehl `ColonyAutoBuild` kennt nur „an/aus“.
- `Source/PaxSim/FPaxCampaignCodec.cpp`: Format 22 speichert nur das Bool-Feld.
- `Source/PaxGame/Private/PaxAppShellWidget.cpp`: `BuildPlanet` bietet genau
  einen Umschalter „Kolonie-Autobau: AN/AUS“.
- `Source/PaxGame/Private/PaxCampaignNetworking.cpp`: `ColonyAutoBuild` ist als
  LAN-Befehl freigegeben.

**Beleg im Code:** Der Autobau startet sofort, nach jedem
Gebäudeabschluss und alle `EconomyPeriodTicks` (50 Ticks), solange kein
Bauauftrag auf dem Planeten läuft. Welche Anlage er wählt, ist derzeit nicht
steuerbar. Ein Spieler, der eine Forschungskolonie oder eine Werftkolonie
ausbauen will, kann nur den Autobau abschalten und manuell bauen.

**Erwarteter Spieler-Effekt:** Der Spieler wählt je Kolonie einen einfachen
Schwerpunkt, zum Beispiel „Ausgewogen“, „Energie“, „Forschung“, „Industrie“
oder „Werft“. Der Autobau bevorzugt dann passende Gebäudelinien und fällt nur
auf die übrigen Angebote zurück, wenn keine passende Anlage verfügbar oder
bezahlbar ist. Automatisierte Kolonien verbrauchen weniger unerwünschte
Ressourcen, und der Spieler kann mehrere Kolonien guten Gewissens dem Autobau
überlassen.

**Warum Rang 1:** Die Änderung setzt direkt auf der gerade gelieferten Funktion
auf. Sie benötigt kein neues Subsystem und ändert nur die bereits vorhandene
deterministische Auswahl sowie ein kleines gespeichertes Feld. Der Aufwand ist
klein, der Gewinn für Vertrauen und Steuerbarkeit der Automatik dagegen groß.
Deshalb hat dieser Punkt das beste Nutzen-/Aufwand-Verhältnis.

**Grobe Umsetzung:** Gespeicherten Schwerpunkt pro Planet ergänzen (Save-Format
23 mit Abwärtskompatibilität), `ChooseAutoBuildBuilding` nach Schwerpunkt
priorisieren, `ColonyAutoBuild` oder einen Folge-Befehl im LAN-Wire-Pfad
erweitern, eine kompakte Schwerpunkt-Auswahl in den Planeteninspektor einbauen
und Save-/LAN-/Legacy-Tests ergänzen. Abgrenzung: Der Autobau selbst ist
bereits umgesetzt; die steuerbare Priorität ist es nicht.

---

## 2. TOP 3 — Bezahlte Werftreparatur für Schiffe

**Bereich:** Gameplay  
**Aufwand:** M

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaign.cpp`: `CanShip`/`DoShip` und `CanRefit`/`DoRefit`
  decken Neubau und Entwurfswechsel ab. `CanRefit` verlangt denselben Rumpf und
  einen anderen Entwurf; eine reine Hüllenreparatur gibt es nicht.
- `Source/PaxSim/FPaxCampaignAbilities.cpp`: Fähigkeit 8017 „Feldreparatur“
  repariert ein Drittel der Maximalhülle, benötigt die Forschung
  `feldreparatur` und unterliegt der gemeinsamen Abklingzeit
  `Empire->AbilityReadyTick`. Passive Reparatur in `AdvanceAbilities` gibt es
  nur mit `selbstreparatur` oder `feldreparatur`.
- `Source/PaxSim/FPaxCampaignEvents.cpp`: Einige Entscheidungsereignisse
  reparieren Schiffe über `RepairHull`.
- `Source/PaxGame/Private/PaxShipyardScreen.cpp`: Die Werftansicht bietet
  „Schiff bauen“ und „Umrüsten“, aber keinen Reparaturbefehl.
- `Source/PaxGame/Private/PaxCampaignBriefing.cpp`: Der Lagebericht warnt bereits
  vor beschädigten eigenen Schiffen.
- Außerdem betroffen: `FPaxCampaignJob`, `FPaxCampaignCodec.cpp`,
  `PaxCampaignNetworking.cpp`, `PaxUiTheme.cpp`.

**Beleg im Code:** Hüllenschaden bleibt nach einem Gefecht bestehen. Außer der
genannten strategischen Fähigkeit (mit globaler Abklingzeit und Forschungs-
voraussetzung), seltener Ereignisreparatur und passiver Selbstreparaturforschung
gibt es keinen Weg, ein Schiff in einer eigenen Werft planbar zu reparieren.
Ein Refit stellt ebenfalls keine Hülle wieder her.

**Erwarteter Spieler-Effekt:** Beschädigte Schiffe können an einer eigenen
Werft gegen Energie/Legierungen und Bauzeit instand gesetzt werden. Der
Reparaturbetrag hängt sinnvoll vom fehlenden Hüllenanteil ab, belegt einen
Werftplatz und ist wie andere Aufträge stornierbar. Damit werden Veteranen nach
harten Gefechten wieder einsatzfähig, Gefechtsverluste bleiben spürbar, und
Ressourcen erhalten einen neuen langfristigen Verwendungszweck.

**Warum Rang 2:** Schiffe sind zentrale, teure und emotional aufgeladene
Einheiten; die vorhandene Warnung vor beschädigten Schiffen zeigt bereits einen
Bedarf, aber keine planbare Antwort darauf. Die Reparatur nutzt die bestehende
Auftrags-, Werftplatz-, Storno- und Erstattungslogik und stärkt damit auch die
gerade gelieferten Verwaltungsfunktionen. Der Aufwand ist mittel, weil Job-Typ,
Speicherung, LAN-Freigabe und UI gemeinsam gepflegt werden müssen.

**Grobe Umsetzung:** Neuen Auftragstyp „Reparatur“ mit geplanten Kosten und
Dauer proportional zum fehlenden Hüllenanteil ergänzen, `CancelJob` und
anteilige Erstattung mitnutzen, Save-Format und LAN-Wire erweitern, in der
Werft einen Reparaturknopf je beschädigtem eigenen Schiff anzeigen und
Tests für Kosten, Dauer, Storno, Save/Load und LAN ergänzen. Abgrenzung:
Feldreparatur und Ereignisreparatur existieren, eine Werftreparatur nicht.

---

## 3. TOP 3 — Gefechtsprognose vor Angriff und Auto-Auflösung

**Bereich:** Gameplay / Look & Feel  
**Aufwand:** M–L

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaign.cpp`: `EstimateDesignCombat` berechnet eine
  Hüllen-/Schild-/Trefferwertung für ein Entwurfsduell.
- `Source/PaxGame/Private/PaxCombatFeedbackScreen.cpp`: Die einzige sichtbare
  Verwendung dieses Schätzers liegt im Entwurfsvergleich der Werft. Ein
  aggregierter Vergleich für ein anstehendes Gefecht fehlt.
- `Source/PaxSim/FPaxCampaign.h`: `FPaxAiBorderReport` enthält
  `OwnStrength`/`TargetStrength`, wird aber für die KI-Grenzanzeige verwendet.
- `Source/PaxGame/Private/PaxAiBorderScreen.cpp` und `PaxAiBorderFocus.cpp`:
  Diese Stärkewerte erscheinen nur im KI-Lagebild, nicht als Vorhersage für den
  Spieler vor einem Angriff.
- `Source/PaxGame/Private/PaxAppShellWidget.cpp`: Der Planeteninspektor bietet
  Belagern, Einzelsalve, Landen und Angriff stoppen; die Auto-Auflösung bestätigt
  nur das Regelverfahren. Eine Kräfte- oder Verlustprognose fehlt an beiden
  Stellen.

**Beleg im Code:** Der Spieler kann ein Gefecht starten, eine Belagerung
beginnen oder „Gefecht automatisch auflösen“ wählen, ohne vorher zu sehen, wie
stark die erkannten Verteidiger im Vergleich zur eigenen Auswahl sind. Die
Kampfregeln und der deterministische Auto-Auflösungspfad sind vorhanden, aber
die Information über den zu erwartenden Ausgang fehlt vor der Entscheidung.

**Erwarteter Spieler-Effekt:** Vor einem Angriff oder einer Auto-Auflösung
zeigt die Oberfläche einen nachvollziehbaren Kräftevergleich: eigene und
erkannte Schiffe, Hüllen-/Schildsummen, Waffenfamilien und einen Risikohinweis
(„ausgeglichen“, „Unterzahl“, „starke Verteidigung“). So werden Angriffe und
die sofortige Auflösung zu informierten Entscheidungen; Aufklärung und
Flottenzusammenstellung gewinnen an Bedeutung.

**Warum Rang 3:** Fehlende Vorabinformation ist bei teuren Flotten ein direkter
Frustfaktor. Die vorhandenen Kampf- und Entwurfsmodelle lassen sich
wiederverwenden, sodass der Nutzen hoch ist. Der Aufwand liegt über den ersten
beiden Punkten, weil eine Aggregation über mehrere Schiffe, Taktiken und
planetare Verteidigung nötig ist und die Vorschau nachweislich zustandsfrei
bleiben muss (kein Einfluss auf Save, Hash oder RNG).

**Grobe Umsetzung:** Eine lesende Prognosefunktion ergänzen, die entweder die
vorhandenen Waffen-/Hüllenprofile aggregiert oder eine Kopie des Gefechts
deterministisch durchrechnet, ohne den echten Kampagnenzustand zu verändern.
Die Ausgabe als kompakte Risikoeinschätzung mit sichtbaren Annahmen im
Zielsystem-/Planetenpanel und im Bestätigungsdialog der Auto-Auflösung zeigen.
Tests müssen Zustandshash vor/nach der Vorschau sowie die Übereinstimmung der
Einschätzung mit dem tatsächlichen Ausgang in klar definierten Fällen prüfen.
Abgrenzung: Der Entwurfsvergleich und der Live-Gefechtsstatus existieren; eine
Prognose für das ganze anstehende Gefecht nicht.

---

## 4. Mehr und lageabhängige Entscheidungsereignisse

**Bereich:** Spielspaß  
**Aufwand:** M

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaignEvents.cpp`: `DecisionEventDefinitions` enthält
  genau zwölf feste Ereignisse mit den IDs 1 bis 12.
- `FPaxCampaign::AdvanceDecisionEvents`: Die Ereignis-ID ist
  `DecisionEvents.size() + 1`; nach dem zwölften Ereignis greift
  `State.DecisionEvents.size() >= MaxDecisionEvents` und es kommen keine
  weiteren Ereignisse. Die Reihenfolge ist für jede Partie gleich, nur die
  Zeitpunkte hängen vom Seed ab.
- `Source/PaxSim/FPaxCampaign.h`: `MaxDecisionEvents = 12`,
  `DecisionEventFirstTick = 300`, `DecisionEventFirstTickSpread = 200`,
  `DecisionEventMinGapTicks = 1200`, `DecisionEventGapSpreadTicks = 800`.
- `Source/PaxGame/Private/PaxAppShellWidget.cpp` und
  `Source/PaxGame/Private/PaxDecisionEventScreen.cpp`: Ereigniskarte und Panel
  sind bereits vorhanden.
- `Source/PaxSim/FPaxCampaignCodec.cpp`: Format 21 prüft den Ereignisplan streng.

**Beleg im Code:** Bei durchschnittlichem Abstand von etwa 120 bis 200
Simulationssekunden sind die zwölf Ereignisse nach grob 30 bis 35 simulierten
Minuten verbraucht. Der Forschungs-Sieg benötigt laut Kommentar in
`FPaxCampaign.h` etwa 65 Minuten. Danach bleibt die Ereignisquelle für den Rest
der Partie stumm. Außerdem sind alle Ereignisse unbedingt: Sie reagieren nicht
auf Nahrungsmangel, Unruhe, Krieg, neue Kolonien oder eine bestehende
Föderation.

**Erwarteter Spieler-Effekt:** Ein größerer, deterministischer Ereignisvorrat mit
wiederholbaren und lageabhängigen Ereignissen hält das Mittel- und Endspiel
lebendig. Spieler treffen Entscheidungen, die zu ihrer tatsächlichen Lage
passen; verschiedene Partien und Völker erleben unterschiedliche Ereignisfolgen.

**Warum Rang 4:** Das vorhandene Ereignissystem ist bereits im Spiel verankert
und benötigt keine neue Oberfläche. Zusätzliche Inhalte und Bedingungen bringen
viel Spielspaß pro Aufwand. Der Punkt liegt hinter den Top 3, weil er stärker
Inhalt und Validierungslogik erweitert als eine bestehende Kernlücke zu
schließen.

**Grobe Umsetzung:** Ereignisdefinitionen um Bedingungen (Ressourcen, Unruhe,
Beziehung, Kolonien, Krieg/Frieden) und Wiederholungssperren erweitern, eine
deterministische Auswahl aus einem Pool mit Seed und Cursor speichern und die
strengen Formatprüfungen sowie die bestehenden Ereigniskarten-Tests anpassen.
Für alte Spielstände muss das bisherige Verhalten erhalten bleiben oder sauber
migriert werden.

---

## 5. Rivalen-Diplomatie mit echter Kriegsgefahr

**Bereich:** Gameplay / Spielspaß  
**Aufwand:** M

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaignAbilities.cpp`: `AdvanceAiDiplomacy` sagt im
  Kommentar ausdrücklich: „The rival never declares war on its own.“ Die KI
  bietet Verträge an, handelt und sendet Geschenke, erklärt aber nie Krieg.
- `Source/PaxSim/FPaxCampaign.h`: `FPaxCampaignRelation` kennt die Stufen Krieg,
  Kontakt, Handelsvertrag, Bündnis und Föderation; `DeclareWar` (8014) ist ein
  Befehl.
- `Docs/quality/2026-12-21-rang3-rivale.md`: Dokumentiert dieselbe Regel und
  den Testwert „0 Kriegserklärungen“ für die Rekruten-KI.

**Beleg im Code:** Der Rivale beginnt im Krieg, kann aber nach einem Kontakt-
oder Handelsabkommen nie wieder von sich aus den Krieg erklären. Die Beziehung
fällt durch Spielerentscheidungen oder Ereignisse, die KI reagiert darauf aber
nicht mit einer Eskalation. Damit wird ein einmal geschlossener Frieden zu einer
dauerhaften Absicherung, unabhängig von Schwierigkeit und Machtverhältnis.

**Erwarteter Spieler-Effekt:** Auf höheren Schwierigkeiten kann der Rivale bei
einem Beziehungsbruch, deutlicher eigener Schwäche oder einem Zielkonflikt
Krieg erklären. Eine klare Vorwarnung und nachvollziehbare Bedingungen sorgen
dafür, dass Diplomatie Pflege braucht und Verträge wertvoll bleiben. Die
Rekruten-Stufe kann weiterhin defensiv bleiben.

**Warum Rang 5:** Die Änderung macht aus der vorhandenen Diplomatie ein
strategisches Druckmittel und erhöht die Spannung im Mittelspiel. Sie ist
etwas aufwendiger als reine Inhaltserweiterungen, weil bestehende KI-Tests und
die dokumentierte Balance angepasst werden müssen. Deshalb steht sie hinter den
Top 3 und dem reinen Ereignisausbau.

**Grobe Umsetzung:** Deterministische Eskalationsregeln je Schwierigkeitsstufe
ergänzen (zum Beispiel Beziehung unter Schwelle, gebrochene Verträge oder
militärische Überlegenheit), vor der Kriegserklärung eine sichtbare Warnung mit
Frist setzen und die KI über den vorhandenen `DeclareWar`-Pfad handeln lassen.
Die bestehenden Diplomatie- und KI-Matrix-Tests um Frieden, Ultimatum und
Kriegserklärung erweitern.

---

## 6. Föderations-Partieziel

**Bereich:** Gameplay / Spielspaß  
**Aufwand:** M–L

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaign.h`: `EPaxCampaignGoal` kennt nur `Free`,
  `Supremacy`, `Research` und `Economy`.
- `Source/PaxSim/FPaxCampaign.cpp`: `EvaluateGoalProgress` behandelt genau diese
  drei Siegziele; `Free` bleibt Endlosspiel.
- `Source/PaxSim/FPaxCampaignAbilities.cpp`: Die Diplomatie besitzt bereits
  Kontakt, Handelsvertrag, Bündnis und Föderation mit festen Schwellen sowie
  Technologie- und Rohstoffhandel.
- `Source/PaxGame/Private/PaxCampaignGoal.cpp`: Namen, Beschreibungen,
  Fortschritt und Warnstufen der Ziele liegen hier.
- `Source/PaxGame/Public/PaxGameUserSettings.h` und
  `Source/PaxGame/Private/PaxAppShellWidget.cpp`: Die Spielziele sind auf
  0–3 begrenzt; Zielauswahl, Zielstreifen, Lagebericht und Abschlussdialog
  müssen den neuen Wert kennen.

**Beleg im Code:** Die Föderationsstufe ist erreichbar und schaltet
Technologieteilung frei. Kein Siegziel und kein Abschlussgrund verwendet sie
jedoch. Ein Spieler, der friedlich und diplomatisch spielt, kann die Partie
damit nicht gewinnen; `Free` endet nur durch Ausschaltung.

**Erwarteter Spieler-Effekt:** Ein fünftes Partieziel belohnt Aufbau und
Diplomatie. Der Rivale verfolgt es entsprechend der Schwierigkeit ebenfalls,
sodass ein Wettlauf um Vertrauen, Geschenke, Handel und Stabilität entsteht.
Damit werden vorhandene Diplomatie-Fähigkeiten zu einem eigenen Spielweg statt
zu einem reinen Werkzeug für Technologie und Handel.

**Warum Rang 6:** Ein eigenes Siegziel erhöht Wiederspielwert und die Breite
des Spiels erheblich. Der Aufwand ist jedoch größer als bei den oberen Punkten,
weil Save-Format, Ziel-UI, KI-Zielstreben, Warnstufen und Abschlusslogik
gemeinsam erweitert werden müssen. Außerdem ist die Beziehung symmetrisch:
Das Ziel braucht einen zusätzlichen, asymmetrischen Fortschritt (zum Beispiel
eine gehaltene Föderation über eine feste Tickdauer plus Stabilitäts- oder
Einflussanteil), damit nicht beide Reiche gleichzeitig gewinnen.

**Grobe Umsetzung:** Neues Ziel „Föderation“ mit klarer, im UI erklärter
Fortschrittsformel ergänzen, Zielwert in Einstellungen und Setup-Validierung
erweitern, Zielstreifen, Beschreibung, Warnungen, Abschlussdialog und
KI-Zielverfolgung anbinden und für alle Ziele Save/Load- sowie Fortschritts-
tests ergänzen. Abgrenzung: Die Föderation als Vertrag existiert; ein Siegweg
über sie nicht.

---

## 7. Warteschlange umsortieren und Gesamtaufwand zeigen

**Bereich:** Gameplay  
**Aufwand:** S

**Betroffene Dateien und Systeme**

- `Source/PaxSim/FPaxCampaign.cpp`: `DoBuilding` hängt neue Aufträge an
  `State.Jobs` an; `AdvanceOneTick` bearbeitet Bauaufträge in dieser
  Reihenfolge und überspringt weitere Bauaufträge desselben Planeten, solange
  der erste läuft. `CancelJob` entfernt Aufträge, ein Umsortierbefehl fehlt.
- `Source/PaxSim/FPaxCampaign.h`: `EPaxCampaignCommandKind` enthält keinen
  Befehl zum Verschieben eines Auftrags.
- `Source/PaxGame/Private/PaxAppShellWidget.cpp`: `RefreshPlanetJobs` zeigt die
  Aufträge in Listenreihenfolge und bietet nur „Auftrag stornieren“.
- `Source/PaxGame/Private/PaxShipyardScreen.cpp`: Die Werft listet Aufträge mit
  Restzeit, aber ohne Gesamtdauer oder Gesamtkosten der Warteschlange.

**Beleg im Code:** Die Reihenfolge im `State.Jobs`-Vektor bestimmt, welcher
Warteschlangenauftrag nach dem aktiven Auftrag beginnt. Diese Reihenfolge lässt
sich derzeit nur durch Storno und erneutes Einreihen ändern. Bei wartenden
Aufträgen ist das wegen der vollständigen Erstattung möglich, kostet aber
mehrere Klicks und verliert die gewählte Planung aus den Augen.

**Erwarteter Spieler-Effekt:** Der Spieler kann wartende Bauaufträge mit
„nach oben/unten“ neu priorisieren, ohne sie zu löschen und neu zu buchen.
Zusätzlich zeigt die Planeten- oder Werftübersicht die verbleibende
Gesamtbauzeit und die noch gebundenen Ressourcen der Warteschlange. Das senkt
Mikromanagement, besonders nach neuen Forschungserfolgen oder einem Angriff.

**Warum Rang 7:** Der Eingriff ist klein und nutzt die vorhandene Job-Liste,
die bereits gespeicherten Kosten und die Storno-Erstattung. Der Nutzen ist
klar, aber geringer als bei den großen Systemlücken, weil Storno und Neuanlage
bei wartenden Aufträgen heute schon ohne Ressourcenverlust möglich sind. Es ist
trotzdem kein reines Kosmetikthema, weil die Reihenfolge bestimmt, welche
Anlage zuerst fertig wird.

**Grobe Umsetzung:** Befehl zum Verschieben eines wartenden Bauauftrags nach
oben/unten (nur innerhalb desselben Planeten, nur vor dem aktiven Auftrag)
ergänzen, im LAN-Wire freigeben, Schaltflächen in `RefreshPlanetJobs` anbinden
und die Summen aus Restticks und gespeicherten `PaidCost`-Werten anzeigen.
Abgrenzung: Warteschlange, Storno und Erstattung sind vorhanden; Umsortieren
und Gesamtübersicht nicht.

---

## 8. Farbenblind-Modus mit farbunabhängigen Markern

**Bereich:** Look & Feel  
**Aufwand:** M

**Betroffene Dateien und Systeme**

- `Source/PaxGame/Public/PaxGameUserSettings.h` und
  `Source/PaxGame/Private/PaxGameUserSettings.cpp`: Vorhanden sind unter
  anderem `InterfaceTheme`, Textgröße, reduzierte Menübewegung, Kampf-Effekte,
  Haptik und Audio; eine Einstellung für Farbenblindheit oder eine alternative
  Informationspalette fehlt.
- `Source/PaxGame/Private/PaxUiTheme.cpp`: `MetricColors` ordnet jedem
  Messwert eine Farbe zu; die beiden Themes (`FleetConsole`, `ImperialAtlas`)
  sind Gestaltungsvarianten, keine Farbenblind-Paletten.
- `Source/PaxGame/Private/PaxUiStyle.cpp`: `FactionColor` unterscheidet
  Fraktionen über Farbe; `PassesContrast` prüft bereits Kontrastverhältnisse.
- `Source/PaxGame/Private/PaxTacticalRadarWidget.cpp`,
  `PaxFleetGlyphsActor.cpp` und `PaxCampaignVisualMarkers.cpp`: Karte, Radar
  und Flottenmarker transportieren Besitz-, Gegner- und Statusinformationen
  sichtbar auch über Farbe.

**Beleg im Code:** Es gibt keinen Farbenblind-Modus. Gleichzeitig sind viele
wichtige Zustände farbcodiert: Ressourcen, Unruhe, Verteidigung, eigene und
feindliche Marker, Flotten und taktische Kontakte. Einige Stellen ergänzen
bereits Text oder Formen, andere verlassen sich auf den Farbunterschied.

**Erwarteter Spieler-Effekt:** Eine Farbenblind-Palette mit ausreichend
Kontrast sowie zusätzliche Form-, Muster- oder Symbolunterscheidung für
Besitz, Feindschaft, Ressourcen und Status machen das Spiel für mehr Spieler
lesbar und verbessern die Erkennbarkeit auch bei schlechten Displays oder
starker Beleuchtung.

**Warum Rang 8:** Barrierefreiheit und klare Informationskodierung sind wichtig
für die Qualität des Look & Feel. Der Aufwand ist mittel, weil mehrere
Darstellungspfade und Kontrasttests betroffen sind; der Nutzen ist stark, aber
auf einen Teil der Spielerschaft bezogen. Deshalb steht der Punkt hinter den
gameplay-nahen Systemlücken, ist aber mehr als Kosmetik, weil Farbe derzeit
einen Informationsträger ersetzt.

**Grobe Umsetzung:** Neue Einstellung „Farbenblind-Palette“ (zum Beispiel
Deuteranopie/Protanopie-taugliche Variante) in den Optionen ergänzen, eine
Palette mit dem vorhandenen `PassesContrast`-Gate prüfen und Karten-, Radar-,
Flotten- und Statusmarker um Formen oder Muster erweitern. Tests sollten
Kontrastwerte, die Sichtbarkeit der Marker in beiden Paletten und die
Bedienbarkeit der Option prüfen.

---

## Bereits geprüfte und deshalb nicht aufgenommene Funktionen

Folgende naheliegende Vorschläge sind im aktuellen Stand bereits umgesetzt und
wurden daher bewusst nicht in die Rangfolge aufgenommen:

- Bauwarteschlange, Auftragsstorno mit anteiliger Erstattung und
  Kolonie-Autobau (Save-Format 22, LAN-fähig).
- Forschungsziel-Planer und geordnete Forschungsziel-Warteschlange.
- Autosave mit Rotation, manuelle Slots sowie Export/Import von Spielständen.
- Schnellzugriff, Planetenverzeichnis, Flotten-Gruppentasten und Auto-Erkundung.
- Grenzsektor-Krise, Freihafen-Handelskorridor, Entscheidungsereignisse,
  Bergungssignal sowie Partieziele mit Rivalenwarnung.
- Bestehende Kampfberichte, Entwurfsvergleich, adaptive Musik, Audio-Busse,
  Textgröße, reduzierte Menübewegung und zwei Interface-Themes.

Diese Liste ist kein vollständiger Funktionstest, sondern grenzt die
Empfehlungen gegen den geprüften Quellstand ab.
