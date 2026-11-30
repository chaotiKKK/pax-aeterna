# Forschungsregeln und Einbindung in die Kampagne

Diese Seite trennt die Originaldaten von den Spielregeln, die der Katalog offenlässt. Maßgeblich ist der im Projekt eingefrorene Katalog unter `Data/ResearchCatalog`, nicht ein während der Umsetzung weiter verändertes externes Verzeichnis. Der aktuelle Integrationsstand verwendet 270 Forschungsprojekte, 147 Gebäude, 57 Rümpfe, 198 Statistiken, 16 Modulgrundtypen und drei Bauweisen. Die vollständige Kennung ist `f34010c2abaccc671df14a2ba2998649b770d0fe40f2e77e0f9e3a6248a145e8`.

## Autorität, Profile und Speicherstände

Die Simulation besitzt Forschung, Kosten, Aufträge und Freischaltungen. UI und Netzwerk liefern ausschließlich Befehle; eine lokale Anzeige kann keine Freischaltung erzeugen. Die ursprünglichen neun Technologien und ihre alten Gebäude, Rümpfe und Module bleiben im Legacy-Regelprofil unverändert erhalten. Neue Partien verwenden das erweiterte Profil. Die getrennten ID-Bereiche verhindern, dass beispielsweise ein alter Vier-Slot-Kreuzer nachträglich zu einem neuen Neun-Slot-Kreuzer umgedeutet wird.

Format 3 speichert neue Felder einschließlich Bauweise, Forschungsbruchteilen, angefangenen Projekten, Flotten und Diplomatie. Die tatsächlichen älteren Formate 1 und 2 werden weiterhin gelesen. Für Format 2 liegt ein unverändert aus einem früheren nativen Test extrahiertes Fixture vor. Ein erweiterter Spielstand mit einer anderen Katalogkennung wird verständlich abgelehnt. Der unveröffentlichte Katalogstand mit 238 Projekten wird nicht still auf die veränderten Werte des aktuellen Katalogs umgerechnet.

Die eigene Bauweise wird beim Start gewählt: terranisch, organisch oder kristallin. Das zweite Reich erhält zunächst die nächste Bauweise im Kreis. Beide Werte werden gespeichert. Rassenmerkmale wie Concordias Wissenschaftsbonus sind davon unabhängig. Forschungslinien, Gebäude und Rümpfe mit einem ausdrücklichen `RaceKey` sind nur für das entsprechende Reich verfügbar. Gemeinsame Projekte bleiben gemeinsam. Gekaperte Schiffe erhalten keine freie Nachbaulizenz für fremde Rümpfe und Technologien.

## Forschungszeit und Wirkungen

Ein Simulationsschritt dauert 0,25 Sekunden. Die Laborausgabe wird in Hundertstel-FP pro Spielminute berechnet; 24.000 Arbeitseinheiten entsprechen einem FP. Dadurch bleiben beispielsweise die 12 FP pro Minute eines terranischen Concordia-Startlabors auch bei kleinen Tickpaketen exakt. Projektwechsel, Unterbrechung und Abbruch behalten die bereits geleistete Arbeit. Ein Reich konzentriert seine Ausgabe auf ein aktives Projekt. Ohne aktives Projekt entsteht kein frei angesammelter Forschungsvorrat. Überschuss beim Abschluss erzeugt keinen unbeauftragten Folgeauftrag.

Kosten stammen aus der ursprünglichen Formel und werden zunächst auf fünf FP gerundet. Ein vorhandener Projektkostenbonus reduziert die tatsächliche Zielarbeit; der Katalog zeigt weiterhin die ursprünglichen Basiskosten. Projektfortschritt und ETA beziehen sich auf die tatsächlichen Kosten. Eine gesetzte Spielpause stoppt sämtliche Tickarbeit; ein Tempowechsel ändert die Zahl simulierter Ticks pro realer Sekunde.

Pro Statistik und Forschungslinie gilt die höchste erforschte Stufe, die den Schlüssel tatsächlich setzt. Eine höhere Stufe ohne diesen Schlüssel löscht ihn nicht. Negative Verbesserungen wie geringerer Treibstoffverbrauch bleiben erhalten. Flags bleiben nach ihrer Freischaltung aktiv. `ueberLinien` steuert Summe beziehungsweise Maximum. Rassenbasiswerte und tatsächlich errichtete Gebäude werden danach als eigene Beiträge eingebunden. Explizite `deckel`-Werte stammen aus den Daten. Konkrete Treffer-, Durchdringungs- und Abwehrberechnungen begrenzen ihre tatsächlichen Anteile zusätzlich auf sinnvolle Grenzen.

Die Stat-Abfrage unterscheidet Reich, Forschung und Ort: `PlanetId = -1` enthält Forschung und Rassenbasis ohne Gebäude; `0` umfasst die Gebäude des ganzen Reichs, etwa für die gesamte Forschungsausgabe; eine positive Planeten-ID enthält dessen planetare und orbitale Bauten sowie die Bauten desselben Systems. Schiffe werden dadurch nicht von einer entfernten Schildanlage in einem anderen System geschützt.

## Module und Bauaufträge

Eine gespeicherte Entwurfsrevision bindet konkrete Rumpf-, Kern- und Moduldefinitionen. Die Module erben innerhalb ihrer Forschungslinie frühere, nicht erneut genannte Schlüssel. Beispielsweise behält ein später Laser seine frühere Panzerdurchdringung; Virus-, Naniten- und Planetenzerstörermodule behalten das zuvor erforschte Bombardementprofil. Die aktuelle Bomberlinie ist von der organischen Jägerlinie getrennt.

Der Kern hat einen eigenen Platz. Der verbrauchte Rumpfplatz ist die Summe der originalen Modulslots, nicht die Anzahl der Listeneinträge: eine Torpedorampe benötigt zwei Slots, ein Gravitonwerfer drei. Masse und Traglast werden separat geprüft. Die Modulpreise verwenden den jeweiligen Originalgrundpreis und den Kostenfaktor 1,21 pro Stufe, auf fünf gerundet. Masse, Unterhaltsanteil und der Geschwindigkeitsfaktor stammen ebenfalls aus `balance.json` und `modules.json`. Der kristalline Urkristall besitzt tatsächlich 42 Grundslots; die technische Obergrenze eines Entwurfs bleibt 64 Einträge.

Die Kampagne bezahlt Gebäude- und Schiffspreise aus Legierungen und zusätzlich ein Viertel dieses Werts aus Energie. Diese Ressourcenabbildung ergänzt das quellenneutrale Kostenfeld. Gebäude benötigen zwei Ticks je Kostenpunkt, Rümpfe einen Tick je Kostenpunkt, jeweils mindestens 24 Ticks. Bauzeit- und Produktionsboni wirken darauf. Ein gespeicherter Auftrag behält seine konkrete Entwurfsrevision.

Eine Gebäudelinie besitzt je zulässigem Ort eine Ausbaustufe. Ein höherer Bau ersetzt beim Abschluss seine niedrigeren Vorgänger. Planetare und orbitale Gebäude gehören zum jeweiligen Planeten; Systembauten dürfen je System nur einmal bestehen oder beauftragt sein. Fertige Gebäude werden erst nach tatsächlichem Abschluss in die sichtbare Welt übernommen. Werftaufträge dürfen im erweiterten Profil parallel laufen, begrenzt durch Docks und den erforschten Schiffsdurchsatz. Der Verlust der Werft pausiert bereits bezahlte Aufträge, statt einen nicht mehr ladbaren Zustand zu erzeugen.

## Flotten und Orbits

Flottennummern 1 bis 9 gehören zum jeweiligen Reich. Eine Neuzuordnung entfernt ein Schiff aus seiner vorherigen nummerierten Flotte. Gruppenbefehle sind atomar: ein unberechtigtes oder ungeeignetes Mitglied weist den gesamten Auftrag ab. Formationspositionen werden aus einer stabilen Reihenfolge abgeleitet. Ein Verteidigungsorbit folgt der tatsächlichen Planetenbahn und der gemeinsamen Spielzeit. Einzelne Schiffe dürfen ebenfalls einen Verteidigungsorbit erhalten. Gefallene und übernommene Mitglieder werden aus alten Flotten entfernt.

## Versorgung, Wirtschaft und Navigation

Energie und Legierungen besitzen zunächst eine Lagergrenze von 10.000, die gebaute Lager erweitern. Beim Verlust von Lagern wird vorhandener Vorrat nicht gelöscht; neue Produktion wartet auf freie Kapazität. Einnahmen, Forschung und Unterhalt verwenden gespeicherte Bruchteile. Forschungsfinanzierung erhöht die Rate nur bei positivem Einflussvorrat und belastet die laufenden Einnahmen.

Jeder Planet besitzt einen endlichen Erzvorrat. Bergbau verbraucht ihn; die entsprechende Spitzenforschung entfernt die Erschöpfung. Asteroidenzugang erschließt zusätzliche Förderung, Tiefenlager erhöhen die Ausbeute. Kleine Kolonien benötigen ausreichend Arbeitskräfte für die volle Produktionsleistung. Automatisierung senkt diesen Bedarf. Nahrungs- und Wasserspeicher, Umweltverschmutzung, Klima, Bevölkerung, Krankheiten, Besatzung und Verwaltung beeinflussen die Wirtschaft. Bevölkerungsschutz wirkt bei Bombardierungen und verlängert die deterministischen Versorgungskrisenintervalle. Heilung verwendet ihren tatsächlichen Zahlenwert.

Treibstoff und Munition werden bei vorhandener Versorgung nachgefüllt. Auch ihre angefangenen Bruchteile werden gespeichert. Eigene Kolonien, Versorgungsreichweite, Versorgungsschiffe und autarke Systeme bilden das Versorgungsnetz. Sprünge bezahlen den Treibstoff beim angenommenen Befehl. Leichtere Konstruktionen und eingebaute Antriebe verändern die reale Bewegung. Sprungweite, Flottendurchsatz, Genauigkeit und Ladezeit wirken auf Reisebefehle; ein lokales Depot verkürzt die Ladezeit. Feindliche Sprünge können Erkennungsereignisse auslösen. Ein ausdrücklicher neuer Bewegungsbefehl löst den bisherigen Verteidigungsorbit.

Orbitale Frachtkosten werden durch Logistik, Aufzüge und Transmitter reduziert. Gaia-Technik liefert die Ressourcen freier Habitate; ihre Bauzeit bleibt bestehen. Siedlerkosten senken den Preis neuer Kolonieschiffe. Gravitationsbau verkürzt Systembauten. Neue stationäre Rümpfe benötigen weiterhin ausreichend große Werften. Ein eigenes Unterstützerschiff mit eingebauter Mobilwerft erlaubt Werftumbauten am eigenen Planeten. Dieses zusätzliche Ausrüstungsmodul verwendet die Originalfreischaltung der System-Mobilwerft (`sb_werft_2`). Seine Runtime-ID ist `20000 + BuildingId` und überschneidet sich nicht mit den Technologiemodulen. Mobile Umbauten ersetzen keine große stationäre Rumpfmontage.

## Gefecht, Sensoren und diplomatische Folgen

Alle primären und sekundären Waffenopfer durchlaufen dieselbe Treffer-, Schild-, Panzerungs- und Hüllberechnung mit eigenen deterministischen Würfen. Reichweite, Zielerkennbarkeit, Salven, Punktabwehr, Munition, Durchdringung, kritische Treffer, Brand, Systemausfall, Schildabschaltung, Besatzungs- und Moralschaden gelten dabei auch für Mehrfachziele. Jägerstaffelgröße verändert den Einsatzschaden; Stealth-Jäger mindern die gegnerische Punktabwehr und Jägerkoordination verbessert die Trefferführung. Zusätzliche Angriffsrunden geben zusätzliche Salven.

Schildschichten multiplizieren die Regeneration genau wie in `Data/ResearchCatalog/design/04_budget.md` beschrieben. Adaptive Schildmodule lernen aus tatsächlichen Treffern in Schritten von fünf Prozentpunkten bis zur Originalobergrenze. Dieser Lernzustand wird gespeichert und beim nächsten Gefecht zurückgesetzt. Eine Tarnung mit der Eigenschaft Schildabschaltung deaktiviert den Schildpuffer beim Tarnen.

Nebel ist ein gespeichertes Systemmerkmal mit Dichte 0 bis 100. Jedes vierte Startsystem erhält einen deterministischen Nebelwert. Ohne Nebelsicht schwächt er den Sensorradius. Signatur, Sensoren und Tarnstärke verändern den Kontaktabstand. Ein noch nicht aufgedeckter Gefechtskontakt kann angenähert und gescannt werden; zwei getarnte Flotten erstarren dadurch nicht dauerhaft. Positionsfälschung und autonome Verteidigung erschweren gegnerische Treffer, Vorhersage wirkt dagegen. Frühwarnung verkürzt die Eröffnungsreaktion.

Kommandoschiffe einschließlich `sh_kommandoschiff` geben mit eingebautem Kommandomodul einen begrenzten Flottenbonus. Der Empfänger muss innerhalb der erforschten Kommunikationsreichweite liegen. Koordination verbessert die Feuerführung und Echtzeitkommunikation verkürzt Feuerzyklen. Unbewaffnete zivile Rümpfe ziehen sich zurück. Autonome Schiffe bleiben ohne Besatzung einsatzfähig. Feindliche Moraldoktrin belastet die gegnerische Gefechtsmoral. Die ausdrücklich als Moral bei Kriegserklärung definierte Statistik wirkt beim tatsächlichen Kriegserklärungsbefehl. Menschen erhalten Kontakte, Bündnisse und Föderationen erst nach angenommener Einladung.

## Nachweise und Grenzen der Prüfung

Die portable MSVC-Release-Suite besteht aus sieben Programmen. Der letzte vollständige Lauf in `Saved/QualityUpgrade/tests-green/research-domain-final.log` bestand vollständig. Enthalten sind 21 Legacy-, neun Forschungs-, sieben Fähigkeits-, 14 Wirtschafts-/Logistik- und zwölf Kampfgruppen. Hinzu kommt das vorhandene PaxSim-Programm. Konkrete RED-Nachweise zu Schildbypass, Tarnstillstand, Arbeitskräften, Treibstoff, Bewegung, Angriffsrunden, Autonomie und weiteren Regressionen liegen unter `Saved/QualityUpgrade/tests-red/research-domain`.

Die [vollständige Schlüsselzuordnung](Forschungs-Verbraucher-Mapping.md) und die maschinenlesbare JSON-Fassung dokumentieren alle 198 Source-Schlüssel. `huelle` und `slots` sind Rumpftemplates: Die Hüllen-HP stammen aus dem Forschungstemplate der Stufe; explizite Slots in `ships.json` überschreiben das generische Template. Sie werden nicht als zweiter globaler Bonus addiert. Dies gilt insbesondere für den Urkristall mit 42 Slots gegenüber dem generischen 40-Slot-Template.

Die Verhaltensgruppen prüfen integrierte Mechaniken und repräsentative Grenzfälle. Sie sind kein isolierter Einzeltest jeder Kombination aller 198 Zahlenwerte und ersetzen keine native Darstellungs-, LAN-, Langzeit- oder Paketabnahme. Diese Integrationstests werden im übergeordneten Arbeitslauf gesondert ausgeführt. Alle sichtbaren Spieltests gehören ausschließlich auf den rechten Monitor.

## Vollstaendiger Forschungsdurchlauf und Endgame-Korrekturen

Der neue `PaxResearchReachabilityTest` verwendet keine Grants, keinen const_cast und keine direkte Zustandsbearbeitung. Er startet jede Bauweise mit NewGame, schaltet die KI ueber die offizielle API ab und schliesst jedes erlaubte neue Projekt mit Research-Befehlen und echten Ticks ab. Laborverbesserungen, Endgame-Werft, Lager und Endgame-Schiff werden bezahlt. Forschungswechsel, Pause, Abbruch mit erhaltenem Fortschritt und gespeicherte Fortsetzung werden ebenfalls geprueft.

| Bauweise | Bereits beim Start bekannt | Echt abgeschlossene Projekte | Insgesamt erreichbar | Ticks einschliesslich Endgame-Bau |
|---|---:|---:|---:|---:|
| Terran |8|205|213|323056|
| Organisch |9|204|213|326096|
| Kristallin |9|201|210|363904|

Die Vereinigung aller drei Durchlaeufe erreicht270/270 Forschungsprojekte,147/147 Runtime-Gebaeude,57/57 Rumpffreischaltungen,8/8 Kerne und155/155 Runtime-Module. Der Ablauf bleibt deutlich unter der Grenze von10Millionen Ticks pro Bauweise. Log: `Saved/QualityUpgrade/research-reachability.log`.

Dieser Durchlauf deckte drei Fehler auf und prueft ihre Korrekturen: Positive `baugewicht`-Werte aus der als leicht beschriebenen Kohlenstofffaser reduzieren Masse und Treibstoffbedarf. Negative `huelleGewicht`-Werte reduzieren ebenfalls die Masse. Die organische Startkorvette bleibt direkt nach `ind_materialien_3` speicherbar. Die effektive strukturelle Werftkapazitaet ist `maxSlots + erforschte systemSlots`; eine40er-Werft erreicht44 und baut den42er-Urkristall tatsaechlich gegen bezahlten Schiffsbefehl. Superwaffenslots erweitern Ausruestung, nicht die Werftstruktur.

Ein formal gemeinsames Gebaeude mit rassenspezifischem Pflichtprojekt erbt dessen Bauweise in der Campaign-Definition. Diese18 vorher unmoeglichen Gebaeude/Rasse-Paare werden korrekt gefiltert. Originalnamen, Originalvoraussetzungen, Originaldateien und Kataloghash bleiben unveraendert; es gibt keine fremden Waffenfreischaltungen oder stillen Alternativvoraussetzungen. Zusammen bleiben saemtliche147 Originalgebaeude mindestens einer Bauweise zugaenglich.

## Explizite Null-Slot-Sonden

Alle57 kanonischen Rumpfdefinitionen enthalten einen ausdruecklichen `slots`-Wert. Deshalb gilt auch0 als verbindlicher Override. Die Aufklaerungssonden `sh_sonde`, `sh_org_spore` und `sh_kri_splitter` erhalten keine zwei generischen Rumpfslots aus dem Forschungstemplate. Ohne erforschte Zusatzslots erlaubt der Entwurf ausschliesslich den getrennten Kernplatz. Die portable Regression vergleicht alle57 Runtime-Grundwerte mit dem Katalog, prueft die drei Null-Slot-Sonden und begrenzt jeden eigenen Endgame-Entwurf auf hoechstens kanonische Grundslots+5 beziehungsweise die globale64er-Grenze. Vor dem Fix wurden genau die drei nativen Hardpoint-Abweichungen auch portable reproduziert; Log: `Saved/QualityUpgrade/tests-red/research-domain/zero-slot-hulls-red.log`. Originaldaten und erzeugte Assets bleiben unveraendert.
