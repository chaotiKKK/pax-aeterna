# Gefechtsbalance und Ausbreitung

## Regeln

Neue Kolonien müssen im System einer eigenen lebenden Kolonie oder in einem direkt verbundenen System liegen. Eroberte oder ältere, isolierte Kolonien bleiben erhalten und können als Ausgangspunkt dienen. Die KI berücksichtigt dieselbe Grenze bei Zielen und beim Bau weiterer Archen.

Pro Bewegungs-, Navigations- oder Angriffsbefehl sind maximal drei Verbindungen zulässig. Zweifache und dreifache Distanzen erhalten gegenüber der vorherigen Ladezeit einen Aufschlag von 25 % beziehungsweise 50 %. Die Reise bleibt ein direkter Flug; Zwischenstationen werden nicht automatisch angeflogen und es gibt dort keine automatische Begegnung. Reisevorschau und Gruppenbefehle verwenden dieselbe Simulation. Laufende Flüge in gespeicherten Spielen werden nicht abgebrochen.

Bei neuen Free-Travel-Partien wird die Position der Heimatwelten unter den bereits erzeugten Positionen so gewählt, dass ihre Entfernung über die Verbindungskarte nach Möglichkeit steigt. Die System- und Planeten-IDs bleiben gleich. Alte Spielstände behalten ihre gespeicherten Koordinaten. Die Optimierung garantiert keinen Abstand von vier Verbindungen auf jeder Karte.

## Gefechtsvergleich

Die 5.760 Vergleichsgefechte pro Stand verwenden Standardregeln, sechs native Startschiffe pro Seite, drei Bauweisen, alle 16 Taktikpaarungen und 40 Seeds. Vorstoßgeschwindigkeit 110 → 104 Prozent, Trefferbonus von Schirm gegen Vorstoß 3 → 5 Prozentpunkte. Kristalliner Vorstoß: 302/480 Siege (62,9 %) → 282/480 (58,8 %); gegen Halten 77,5 % → 70,0 %, gegen Schirm 68,3 % → 62,5 %. Alle kristallinen Taktiken zusammen: 52,4 % → 51,4 %. Die strenge Gesamtmatrix ist weiterhin nicht vollständig bestanden; die einzelnen Wiederholungen bestehen. Das sind Simulationsergebnisse und keine Aussage über alle Flottengrößen, Ausrüstungen oder Spielstile.

## Prüfungen

Der portable Test `PaxFrontierRangeTest` prüft drei Völker und zwölf Seeds mit je 32 Systemen: zulässige Drei-Verbindungs-Flüge, abgewiesene weitere Ziele, atomare Gruppenbefehle, Speicher-Rundlauf und benachbarte Kolonisierung. Die Heimatwelten lagen in dieser Stichprobe danach 0/36 statt zuvor 18/36 innerhalb von drei Verbindungen. Ein unabhängiger Generatorvergleich mit 100 Seeds ergab für 8 Systeme 97 → 38, für 16 Systeme 79 → 0 und für 32 Systeme 69 → 0 Heimatwelten innerhalb von drei Verbindungen. Kleine Karten erlauben also weiterhin frühe Begegnungen.

Im Windows-Spiel liefen drei vorbereitete 16-gegen-16-Gefechte mit Vorstoß durch: Terranisch gegen Organisch gewann mit 8 Überlebenden nach 7,7 s; Organisch gegen Kristallin verlor nach 6,8 s; Kristallin gegen Terranisch gewann mit 3 Überlebenden nach 10,3 s. Diese Einzelbeobachtungen beweisen keine allgemeine Balance. Gerade große Flotten kämpfen hier weiterhin sehr kurz.

In einer neu gestarteten 32-System-Partie wurde ein erlaubter Flug nach Vega angenommen und die Arche beim Flug zum vier Verbindungen entfernten Nunki abgewiesen. Der anfangs abgeschnittene Text wurde verkürzt und im Spiel erneut sichtbar geprüft. Die Kolonieregel ist in der Simulation und der Unreal-Oberflächenregression geprüft; eine vollständige manuelle Kolonisierung über mehrere Systeme wurde nicht durchgespielt.
