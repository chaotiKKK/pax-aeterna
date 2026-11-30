# Abschuss-Schockwelle — Arbeitsstand

## Fortsetzung am 29.11.

Die an den Nutzer übergebene Beta wurde auf dessen ausdrücklichen Auftrag
regulär über ihr Spielfenster beendet. PID 42272 ist nicht mehr live; das Log
bestätigt `Game engine shut down` und `Exiting`.

Der native Pin `ShockwaveReadability` war vor der Laufzeitänderung rot: fehlende
Materialparameter und fehlender Fade-Kanal. Der zusätzliche Pin
`ShockwaveInstanceIsolation` war ebenfalls rot: Schildringe besaßen keine
individuellen RGB-/Fade-Daten. Beide Testquellen wurden tatsächlich kompiliert.

Die neue Laufzeit wurde danach in `PaxCombatFeedbackVisuals.cpp` kompiliert:
Radiuskompensation 1,25, vier Instanzkanäle, quadratisches Ausblenden von 1 auf 0,
Reset beim Verwerfen und Wiederverwenden, getrennte Farben gleichzeitiger
Schildringe. Transform- und Datenänderungen markieren den Renderzustand einmal
pro Durchlauf. Das alte UAsset liegt gehasht außerhalb von Content als Backup.
Der neue Graph wurde im initialisierten unsichtbaren Unreal Editor authoriert.
Neuer UAsset-SHA-256: `90c483a05ce1e18e247712a2be596b481db44aa6e542ce70be8342dc9f5cd1e6`.

Der gezielte native Lauf ist mit **14 Success, 0 Warnungen, 0 Failed, 0 NotRun**
grün. Die drei tatsächlichen Materialgraph-Prüfungen und 44 portable
Release-Prüfungen bestehen ebenfalls. Reale Gefechts-Captures bei
700/6000/12000/45000 cm laufen; die visuelle Abnahme steht noch aus.

Aktuelle Belege: `D:/PaxAeterna-Work/Shockwave-20261129/` mit
`editor-build-red.log`, `native-red/index.json`, `isolation-red/index.json`,
`editor-build-green.log`, `material-backup.json`, `material-author.log` und
`native-green/index.json`. Das bisherige Beta-ZIP wurde nicht verändert.
Keine neuen Meshy-Aufträge. Gemeinsame Windows-/Android-Pakete folgen nach
der Bildabnahme und dem erneuten Versiegeln des aktuellen Quellstands.

Die folgenden Abschnitte dokumentieren den historischen Ausgangsstand vom 28.11.

## Nachgewiesene Ursache

Der bisherige Materialgraph setzt den Ring auf UV-Radius 0,5 und verwendet
eine Halbbande von 0,105. Sein Auslauf reicht damit über die Sprite-Fläche
hinaus und wird an deren vier Rändern abgeschnitten. Der bisherige Gain ist 3,4.
Die letzte native Gefechtsserie unter
`D:/PaxAeterna-Work/Debris-20261128-r4/battle-capture-final*` zeigt den Fehler.

## Aktuell geändert

`Tools/unreal/Import/pax_ripple_ring_material.py` erzeugt nun einen Graph mit
UV-Radius 0,40, Halbbande 0,035, Gain 1,6 und einem eigenen Fade-Kanal auf
PerInstanceCustomData 3. Das bestehende Asset wird beim späteren Authoring
in seiner Identität erhalten. **Das Authoring wurde noch nicht ausgeführt.**

Der portable Test führt den tatsächlichen Authoring-Code mit einem Graph-Recorder
aus und wertet dessen Verbindungen aus. Drei Prüfungen belegen den transparenten
Sprite-Rand, die freie Mitte und den sichtbaren, begrenzten und ausblendbaren Ring.
Vor der Änderung wurden Randabschneiden und Gain 3,4 tatsächlich als Fehler
gemeldet; nach der Änderung sind alle drei Prüfungen grün. Das ist Shader-Mathematik,
keine GPU-/Unreal-Abnahme.

Ein neuer nativer Pin `Pax.Campaign.Visual.ShockwaveReadability` ist als Testquelle
vorbereitet. Er wurde noch nicht kompiliert oder ausgeführt.

## Zwingend als Nächstes

1. Nach regulärem Ende der an den Nutzer übergebenen Beta: Editor-Build und den
   neuen nativen Pin gegen das unveränderte Material/C++ ausführen; RED sichern.
2. C++ auf UV-Radius 0,4 abstimmen: sichtbarer Radius eines 100-cm-Planes ist
   `40 * scale`, also bisherige Radius/50-Skalierung mit exakt 1,25 kompensieren.
3. Druck- und Barriereringe erhalten vier Datenkanäle je Instanz. Initiales Fade 1,
   zeitliches Abblenden und Fade 0 bei Retirement. Bestehende RGB-Tints erhalten.
   Die Barriere soll ebenfalls pro Instanz statt über einen globalen Materialtint
   gefärbt werden, damit gleichzeitige Treffer ihre eigene Waffenfarbe behalten.
4. Material-UAsset vor dem Authoring außerhalb von Content sichern; Graph über
   `-ExecutePythonScript` im vollständig initialisierten, unsichtbaren Editor authoren.
5. Native Regressionen und echte Captures bei 700/6000/12000/45000 cm, mit Prüfung
   von Trümmern, freier Bildmitte, weichem Rand, Farbidentität und End-of-Life.

Das Materialscript allein darf noch nicht als fertige Änderung importiert werden:
die C++-Skalierung und die Fade-Daten sind noch ausstehend.

## Prozessstand

Die Windows-Beta PID 42272 unter
`D:/PaxAeterna-Beta-0.7.4-Beta2/Windows` läuft weiterhin und wurde dem Nutzer zum
Spielen übergeben. Eine Rückfrage zum regulären Ende ist offen. Diese Instanz
wird nicht automatisch geschlossen. Neue Engine-/Blender-Prozesse werden bis
dahin wegen des bestehenden Projektschutzes nicht gestartet.

Die laufende Beta und ihr verifiziertes ZIP wurden durch diesen Arbeitsblock
nicht verändert. Keine kostenpflichtige Meshy-Generierung, kein Commit, kein Push.

## Nachweise

- `D:/PaxAeterna-Work/Shockwave-20261128/shader-footprint-red.log`
- `D:/PaxAeterna-Work/Shockwave-20261128/shader-footprint-green.log`
- `Tools/tests/test_ripple_material_footprint.py`
- `Source/PaxTests/PaxCombatFeedbackVisualTests.cpp`
