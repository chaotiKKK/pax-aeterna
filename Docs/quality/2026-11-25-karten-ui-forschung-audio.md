# UI-Iteration 1 nach 0.6.2

## 1. Ziel

Die Galaxiekarte muss sich aus jeder fokussierten Ansicht wieder öffnen lassen. Die Planetenansicht soll beim laufenden Spiel stabil bleiben. Wichtige Werte brauchen eine klare optische Rangfolge. Forschung soll als vollständiger Abhängigkeitsbaum navigierbar sein. Der Spielton soll Eingaben, Kampf und Atmosphäre unterscheidbar machen.

## 2. Bestandsaufnahme

Planetenbau, Forschung, Werft, Flottenbefehle, Gefechte und Landung sind reguläre Kampagnenaktionen. Auf der alten Planetenseite löste die Uhr periodisch den Neuaufbau des Inspektors aus. Gleichzeitige Kamerafahrten und Uploads ausgeblendeter Orbitlinien belasteten die Nahansicht. „Zur Galaxie“ wechselte das Menü, hielt aber die Systemprojektion fest. Die Forschungsliste führte Voraussetzungen als Text, und die Kampagne nutzte einen Teil der Kenney-Soundbibliothek als Standardmix.

## 3. Testmatrix

| Prüfung | Vorgehen | Erwartung und Abbruchkriterium |
| --- | --- | --- |
| Kartenwechsel | Planetenseite, Kartenrail und Pos1 aus einem tatsächlich geöffneten System betätigen. Danach die Kartenlogik erneut aktualisieren. | Übersicht ohne Systemfokus. Schiffsauswahl und Spielstand bleiben gültig. Abbruch bei Rücksprung oder Hashabweichung. |
| Planet und Bau | Spielzeit weiterlaufen lassen, den gleichen Inspektor und die verfügbaren Aktionen beobachten. Eigenen und neutralen Planeten öffnen. | Kontrolle bleibt beim Uhrtick vorhanden. Auftragsfortschritt und Verfügbarkeit ändern sich mit dem Kampagnenstand. Abbruch bei Scrollsprung oder auseinanderlaufenden Zuständen. |
| Kamera und Orbitlinien | Bewegtes Ziel am Kamerazentrum übernehmen. Nah- und Systemansicht im Test umschalten. | Kamerafahrt übernimmt das Ziel. Ausgeblendete Orbit- und Habitabilitätslinien werden in der Nahansicht nicht erneut übertragen. |
| Forschung und Darstellung | Vollgraph, Projektfokus, Liste, echte Abhängigkeiten, getrennte Ressourcenwerte und beide UI-Größen prüfen. | 270 Knoten und alle 284 gerichteten Voraussetzungen. Zustände sind beschriftet. Abbruch bei fehlender Kante, unbedienbarem Projekt oder abgeschnittenem Pflichtwert. |
| Audio | Quelldateien und Unreal-Pakete abgleichen, Cue-Zuordnung, Wiederholsperre, Priorität und Lautstärke testen. Separat das Audiogerät prüfen. | 24 eigene SoundWaves, drei Schleifen. Die echten Probe-Cues verwenden die Studio-Pfade. Abbruch bei fehlendem Paket, fehlerhaftem Pegelregler oder wiederholtem unkontrolliertem Auslösen. |
| Kampagne gegen KI | Start über die echte Entwicklungsoberfläche, Terraner, acht Systeme, Seed 42. Kolonisieren, forschen, bauen, umrüsten, die gegnerische Flotte bekämpfen und landen. | 29 akzeptierte Befehle, korrekte Ansichten, Null gegnerische Kolonien und Schiffe, End-Hash 4914781873486178844. |
| Randfälle und Persistenz | Unreal-Regressionssuite für Speichern, Laden, Pause, Flotten und Fokus. | Keine fehlgeschlagenen oder ausgelassenen Fälle. Gerätespezifische Beobachtungen separat vermerken. |

## 4. Ausgeführte und simulierte Probespiele

- **Erstspieler, als Ablauf überprüft.** Die sichtbare Partie begann mit der Rassenauswahl, dem Sprung der Arche zur zweiten Welt und der planetaren Werft. Die Uhr, Forschung und die Kartenansichten blieben dabei normale Spielbestandteile.
- **Erfahrener Spieler, im echten Fenster.** Der reproduzierbare Lauf nutzte Schirm und Orbitverteidigung zum Aufbau, Durchbruch beim Vorstoß sowie Schirm und Halten im Gefecht. Der Bomber und die Landungskorvette überlebten.
- **Schneller Start, Simulation.** Der portabel verifizierte Weg ohne zweites Labor erreichte den Endpunkt nach 3.279 Ticks. Er diente als Vorlage für den sichtbaren Lauf. Die Simulation enthält die unbeeinflusste KI.
- **Fehlerjagd, im Test.** Der Baseline-Build verletzte vier Prüfungen für Kartenrückkehr und direktes Öffnen des Planeten. Die separate Stilprüfung bestätigte die alten umrandeten Standardzeilen.
- **Schwächere Hardware, abgeleitet.** Das Weglassen ausgeblendeter Geometrie und weniger Transform-Uploads verkürzen den sichtbaren Aktualisierungspfad. Ein separater FPS-Vergleich auf schwächerer Hardware liegt für diese Iteration offen.

## 5. Priorisierte Fehler und Optimierungen

| ID | Priorität | Reproduktion und Befund | Behandlung |
| --- | --- | --- | --- |
| UI-01 | Hoch | „Zur Galaxie“ von einer geöffneten Welt aus drücken. Der alte Controller hält den gesetzten Systemfokus fest. | Alle regulären Rückwege räumen den Fokus auf und öffnen die Kartenansicht. |
| UI-02 | Hoch | Bei laufender Spielzeit einen Planeten betrachten. Der alte Uhrpfad ersetzt den Inspektor und die Nahansicht aktualisiert unsichtbare Geometrie. | Werte und Fortschritt im vorhandenen Widget ändern. Nur geänderte Strukturen neu aufbauen und verborgene Linien überspringen. |
| UI-03 | Mittel | Unter Zeitdruck Ressourcen und Planetenstatus ablesen. Die alte Darstellung hat optisch gleichwertige Werte und viele Rahmen. | Feste Farben plus Textbeschriftung, ruhige Zeilen und eine kompakte Zustandsmatrix. |
| RES-01 | Hoch | Von einem späteren Projekt zu seinen Voraussetzungen wechseln. Die alte Liste zeigt die Kette nur schrittweise. | Vollgraph mit Pfeilrichtung, Eingangs- und Ausgangskanten, Zoom, Ziehen und Detailaktion. |
| AUD-01 | Mittel | Kartenbefehle und mehrere Kampftreffer direkt nacheinander auslösen. Wiederholte Cues konkurrieren. | Neue Klangebene, Variation, Familienbegrenzung und Priorität für kritische Ereignisse. |
| GAME-01 | Hoch | Beide KI-Kolonien übernehmen und alle feindlichen Schiffe ausschalten. Das Kampagnenmodell bleibt aktiv. | Einen Kampagnenabschluss mit Sieg, Niederlage und Fortsetzen für die Folgeiteration spezifizieren. |
| GAME-02 | Mittel | Einen Transporter in den Orbit eines verteidigten Planeten schicken. Die getestete automatische Belagerung landet dort nicht, der Befehl „Planet einnehmen“ ist gültig. | Den Landungsentscheid in Planetenseite und Belagerungsstatus sichtbar machen. |

## 6. Änderungen im Projekt

- Gemeinsame Farben für Ressourcen, Planetenarten und Messwerte in sämtlichen neuen Anzeigen. Preise in Planetenbau, Werft und Reich nutzen dieselben Rollen. Legierungen, Einfluss, Energie und Forschung haben sichtbare Bezeichnungen.
- Der Planeteninspektor hält Messwerte und Auftragsleisten stabil. Die Sichtbarkeit der Werft und Baupreise werden neu ermittelt, wenn relevante Effekte wechseln. Beim Wechsel zum selben Planeten entsteht kein zweiter überflüssiger Aufbau.
- Der Forschungsgraph ist die Standardansicht. Alle Projekteinträge bleiben im bisherigen Listenmodus nutzbar. Die Gesamtansicht und der Projektsprung sind erreichbar. Cluster, gerichtete Kanten und aktive Zustände verwenden den echten Katalog.
- Vier Waffenklänge, getrennte Schild- und Hüllentreffer, Antrieb, Sprung, Menüs und Meldungen stammen aus dem neuen eigenen Klangbestand. Die Umgebungen blenden zwischen Titel, Karte und Kampf über. Die bisherigen Lautstärkeregler steuern die entsprechenden Klanggruppen.

[UI-Theme](../../Source/PaxGame/Private/PaxUiTheme.cpp) · [Planetenansicht](../../Source/PaxGame/Private/PaxAppShellWidget.cpp) · [Forschungsgraph](../../Source/PaxGame/Private/PaxResearchGraphWidget.cpp) · [Audiomix](../../Source/PaxGame/Private/PaxGameAudioSubsystem.cpp)

## 7. Verifikation und Regressionstest

Der sichtbare Entwicklungsdurchlauf im 1280 × 720 großen Fenster auf dem freigegebenen Hauptbildschirm erreichte nach 819,75 Sekunden Spielzeit und 29 regulären Befehlen seinen Endzustand. Beide gegnerischen Kolonien waren übernommen, keine gegnerischen Schiffe übrig. Zwei eigene Schiffe überlebten. Der Test protokollierte fünf Schüsse, Forschungs-, Werft-, Gefechts- und Berichtsansicht sowie den erwarteten Hash. Der sichtbare Ablauf fand vor dem anschließenden Feinschliff der Ressourcenfarben, des Forschungsgraphen und des Audiomixes statt. [Spielbeleg](../../Saved/QualityUpgrade/ui-20261125/watched-campaign.json) · [Endbild der Partie](../../Saved/QualityUpgrade/ui-20261125/watched-campaign.png)

Der Unreal-Lauf für Kartenwechsel, Kamerafahrt und den stabilen Inspektor lief mit 194 bestandenen Fällen, darunter drei Warnstatus. Der erste sichtbare Start wurde nach einem langen synchronen Entwicklungsscan beendet. Der zweite Aufruf übersprang ausschließlich diesen Vollscan und lud die echte Spielkarte. Die Ladezeiten der beiden Starts sind wegen warmer Caches und unterschiedlicher Startargumente kein Performance-Vergleich. [Regressionen der ersten UI-Runde](../../Saved/QualityUpgrade/ui-20261125/final-tests/index.json)

Die Importprüfung bestätigt 24 SoundWaves und drei Stereo-Schleifen. Die Quellprüfsummen sind reproduzierbar. Die Klangprobe misst −20,8 LUFS integriert und −3,0 dBTP. Dieser Wert gilt für die Vorschau. [Importnachweis](../../Saved/QualityUpgrade/ui-20261125/studio-audio-import.json) · [Klangprobe](../../Saved/QualityUpgrade/ui-20261125/Pax-Aeterna-Studio-Audio-Klangprobe.wav)

Im vollständigen Abnahmelauf des ausgebauten Stands bestanden alle 197 Unreal-Fälle. Zwei Fälle meldeten je eine Warnung. Die Windows-Audioausgabe gab alle 16 Probe-Cues aus den neuen Studio-Paketen mit 48 kHz wieder. Der Test beobachtete tatsächlich aktive Wiedergabe und die Wiederverwendung des Pools. Die fünf portablen Cook-Prüfungen waren ebenfalls grün. [Unreal-Abnahme](../../Saved/QualityUpgrade/ui-20261125/abnahme-tests/index.json) · [Windows-Audiobeleg](../../Saved/QualityUpgrade/ui-20261125/studio-device.json)

Die Planetenaufnahme bei 1280 × 720 bestätigt die farblich getrennte Ressourcenleiste, Ozeanblau, alle sechs Umwelt- und Koloniewerte sowie drei sichtbare Oberflächenanlagen, eine Orbitalanlage und eine Systemanlage. Die Forschungsaufnahme zeigt den vollständigen Graphen als zoombare Ansicht. Lange Projektnamen umbrechen im Baum und im Inspektor. Die deckende Legende trennt die Pfeilrichtung von der Galaxiekarte. Ein erneuter Unreal-Lauf bestätigte alle 197 Fälle einschließlich aktiver Baufortschrittsanzeige. [Planetenansicht](../../Saved/QualityUpgrade/ui-20261125/planeten-1280.png) · [Forschungsansicht](../../Saved/QualityUpgrade/ui-20261125/forschung-ansicht.png) · [Regressionen nach Layoutkorrektur](../../Saved/QualityUpgrade/ui-20261125/layout-polish-tests/index.json)

Der letzte Kompakttest bestätigte die vollständige Projektüberschrift bei 1280 × 720 sowie die Aktualisierung eines regulär gestarteten planetaren Bauauftrags. Beide gezielten Tests bestanden ohne Warnungen. [Kompakttests](../../Saved/QualityUpgrade/ui-20261125/compact-final-tests/index.json)

## 8. Offene Prüfpunkte

Der sichtbare QA-Lauf hält seinen Endzustand als Wiedergabebeleg fest. Der regulären Kampagne fehlt aktuell ein eigener Abschlussdialog. Für die neuen Farben, den Graphen und den Klang sind physische Android-Geräte, kleine Displays mit hoher Skalierung und Lautsprecher/Kopfhörer als Vergleichsgeräte weiter offen.

## 9. Vorbereitung der nächsten Iteration

1. Den autoritativen Kampagnenabschluss an die durchgespielte Eroberung und einen Niederlagepfad anbinden. Speichern, Laden und Multiplayer dabei mitprüfen.
2. Orbitbelagerung und die direkte Landung in einem lesbaren Planetenstatus zusammenführen. Voraussetzungen, Verteidigung und Dauer vor dem Angriff zeigen.
3. Planetenfokus mit identischer Kamera in einem wiederholbaren Zeitprofil messen und die Frametime separat vom Laden der Spielinhalte vergleichen.
4. Forschungsgraph und Klangmix auf einem nativen Android-Gerät abnehmen. Die Auswertung soll Eingaben, Kontrast und tatsächliche Audiowiedergabe getrennt protokollieren.
