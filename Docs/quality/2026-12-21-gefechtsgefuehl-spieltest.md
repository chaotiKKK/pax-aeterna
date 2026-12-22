# Gefechtsdauer und Lesbarkeit – Spieltest

## Umsetzung

- Im aktuellen erweiterten Kampfbalance-Profil verursachen Schiffswaffen pro Treffer 70 % ihres bisherigen Katalogschadens (gerundet, mindestens 1). Diese Werte gelten für den Katalog und die Simulation gleichermaßen. Planetenbeschuss ist ausgenommen. Die Schadens- und Plasmakorrektur gilt nicht für das ältere Kampfprofil 0; die Schirmtaktik unten gilt auch dort in erweiterten Gefechten. Speicherfelder und -format wurden nicht erweitert; auch bereits gespeicherte Partien mit Profil 1 verwenden nach dem Update die geänderten Werte.
- Da längere Gefechte mehr sich aufsummierende Plasma-Nachschäden erzeugen, wird dieser Sekundäreffekt im aktuellen Profil auf 40 % des bisherigen Wertes gerundet (mindestens 1) gesetzt. Ein erster Versuch ohne diese Korrektur benachteiligte die anderen Völker in der Vergleichsmessung deutlich.
- Die Schirmtaktik hat sechs Prozent Hüllenschutz und keinen Abzug auf ihren Angriffsschaden; dies hält die vorhandene side-swapped Taktikprüfung im Zielbereich. Weitere Taktikwerte und die Feuerrate bleiben erhalten.
- Kampfschiffe im erweiterten Feedbackprofil werden größer gezeichnet (38 statt 32 Einheiten Darstellungsmaßstab); Trefferkerne, Schockwellen und Partikel bleiben länger sichtbar. Der bestehende Effektpool und die Bewegungs- und Komfortoptionen bleiben aktiv.
- Bei einer mittelgroßen Gefechtsansicht steht das Radar links, damit es weder die rechte Schiffsliste noch die Mitte verdeckt. Bei kleinen Fenstern gilt weiterhin die Platzprüfung und gegebenenfalls das Ausblenden.

## Drei manuelle Windows-Gefechte

Isoliertes Benutzerverzeichnis `CombatFeel-Live1/User`; Seed 42, acht Systeme, Grenzsektor, Admiral. Automatische Pause beim ersten Angriff, anschließend bei 1× gespielt; die Reise bis zum Gefecht war beschleunigt. Die Schiffslisten wurden für die Befehle benutzt.

| Volk | Ausprobierter Befehl | Ergebnis und beobachtete Gefechtsdauer |
| --- | --- | --- |
| Terranisch | Schirm | Sieg, 3,6 s |
| Organisch | Vorstoß | Sieg, 4,0 s |
| Kristallin | Distanz | Niederlage, 4,9 s |

Die Berichte nennen die Dauer in Simulationssekunden. Trefferzahlen, Hüllenanzeige und Waffen-/Taktikrückmeldung waren sichtbar. Die Bilder `CombatFeel-Live1/Terraner.jpg`, `Organisch.jpg` und `Kristallin.jpg` stammen aus diesen laufenden Gefechten. Beim organischen Vorstoß überdeckten sich die beiden Schiffsmodelle zeitweise optisch: größere Modelle verbessern nicht jede Nahkampfsituation. Die Begegnungen sind trotz Verlängerung weiterhin kurz; ein längeres Gefecht mit mehreren Schiffsklassen wurde nicht manuell gespielt.

## Vergleichsmessung

`PaxTacticBalance` mit identischem Seedblock, zwei Replikaten à zehn Seeds, Standardprofil, echten Starterausrüstungen und 3 × 3 Volkspaarungen sowie 4 × 4 Taktikpaarungen; 2.880 kontrollierte Flottengefechte pro Stand. Dauer in Simulationssekunden, pro Spieler-Volk über Gegner und Taktiken gemittelt:

| Volk | Vorher | Nachher | Siegquote vorher → nachher |
| --- | ---: | ---: | ---: |
| Terranisch | 3,62 s | 5,30 s | 55,2 % → 53,4 % |
| Organisch | 3,72 s | 5,18 s | 52,3 % → 55,4 % |
| Kristallin | 3,90 s | 4,89 s | 50,9 % → 48,6 % |

Die beiden Läufe sind deterministisch. Sie sind eine kleine Vergleichsstichprobe und **kein bestandener vollständiger Balance-Nachweis**: Die strenge Bandprüfung meldet bei beiden Läufen `pass=false`; die Stichprobe ist für die engen Konfidenzgrenzen pro Einzelpaarung zu klein. Die separat automatisierte deterministische Taktikprüfung mit 576 seitengewechselten Duellen und den vorhandenen Grenzwerten besteht. Ein großer Lauf über alle Profile, weitere Schiffsklassen und menschliche Mehrspielerpartien bleiben offen.

## Prüfungen

- Editor-Build `Editor-CombatFeel-5.log`: `Result: Succeeded`.
- `CombatFeel-Tests4/index.json`: 5/5, darunter BalanceLayer, DecisionWindow, TacticCounterMatrix, TacticRaceMatrix und ProjectileArrival.
- `CombatFeel-Tests1/index.json`: 16/17 in der ersten Reihe; der einzige Fehler war der Test ProjectileArrival, dessen Wartezeit nach der verlängerten Trefferanimation zu kurz war. Die aktualisierte Prüfung ist in Tests4 erfolgreich. Enthaltene Freiraum-, Kamerarahmen-, Trefferanzeige-, Effektpool- und Reduced-Motion-Prüfungen waren in Tests1 erfolgreich.
- `PaxCampaignTest`, `PaxCombatFeedbackTest` und `PaxCombatConsumerTest`: jeweils Exit 0 auf dem letzten Simulationsstand. Die sieben Python-Tests des bestehenden generierten Kampfbalance-Katalogs bestanden; dessen zugrunde liegende Quelldaten wurden nicht verändert.
- `Development/Source` und `Project/Source`: 380 Dateien, inhaltlich identisch; `git diff --check` erfolgreich. Die Testinstanz wurde über das Menü geschlossen.
