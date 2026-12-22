# Auftakt: Forschungswahl und Bergung

## Änderung

- Ein neuer Spielstart mit erweitertem Forschungskatalog stellt vor der ersten
  Forschung verfügbare Vorschläge für Bergbau, Feuerleitung und Wachstum mit
  ihren tatsächlichen FP-Kosten und Katalogwirkungen gegenüber. Das Anklicken
  wählt zunächst nur das Projekt zur Ansicht; der vorhandene Startknopf führt
  den Forschungsbefehl aus. Andere Projekte bleiben im Baum frei wählbar.
- Das bekannte Bergungssignal erläutert schon vor dem Flug die beiden
  einmaligen Alternativen und kennzeichnet ein unerkundetes System. Am Fundort
  steht, dass nur eine Wahl möglich ist und dass die Forschungsbonuszeit sofort
  beginnt – auch wenn gerade keine Forschung läuft. Die bestehenden Kosten,
  Erträge, Autoritätsbefehle und Speicherregeln bleiben maßgeblich.
- Für mittlere Fenstergrößen wird der Radarbereich anders angeordnet, damit der
  ausführlichere Signalhinweis nicht die Startziele verdeckt.

## Bisherige Prüfung

- Die Builds `OpeningChoices1` und `OpeningChoices2` meldeten Erfolg; der zweite
  enthielt die präzisierte Formulierung „+5 Pkt. Trefferchance“.
- `OpeningChoices-Tests1`: elf erfolgreiche Tests, darunter die Auswahl ohne
  unbeabsichtigten Forschungsstart und die Bergung mit laufender Forschung.
- Im Windows-Spiel wurden bei 1440 × 810 auf dem rechten Bildschirm die drei
  Forschungsvorschläge verglichen und der Zielcomputer ausdrücklich gestartet.
  Eine Korvette erreichte das Signal in Altair. Beide Bergungsoptionen und der
  Hinweis bei nicht aktiver Forschung wurden gesichtet. Die Rohstoffentscheidung
  schrieb 100 Energie, 70 Legierungen und 20 Credits gut.
- Der erste sichtbare Lauf zeigte eine Überlappung zwischen dem längeren
  Signalhinweis und dem Radar. Die nachfolgende Layoutänderung wurde auf dem
  aktuellen Stand gebaut und bei 1440 × 810 im Spiel angesehen: Das Radar liegt
  bei geschlossenem Inspektor rechts und bei geöffnetem Inspektor über dem Dock;
  die Startziele bleiben frei sichtbar.
- Ein zweiter sichtbarer Lauf wählte Wasseraufbereitung, flog mit einer Korvette
  nach Altair und entschied sich für die Analyse. Die Forschungsrate stieg von
  40 auf 60 FP pro Spielminute und der dreiminütige Bonus wurde angezeigt.
- Auf dem gemeinsamen Stand meldete `Editor-Rang4Reward7.log` einen erfolgreichen
  Build. `Rang4FinalFull/index.json` weist 458 erfolgreiche Tests aus, darunter
  `FirstResearchChoices`, `SalvageDecision` und `GalaxyCaptionHudClearance`
  mit der zusätzlichen Geometrieprüfung bei 1440 × 810.

## Weitere Bauweisen

- Der erste Forschungsvergleich bietet zusätzlich einen verfügbaren, zur
  Bauweise passenden Forschungsweg: Normteile, Sporenkultur oder Kristallgitter.
  Die organische Bauweise besitzt Wasseraufbereitung bereits zu Beginn; sie
  wird daher nicht erneut vorgeschlagen. Die bestehende Verfügbarkeitsprüfung
  bleibt für alle Vorschläge maßgeblich.
- `OpeningRaces-CustomRegression`: vier erfolgreiche Unreal-Tests. Der
  Forschungstest prüft alle drei vorgegebenen Bauweisen sowie eigene Völker
  mit jeder dieser Bauweisen. Der Bergungstest durchläuft die drei Vorgaben;
  dabei wird die Analyse nach echtem Schiffsanflug ausgelöst.
- Im Windows-Spiel bei 1440 × 810 wurden organische und kristalline Kampagnen
  gestartet, die jeweiligen Forschungsvorschläge verglichen und Sporenkultur
  beziehungsweise Kristallgitter tatsächlich gestartet. Für den zunächst
  unterhalb des sichtbaren Bereichs liegenden Startknopf wurde anschließend
  ein Hinweis zum Scrollen ergänzt und im neu gebauten Spiel angesehen.

## Bergung mit organischer und kristalliner Bauweise

- Organisch: Ein Kokon wurde nach Altair beordert und führte dort die
  Sofortbergung aus. Bei pausiertem Spiel stiegen Energie von 544 auf 644,
  Legierungen von 807 auf 877 und Credits von 291 auf 311.
- Kristallin: Ein Prisma erreichte Altair; während Wasseraufbereitung lief,
  wurde die Fundanalyse gewählt. Die Forschungsrate stieg von 40 auf 60 FP
  pro Spielminute und der dreiminütige Bonus wurde angezeigt.
- Auffällig war der unveränderte Auftrag, ein Schiff zu schicken, obwohl es
  bereits bergungsbereit war. Der Signaltext zeigt nun anhand der tatsächlichen
  Befehlsprüfung an, wann das System geöffnet und die Bergung gewählt werden
  kann. Das Radar liegt bei geöffnetem Inspektor neben diesem und hält den
  fokussierten Bereich frei; auf zu kleinen Flächen wird es ausgeblendet.
- `Editor-SalvageRaceGuidance1.log` meldet einen erfolgreichen Build;
  `SalvageRaceGuidance-Tests1` besteht alle fünf gezielten Tests, darunter
  Ankunftshinweis für alle drei Bauweisen und Radar-Geometrie. Beide Spielwege
  wurden mit dem neuen Build erneut ausgeführt und die aktualisierten
  Hinweise und die Radarposition im Windows-Spiel angesehen.

## Grenzen

Die sichtbare Abnahme erfolgte unter Windows mit einem Seed und allen drei
vorgegebenen Bauweisen. Eine vollständige Android-, Touch-, Gamepad- oder
LAN-Abnahme fand nicht statt.
