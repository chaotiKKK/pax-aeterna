# Echtzeitgefechte: Stillstände und Großflotten – 21.12.2026

## Ursache und Korrektur

In der vorherigen Balance-Stichprobe wurde mit Seed `432903741` ein Fall reproduziert, in dem zwei angeschlagene Schiffe auf „Halten“ an ihren alten Feuerpunkten stehen blieben. Die Entfernung betrug etwa 2.517 bei 2.500 Waffenreichweite; beide warteten bis zum Sicherheitszeitlimit. Wenn der bisherige Bewegungsbefehl abgeschlossen ist und kein verfolgbarer Gegner in Waffenreichweite liegt, richtet „Halten“ nun einen neuen Feuerpunkt zum nächsten Ziel ein. Ein laufender manueller Bewegungsbefehl wird zuerst ausgeführt. Der bestehende 300-Sekunden-Schutz bleibt für andere echte Pattsituationen erhalten.

Die ursprüngliche Vergleichsreihe wurde mit denselben Parametern erneut ausgeführt: 2.880 Gefechte, drei Spielervölker gegen drei Gegnervölker, vier Taktiken, zwei Wiederholungen und Standardprofil. Vorher wurde ein Zeitlimitfall protokolliert; danach keiner, die längste gemessene Dauer betrug 138 Ticks beziehungsweise 13,8 simulierte Sekunden. Das ist eine begrenzte Stichprobe; es ist keine Garantie gegen jedes mögliche Patt. Die strenge Gesamt-Balanceprüfung meldet weiterhin `pass: false` und ist damit nicht freigegeben.

Eine zusätzliche Stichprobe mit 5.760 Gefechten und mehr Startwerten erreichte ebenfalls kein Zeitlimit; die längste gemessene Dauer betrug 152 Ticks beziehungsweise 15,2 simulierte Sekunden. Auch hier bleibt die strenge Balance-Gesamtprüfung bei `pass: false`. Ergebnisdatei: `CombatFleet-BalanceExtended/tactic-balance.json`.


## Bedienung und Darstellung

Die Schaltfläche „Alle Kampfschiffe wählen“ erfasst eigene lebende Teilnehmer des angezeigten Gefechts bis zur bestehenden Grenze von 64 Schiffen. Taktik, Ziel und Rückzug verwenden bei Mehrfachauswahl die bereits vorhandenen atomaren Gruppenbefehle; die Auswahlgröße wird angezeigt. Distanzhalten bleibt gemäß den bestehenden Regeln ein Einzelbefehl und ist bei Gruppenauswahl deaktiviert. Bei großen Gefechten werden Trefferzahlen für Ziele außerhalb der freien Gefechtsansicht nicht mehr auf den Bildschirmrand zusammengedrängt; Treffer, Effekte, Audio und Gefechtsbericht bleiben erhalten.

## Direkte Spieltests

Teststand: Editor-Spiel im isolierten Benutzerverzeichnis, vorbereitete, erfolgreich deserialisierte Spielstände mit jeweils 16 eigenen und 16 gegnerischen Kopien regulärer Startschiffe. Diese wurden als Testaufbau eingesetzt und nicht über eine natürlich gespielte Kampagne gebaut. Gefechte bei 1×; die eigene Gruppe wurde über die neue Schaltfläche ausgewählt und per taktischer Schaltfläche befehligt.

| Spielervolk | Taktik | Ergebnis | Dauer |
| --- | --- | --- | ---: |
| Terranisch | Vorstoß | Sieg, 7 von 16 überlebt | 7,7 s |
| Organisch | Schirm | Niederlage, 0 von 16 überlebt | 9,2 s |
| Kristallin | Vorstoß | Sieg, 1 von 16 überlebt | 10,8 s |

Die drei Läufe wurden auf dem letzten Build wiederholt. Bilder: `CombatFleet-Live/Final-Terraner.jpg`, `Final-Organisch.jpg`, `Final-Kristallin.jpg`. Am Rand entsteht keine vergleichbare Zahlenwand mehr; eng beieinanderliegende Trefferzahlen können sich in der Bildmitte noch überlagern. In dieser Nahansicht liegen nicht alle 32 Schiffe gleichzeitig im Bild; das Gefechtsradar zeigt die größere Formation.

## Prüfungen

- Editor-Build `Editor-CombatFleet-Control-4.log`: erfolgreich.
- `CombatFleet-Control-Regression3/index.json`: 10/10 erfolgreich; einschließlich Reproduktion des Stillstands, atomarer Gruppenbefehle für Taktik, Ziel und Rückzug, Abstände der projizierten Schiffe, Geschossursprung/-treffer und begrenzte Trefferanzeigen.
- `PaxCampaignTest`, `PaxCombatFeedbackTest` und `PaxCombatConsumerTest` nativ neu gebaut und erfolgreich ausgeführt.
- Die beiden Source-Bäume enthalten je 381 identische Dateien; `git diff --check` ist erfolgreich. Eigene Unreal-Prozesse wurden beendet.
