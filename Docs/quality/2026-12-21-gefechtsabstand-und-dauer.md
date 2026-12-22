# Gefechtsabstand und längere Kämpfe – 21.12.2026

## Änderung

Sichtbare Kampfschiffe werden anhand ihrer auf die aktuelle Kamera projizierten Modellgrenzen angeordnet. Der Abstand wird beim Bewegen und Drehen der Kampfkamera aktualisiert. Die Verschiebung betrifft nur die Darstellung: Simulationspositionen, Befehle und gespeicherter Zustand bleiben erhalten. Auswahl, Geschossursprung und Trefferfolgen berücksichtigen die sichtbare Position. Sehr große, dicht gedrängte Formationen können bei der Anordnung über den Bildrand hinausreichen; eine vollständige manuelle Abnahme solcher Extremsituationen steht aus.

Im erweiterten Balancing wurden die erzeugten Schadenswerte von Schiffswaffen reduziert (kinetisch auf 49 %, Plasma auf 48 %, andere Waffen auf 45 % der Ausgangswerte, jeweils gerundet; Bombardement ausgenommen). Der Plasma-Nachbrennschaden wurde auf 18 % angepasst. Vorstoß und Schirm wurden für die längeren Gefechte nachkalibriert. Bestehende Spielstände mit erweitertem Kampfprofil erhalten die neuen Werte; das Speicherformat wurde nicht geändert. Das alte Schadensprofil bleibt für Waffenwerte erhalten.

## Direkter Spieltest

Je ein neues Kampagnenspiel mit Seed 42, acht Systemen, Grenzsektor-Krise und Admiral-Schwierigkeit; bis zum Kampf beschleunigt, das Gefecht selbst bei 1×. Die Kampfberichte zeigen:

| Volk | Taktik | Dauer | Ergebnis |
| --- | --- | ---: | --- |
| Terranisch | Vorstoß | 8,3 s | Sieg |
| Organisch | Vorstoß | 5,6 s | Sieg |
| Kristallin | Distanz | 7,0 s | Niederlage |

Die Modelle blieben in diesen drei kleinen Gefechten sichtbar getrennt; insbesondere der organische Nahkampf wurde während des Vorstoßes betrachtet. Aufnahmen liegen in `CombatSpace-LiveFinal/Terraner.jpg`, `Organisch.jpg` und `Kristallin.jpg`. Dies sind einzelne Spielsituationen, keine vollständige Abnahme aller Flottengrößen.

## Automatische Prüfungen

- Unreal-Editor-Build `Editor-CombatSpace-7.log`: erfolgreich.
- `CombatSpace-RegressionFinal2/index.json`: 19 von 19 Tests erfolgreich. Darunter 32 überlagerte projizierte Schiffsgrenzen, umgekehrte Eingabereihenfolge, Kameradrehung im pausierten Gefecht, unveränderter Simulationszustand, Auswahl sowie Geschossstart und -treffer an den sichtbaren Schiffen. Weitere Prüfungen betreffen Kampfkamera, Taktiken und Treffereffekte.
- Native Tests `PaxCampaignTest`, `PaxCombatFeedbackTest` und `PaxCombatConsumerTest` auf dem finalen Stand neu gebaut und erfolgreich ausgeführt.
- `Development/Source` und `Project/Source`: 381 Dateien je Seite, identisch. `git diff --check`: erfolgreich.
- Kleine Balance-Stichprobe `CombatSpace-BalancePlasma48/tactic-balance.json`: 2.880 Gefechte, drei Völker gegeneinander, je vier Taktiken, zwei Wiederholungen und ausschließlich das Standardprofil. Die mittlere Dauer lag je Spielervolk bei etwa 7,3–7,6 s; vor der Änderung lag sie in der vergleichbaren Stichprobe bei etwa 4,9–5,3 s. Die Siegquoten lagen bei etwa 54,9 % terranisch, 47,6 % organisch und 50,3 % kristallin. Die Stichprobe enthält einzelne Zeitlimitfälle und erfüllt die strengen Gesamtkriterien des Balance-Werkzeugs nicht (`pass: false`); sie ist keine vollständige Balance-Freigabe. Die separate deterministische Taktik-Gegenprüfung bestand.
