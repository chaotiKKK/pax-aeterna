# Pax Aeterna: ein spielbarer Spannungsbogen für die ersten 20 Minuten

Stand: 17.11.2026. Konkreter Designvorschlag zur Prüfung, noch nicht zur Implementierung freigegeben. Die geprüfte Windows-Fassung 0.4.0 bleibt als unveränderter Ausgangsstand erhalten. Geplanter Zielstand nach Umsetzung und neuer Abnahme: 0.5.0.

**Nachfolgende Nutzerentscheidung:** Der Benutzer wählte ausdrücklich „2 & 3“, also Gefechte/Schiffsgefühl und Bedienung/Rückmeldung. Der hier empfohlene volle Kampagnenausbau A wurde damit nicht freigegeben. Maßgeblich für die laufende Umsetzung ist `2026-11-17-gefechte-bedienung-design.md`; Wirtschafts-/Forschungsbalance, KI, Discovery und globale Kampagnenziele werden in dieser Runde nicht umgesetzt.

## Spielerlebnis

Der Spieler soll früh eigene Pläne entwickeln und ihre Wirkung erleben: eine geeignete Welt finden, ihre Erträge für einen eigenen Schiffsentwurf einsetzen, eine Grenzflotte bilden und auf einen verständlichen Gegner reagieren. Forschung und Gebäude eröffnen neue Möglichkeiten; die Karte und die Flotte bleiben der Mittelpunkt. Es entsteht eine offene Echtzeitkampagne mit Pause und frei wählbarer Entwicklung.

Das erste Ausbauziel ist ein vollständiger Ablauf von Startentscheidung über Expansion und eigene Schiffe bis zu einem ersten bedeutsamen Grenzkonflikt. Die ersten 20 Minuten bei Tempo 1 sind dafür das Prüfsegment, keine vorgeschriebene Kampagnenlänge oder erzwungene Missionsfolge. Erfahrene Spieler können die Hilfen einklappen.

## Belegte Schwächen des aktuellen Standes

Die folgenden Befunde sind Quellenanalysen durch Root und drei unabhängige Subagents. Sie sind keine nachträglich erfundenen Laufzeitmessungen:

1. `UPaxCampaignSubsystem::NewCampaign` startet die Uhr direkt; der Shellwechsel meldet nur den Kampagnenstart. Eine konkrete erste Gelegenheit fehlt (`Source/PaxGame/Private/PaxCampaignSubsystem.cpp:82`, `PaxAppShellWidget.cpp:1474`).
2. Der Standardstart hat 500 Energie, 800 Legierungen, 300 Einfluss, ein Kraftwerk, ein Labor, eine Korvette und ein Kolonieschiff. Das erste Labor produziert ungefähr 10 FP pro Minute. Neue Grundlagenprojekte kosten typischerweise 35–45 FP; die erste Forschungsentscheidung kann dadurch mehrere Minuten auf ihre Wirkung warten. Eine zweite sofort geeignete Heimatwelt und ein zusätzliches Labor sind bereits möglich, werden aber schlecht vermittelt.
3. Die Terraner-Startkolonie liefert ungefähr fünf Legierungen pro Minute. Eine Kopie der Startkorvette kostet 455 Legierungen und 50 Sekunden Bauzeit, eine weitere Arche 610 Legierungen und 125 Sekunden. Anfangsbestand und laufende Produktion arbeiten damit auf sehr unterschiedlichen Zeitskalen. Diese Zahlen beschreiben den ausgewerteten Standardstart, keine universellen Werte aller späteren Reiche.
4. Die KI entscheidet alle fünf Simulationssekunden, darf ihren offensiven Bewegungspfad jedoch erst ab Tick 4800 nutzen: 20 Minuten bei 1×. Danach ziehen bewaffnete Schiffe einzeln zum ersten gefundenen feindlichen Koloniesystem (`Source/PaxSim/FPaxCampaignEconomy.cpp:166–228`).
5. Die KI verbraucht ihre anfängliche Arche beim Kolonisieren, produziert danach aber nur nicht zivile Rümpfe. Beim Verlust der letzten Kolonie überspringt sie ihren verbleibenden Kolonisierungs- und Flottenzug (`FPaxCampaignEconomy.cpp:180,197`, `FPaxCampaign.cpp:518`).
6. Analyse setzt vorhandene Informationsbits. Eine Reiseentdeckung mit besonderem Ertrag und Entscheidung fehlt im normalen Kampagnenablauf. Das bestehende Analysekommando verlangt selbst kein Schiff im Zielsystem (`FPaxCampaignAbilities.cpp:11,119,179`).
7. Die normale Kampagne hat keinen eigenen globalen Sieger-/Niederlagenzustand. Die vorhandene Siegprüfung von `FPaxGameState` liegt im anderen Sessionpfad; der normale CampaignFlow überspringt ihn (`PaxGalaxyGameMode.cpp:173`, `FPaxGameState.cpp:691`).
8. Forschungslinks verlieren beim Öffnen des Bau- beziehungsweise Ausrüstungsbildschirms den konkreten Freischaltungskontext. Erfolge landen überwiegend in Audio, Autopause und einer kurzen Statuszeile. Das erschwert den Weg von „erforscht“ zu „eingesetzt“ (`PaxResearchScreen.cpp:356–358`, `PaxCampaignSubsystem.cpp:210`).

## Drei mögliche Schwerpunkte

| Ansatz | Ergebnis | Schwerpunkt und Aufwand |
|---|---|---|
| **A: Zusammenhängender Kampagnenauftakt – empfohlen** | Expansion, Wirtschaft, Forschung, eigene Schiffe und Gegner greifen in den ersten 20 Minuten ineinander. | Gemeinsame Überarbeitung von Tempo, KI, Gelegenheiten und Rückmeldung; größter Nutzen für das bestehende Imperiumsspiel. |
| B: Gefechte zuerst | Eigene Entwürfe, Manöver, Waffenwirkung und Ergebnisbilder werden sofort vertieft. | Schnellerer Schwerpunkt auf Flottenkämpfen; Wirtschafts- und Entdeckungsablauf wird danach bearbeitet. |
| C: Führung und Rückmeldung zuerst | Startführung, Freischaltungswege und Ereignisse machen vorhandene Aktionen leichter verständlich. | Kleinster Eingriff in Spielregeln; der frühe Gegnerdruck und das wirtschaftliche Tempo werden anschließend angegangen. |

Der weitere Vorschlag beschreibt Ansatz A als einen zusammenhängenden Ausbau.

Die Richtung „Flotte entwickeln“ führt den bereits möglichen bezahlten Einstieg ausdrücklich zusammen: eigene Heimat öffnen, Werft I errichten, gültigen eigenen Entwurf speichern und bestellen. Im heutigen Terranerstand sind dafür ungefähr 50 Sekunden Werftbau und 50 Sekunden Korvettenbau nötig. Dieser erreichbare frühe Erfolg wird sichtbar gemacht; eine zusätzliche Forschung wird dafür nicht erfunden.

## Ablauf und Entscheidungsspielraum

| Zeitfenster bei 1× | Spielergelegenheit | Woran ihre Wirkung erkennbar wird |
|---|---|---|
| Start bis Minute 2 | Aus drei vorgeschlagenen Richtungen selbst wählen: Heimat ausbauen, Expansion vorbereiten oder Flotte entwickeln. Die zweite geeignete Heimatwelt und die vorhandene Arche werden verständlich auffindbar. | Kompakter Auftrag mit tatsächlichem Ziel, Preis, Dauer und einem direkten Sprung zur passenden Aktion. Eine erste Grundlagenforschung oder ein erster Ausbau wird zeitnah abgeschlossen. |
| Minute 2–6 | Eine neue Kolonie spezialisieren oder den Heimatstandort industriell ausbauen; ein Nachbarsystem erkunden. | Sichtbare Ertragsänderung und eine echte Reiseentdeckung mit Wahl zwischen wirtschaftlicher und wissenschaftlicher Auswertung. |
| Minute 5–10 | Die KI expandiert und kann einen kleinen Grenzverband entsenden. Spieler kann eskortieren, abfangen, in Orbitverteidigung gehen oder einen anderen Weg ausbauen. | Tatsächlich gesichtete gegnerische Bewegung, klares Ziel und Auftragsstatus; keine Informationen über ungesichtete Gegner. |
| Minute 8–15 | Einen eigenen Entwurf mit einer nachvollziehbaren Rolle bauen und in eine Gruppe aufnehmen. | Vergleich zur Vorlage: wirkliche Geschwindigkeit, Reichweite, Schutz, Feuerkraft und Kosten. Erforschtes Bauteil lässt sich direkt in eine Entwurfskopie übernehmen. |
| Minute 12–20 | Ein erster bedeutsamer Konflikt oder eine entsprechende wirtschaftliche Expansion ist erreichbar. | Gefechtsbilanz beziehungsweise messbare Ausbauetappe, sichtbarer Fortschritt und eine neue strategische Gelegenheit. |

Die Fenster sind Balancingziele für aktive Beispielstrategien. Der Spieler darf pausieren, anders forschen oder friedlicher ausbauen. Es werden weder ein Gefecht zu einem festen Zeitpunkt noch heimlich neu erzeugte Angreifer erzwungen.

## Wirtschaft und Forschung in derselben Spielzeit

Die 270 Forschungsdefinitionen und ihre IDs, Voraussetzungen und Rassenzuordnung bleiben aus dem gelieferten Katalog erhalten. Ein explizites, gespeichertes Kampagnenprofil bestimmt das spielerische Tempo neuer Partien. Es verändert weder Stern-/Planetenphysik noch astronomische Uhr, Reisegeometrie oder den vom Benutzer gewählten Echtzeitfaktor.

Für den neuen Standard werden Produktion und Forschung anhand tatsächlich ausgeführter Aufbauwege kalibriert. Erste Richtwerte sind ein gleichmäßig für Spieler und KI angewandter Forschungsfaktor von 3 und ein entsprechend stärkerer früher industrieller Aufbau. Der endgültige Produktionsfaktor wird aus Ertrag, Unterhalt und den bestehenden Baukosten hergeleitet und im Balancebericht ausgewiesen; eine alleinige pauschale Beschleunigung aller Uhren ist nicht vorgesehen.

Verbindliche Abnahmekriterien für das neue Profil:

- Ein sinnvoller erster verfügbarer Grundlagenfortschritt ist mit einer aktiven Aufbauentscheidung in ungefähr 60–120 Sekunden erreichbar.
- Zweite Kolonie und ein zusätzlicher Produktions-/Forschungsstandort bieten eine echte Alternative zum sofortigen Militärbau.
- Ein früher Produktionsausbau amortisiert sich in ungefähr zwei bis vier Minuten; die Oberfläche zeigt tatsächlichen Mehrertrag und Unterhalt.
- Ein Verband aus drei bis fünf eigenen Schiffen einschließlich der Startschiffe ist mit einer aktiven Industrie-/Werftstrategie innerhalb von ungefähr acht bis zwölf Minuten finanzierbar. Rohstoffe werden tatsächlich bezahlt.
- Alle drei Rassen erhalten dieselben Tempo- und Budgetregeln. Ihre vorhandenen Unterschiede bleiben erkennbar. Eigene Völker benutzen die Regeln ihrer gewählten Basis.
- Menü- und Vorschauwerte verwenden die effektiven Werte des gewählten Profils. Alte Partien behalten ihr bisheriges Tempo.

## Gegner als konkurrierendes Reich

Die KI bekommt getrennte Vorhaben für Versorgung/Aufbau, Kolonisierung, Verteidigung und Offensive. Sie setzt vorhandene autoritative Befehle und dieselben Kosten-/Forschungs-/Reichweitengates wie der Spieler ein.

- Zivile Produktion erhält ein eigenes Budget: geeignete Kolonieschiffe werden nachgebaut, solange Kolonialkapazität, Ressourcen und erreichbare Ziele bestehen. Eine überlebende Arche darf auch ohne Heimatkolonie nach einem neuen Standort suchen.
- Forschung berücksichtigt konkrete Engpässe und den gewählten Plan, statt nur das billigste verfügbare Projekt zu nehmen.
- Normale frühe Offensive ist ungefähr ab Minute fünf möglich. Ein echter, bezahlter Verband sammelt sich, wählt ein erreichbares Ziel und behält eine angemessene Heimverteidigung. Schwächere Verbände können zurückweichen und reparieren.
- Gegnerische Kolonien werden bei vorhandener Technik, Ausrüstung und klarer Kriegsbeziehung auch mit den bereits vorhandenen Eroberungsfähigkeiten bedroht. Eine Flottenankunft allein erobert keine Welt.
- Meldungen stammen aus tatsächlicher Aufklärung. Schwierigkeit steuert Entscheidungsbereitschaft und frühe Angriffsschwellen; versteckte Rohstoff- oder Forschungsgeschenke gehören nicht zum Standardprofil.

Die Zahl der aktiven Reiche bleibt in diesem ersten Ausbau bei zwei. Das vermeidet eine gleichzeitige Vergrößerung der bisher auf zwei Teilnehmer ausgelegten Kampagnen-/LAN-Schnittstellen. Die drei wählbaren Rassen und eigenen Völker bleiben vollständig vorhanden. Eine Mehrparteiengalaxie ist ein gesonderter späterer Ausbau.

## Entdeckungen und Fortschritt

Erreichbare Nachbarsysteme erhalten wenige deterministisch aus dem Seed erzeugte Fundorte. Die Heimatnähe wird für beide Reiche fair budgetiert. Ein Fund wird erst durch tatsächliche Anwesenheit eines berechtigten eigenen Schiffs zugänglich.

Eine erste Auswahl bietet beispielsweise Bergung für Legierungen oder wissenschaftliche Auswertung für Fortschritt in einem tatsächlich verfügbaren Forschungsprojekt. Preis, Zeit und Ertrag stehen vor der Entscheidung fest. Höhere Erträge können einen sichtbaren zusätzlichen Aufwand verlangen. Die Wahl wird einmalig autoritativ verbucht, gespeichert und über LAN synchronisiert. Wiederholtes Laden, erneute Einreise oder doppelte Befehle vervielfachen den Ertrag nicht. Eine Belohnung umgeht keine Forschungs-, Rassen- oder Modulvoraussetzung.

Ein kleiner einklappbarer Fortschrittsbereich zeigt reale Etappen wie neue Kolonie, erste Industrie, eigener fertig gebauter Entwurf und verteidigte Grenze. Er leitet zur Karte oder zum passenden Verwaltungsbildschirm. Der Spieler entscheidet die Reihenfolge; Etappen vergeben keine erfundenen Erfolge für bloßes Öffnen eines Fensters.

## Rückmeldung, Schiffsentwurf und Kampagnenausgang

Es erscheinen höchstens drei kompakte Ereigniskarten mit echtem Objekt, Wirkung und Folgeaktion: „Forschung abgeschlossen → Bauteil einsetzen“, „Werft fertig → Entwurf bauen“, „Schiff fertig → auswählen“, „Feind gesichtet → Ort ansehen“. Gleichartige Meldungen werden zusammengefasst; normale Tickänderungen erzeugen keine Karten. Die bestehende Autopause bleibt bedienbar.

Forschungslinks behalten Gebäude-/Rumpf-/Kern-/Modul-ID und Standortbereich. Ein eigener unfertiger Entwurf wird beim Anklicken eines fremden Rumpfs erhalten; eine Kopie oder eine bestätigte Änderung übernimmt inkompatible Teile ausdrücklich. Im Entwurf stehen neben technischen Limits ein verständlicher tatsächlicher Leistungsvergleich und die daraus erkennbare Einsatzrolle. IDs und Revisionen bleiben erreichbar, stehen aber weniger im Vordergrund.

Ausgewählte Flotten zeigen ihren aktuellen Auftrag dauerhaft mit Ziel und tatsächlichem Transit-/Anflugstatus. Nach einem Gefecht erscheinen Ergebnis, Verluste, Überlebende und die erfüllte beziehungsweise gescheiterte strategische Aufgabe. Aussagen zu Schaden und Waffenwirkung dürfen nur auf wirklich aufgezeichneten Kampfwerten beruhen. Begrenzte Bergung knüpft an tatsächliche Verluste und berechtigte Anwesenheit an.

Die Kampagne erhält einen expliziten Ausgang und einen Ergebnisbildschirm. Ein Reich scheidet aus, wenn es keine funktionsfähige Kolonie und keine definierte echte Wiederansiedlungsmöglichkeit mehr hat. Eine einsatzfähige Arche oder eine tatsächlich erlaubte vorhandene alternative Neugründung muss dabei berücksichtigt werden. Der letzte verbleibende Teilnehmer gewinnt. Nach dem Ergebnis kann der Spieler zur Karte zurückkehren und im ausdrücklich gewählten Sandkasten weiterspielen. Ein verlorenes einzelnes Gefecht beendet keine Kampagne.

Der Ausgang wird nach den vollständigen Auswirkungen eines gemeinsamen Simulationsschritts ausgewertet und einmalig verbucht. Scheiden alle verbleibenden Reiche im selben Schritt aus, ist das Ergebnis unentschieden. Laden darf weder die Ergebnismeldung erneut auslösen noch einen bereits gebundenen Ausgang willkürlich ändern.

## Technische Grenzen und Abnahme

- Domainregeln bleiben in PaxSim; UMG/3D lesen daraus. Kein UI-Handler vergibt Rohstoffe, schließt Forschung ab oder erklärt einen Sieger ohne autoritative Regelprüfung.
- Neue Profil-, Fund-, Fortschritts- und Ausgangsdaten erhalten eine ausdrückliche neue Speicherformatversion. Format-1/2/3/4-Fixtures und ihre bisherigen Regeln bleiben prüfbar; neue Zustände werden beim Laden streng validiert. Vorgesehene Rollen im Zwei-Spieler-LAN bleiben erhalten.
- Bestehende Geometrie, Logos, Modelle, Forschungsgrafiken und Sounds werden eingesetzt. Keine kostenpflichtigen Assetjobs oder öffentlichen Veröffentlichungen sind Bestandteil dieses Ausbaus.
- Ein reproduzierbarer 20-Minuten-Aufbauablauf wird für jede Basisrasse mit tatsächlichen Befehlen ausgewertet: Ressourcenbuchführung, Projektabschlüsse, Nachbau einer Arche, neuer Entwurf, KI-Expansion und mögliche erste Offensive. Die Zeitziele werden gegen aktive Referenzstrategien geprüft, nicht durch automatische Erfolge erfüllt.
- Tests prüfen insbesondere dieselben Kosten-/Forschungsgates für KI und Spieler, gültige Gruppen-/Orbitbefehle, Rückkehr einer heimatlosen Arche, einmalige Entdeckungsbelohnungen, Sieg/Niederlage mit Wiederansiedlung, defekte Saves und LAN-Zustandsgleichheit.
- Native Editor-Tests, neuer Shipping-Assetaudit, UI-Lebensdauertest, Save/Load-/LAN-Test, sichtbarer Spieltest und getrennte Performance-Läufe werden für die geänderte Fassung neu durchgeführt. Die Kennzahlen von 0.4.0 werden nicht als Abnahme von 0.5.0 übernommen.
- Sichtbare Anwendungen und Spieltests ausschließlich auf dem rechten physischen Monitor. Die gerade vom Benutzer bediente 0.4.0-Partie wird nicht ungefragt beendet.
- Ziel für den sichtbaren Test: Der Spieler kann erklären, weshalb er eine Welt besiedelt, eine Forschung wählt und seinen Entwurf so baut. Ein tatsächlich gespielter Spannungsbogen und Nutzerfeedback gehören zur Abnahme; automatisierte Tests allein beweisen keinen Spielspaß.

## Beibehaltener Ausgangsstand

Das geprüfte Windows-ZIP liegt unter `F:/PaxAeterna/Releases/PaxAeterna_0_4_0_Windows_20261117.zip`, SHA-256 `eee3b8667191c033d786e0796205b38d92fc2303d2b2fc4ea640433fa2528f80`. Die unabhängige Archivprüfung und frische vollständige Entpackprüfung sind unter `Saved/QualityUpgrade/release-0.4.0-qa-r4/delivery-zip-verification-v1.json` und `delivery-fresh-extraction-v1.json` belegt. Diese Nachweise betreffen den bisherigen Stand, nicht den hier vorgeschlagenen neuen Spielablauf.
