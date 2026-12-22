# Gefechtsbalance und Trefferzahlen großer Flotten – 21.12.2026

## Balance

Im erweiterten Kampfprofil wurden die Verteidigung von Halten (6 → 3 %) und Schirm (1 → 3 %), der Schadensabzug von Schirm (4 → 0 %) und der Schadensvorteil von Distanz gegen Halten (10 → 6 %) abgestimmt. Kinetische Waffen erhalten im erweiterten Profil zwei Prozentpunkte weniger Trefferchance; die Kampfabschätzung berücksichtigt denselben Wert. Plasmawaffen verwenden 46 % statt 48 % des zugrunde liegenden generierten Waffenwerts. Bei der Schirm-Reduktion von Plasma-Nachschaden wird im erweiterten Profil auf den nächsten ganzen Punkt gerundet, damit aus zwei Punkten nicht allein durch Abschneiden ein Punkt wird. Die ursprüngliche Plasma-Rundung im alten Profil bleibt erhalten. Der vorhandene Taktik-Gegenprüfungskorridor wurde nicht verändert. Bestehende Spielstände mit erweitertem Kampfprofil erhalten die neuen Werte; es gibt kein neues Speicherformat.

Vergleich: identische Testkonfiguration, je 5.760 Gefechte (drei Völker gegeneinander, 16 Taktikpaarungen, 40 Startwerte pro Paarung, authentische Startdesigns, Standardprofil). Die zusammengefasste Siegquote pro Spielervolk einschließlich Spiegelbegegnungen verändert sich wie folgt; Unentschieden bleiben im Nenner:

| Spielervolk | Vorher | Nachher |
| --- | ---: | ---: |
| Terranisch | 55,05 % | 51,61 % |
| Organisch | 47,76 % | 48,75 % |
| Kristallin | 51,41 % | 52,45 % |

Von 144 detaillierten Kombinationen lagen vorher fünf bei unter 10 % oder über 90 % Siegquote; nachher keine. Jede Kombination umfasst nur 40 Stichproben, diese Werte sind daher Schätzungen und keine Sicherheit für alle Designs und Flottengrößen. Kristalliner Vorstoß erreicht in der Stichprobe weiterhin 62,9 % gegen alle gegnerischen Völker und Taktiken. Die strenge Gesamtprüfung des Balancewerkzeugs bleibt `pass: false`; dies ist keine vollständige Balancefreigabe. Daten: `CombatFleet-BalanceExtended/tactic-balance.json`, `CombatBalance-Experiment5/tactic-balance.json`.

## Trefferzahlen

Bei mindestens zwölf Gefechtsteilnehmern werden die vorhandenen Einblendungen nach projizierten Textgrenzen in der freien Bildschirmfläche positioniert. Die Anordnung berücksichtigt Größe und Animation, wird bei Kamerabewegung aktualisiert und bevorzugt Abschüsse, Schildbrüche und kritische Treffer. Reicht der Platz nicht, werden weniger wichtige Zahlen vorübergehend ausgeblendet statt über anderen Zahlen dargestellt. Trefferereignisse, Effekte und Berichtsdaten bleiben unverändert. Treffer außerhalb der freien Ansicht werden weiterhin nicht als Zahlen an den Rand gedrängt.

## Spieltests

Editor-Spiel mit drei isolierten, vorbereiteten Spielständen, je 16 eigene und 16 gegnerische Kopien regulärer Startschiffe; Spieltempo im Gefecht 1×. Die Testflotten wurden für den Testaufbau erzeugt, nicht im Kampagnenverlauf gebaut.

| Volk | Taktik | Ergebnis | Dauer |
| --- | --- | --- | ---: |
| Terranisch | Vorstoß | Sieg, 8 von 16 überlebt | 7,7 s |
| Organisch | Schirm | Niederlage, 0 von 16 überlebt | 7,5 s |
| Kristallin | Vorstoß | Sieg, 3 von 16 überlebt | 10,2 s |

Aufnahmen `CombatBalance-Live/Terraner.jpg`, `Organisch.jpg`, `Kristallin.jpg`: In den betrachteten Kampfszenen waren die Zahlen voneinander getrennt. Dies sind einzelne Spieltests, keine vollständige Abnahme aller Bildschirmgrößen und Flottenzusammenstellungen.

## Technische Prüfung

- `Editor-BalanceReadout-3.log`: Editor-Build erfolgreich.
- `BalanceReadout-Regression2/index.json`: 12/12 erfolgreich, darunter die unveränderte Taktik-Gegenprüfung mit 576 gespiegelten Gefechten, alle drei Völker, der Zeitlimit-Regressionsfall, Trefferursprung und Schiffsabstand. Der neue Test prüft 16 gleichzeitige Trefferanzeigen auf Überschneidung bei Eintritt, Animation und Kameradrehung.
- `PaxCampaignTest`, `PaxCombatFeedbackTest` und `PaxCombatConsumerTest` nativ erfolgreich neu gebaut und ausgeführt.
