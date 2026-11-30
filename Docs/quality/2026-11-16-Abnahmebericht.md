# Pax Aeterna – Abnahme des ersten modernen Ausbaus

> **Historischer Prüfstand des ersten Ausbaus vom 16. November 2026.**
> Dieser Bericht bleibt als Nachweis des damaligen Umfangs erhalten. Aktueller
> Kampagnenumfang, drei Rassen, Forschung, Flotten, Holotisch und laufende
> Windows-Auslieferungsabnahme stehen im
> [Kampagnenbericht vom 17. November](2026-11-17-Kampagnen-Abnahme.md).
> Die folgenden Testzahlen und Performancewerte gelten für den damaligen Stand,
> nicht für den aktuellen Kampagnenkandidaten. Auch damalige offene Punkte sind
> historische Angaben; ihren heutigen Status führt der neue Bericht.

Stand: 16. November 2026. Der freigegebene erste Ausbau ist implementiert und
automatisiert geprüft. **Spiellicht und eigenständige Windows-Paketabnahme sind
noch in Arbeit; die unten stehende Messung ist der Zwischenstand vor dem letzten
Lichtabgleich und wird vor Abschluss ersetzt.**

## Ergebnis und Spielrichtung

Die Galaxie bleibt eine ruhige, dunkle Sternkarte mit blauem Navigationsraster,
benannten Systemen und klarer Hierarchie Galaxie → System → Planet. Das orientiert
sich an der Bedienidee von Pax Imperia. Modelle und Texturen wurden eigenständig
lokal erzeugt. Originaldateien des Vorbilds werden nicht benötigt.

Korvette und Kreuzer besitzen ausgearbeitete Silhouetten, gemeinsame PBR-Oberflächen,
Fraktionsakzente und drei Detailstufen. Fels-, Ozean- und Gasplaneten verwenden
unterschiedliche Oberflächen; der Ozeanplanet erhält Wolken und Atmosphäre.
Spiel, Gefecht und LookDev verwenden dieselbe Assetbibliothek. Bearbeitbare
Blender-Quellen bleiben unter `Tools/blender/source` erhalten.

Kamera, Maus-/Touch-Auswahl und Systemwechsel sind korrigiert. F bzw. Doppelklick
fokussiert das System, Pos1 öffnet die Übersicht. Die Sternnamen folgen der Kamera
und halten ungefähr 17 Pixel Höhe. HUD und Spiel verwenden gemeinsam dieselbe
Session, Karte, Kamera und Renderpipeline. Taktikwahl startet das Gefecht;
Tempo, Überspringen, Abschluss und Kamerarückkehr sind verbunden. Effekte verwenden
lokale Koordinaten, begrenzte Lebenszeiten und höchstens 200 Pool-Einträge.

## Prüfungen

| Prüfung | Ergebnis | Beleg |
|---|---|---|
| Unreal Editor Development | Erfolgreich gebaut | `Saved/QualityUpgrade/tests-green/label-green-build.log` |
| Gesamte Pax-Automation | **63/63 erfolgreich**, 0 fehlgeschlagen/ausstehend | [Release-Report](../../Saved/QualityUpgrade/tests-green/release-automation/index.json) |
| Enginefreie Simulation | CTest **1/1 erfolgreich** | `Saved/QualityUpgrade/tests-green/sim-test.xml` |
| Portable Pipeline | Python **15/15 erfolgreich** | `Tools/tests` und Analyse-Arbeitsordner `audit/2026-11-16/pipeline-tests-green.log` |
| Blender/FBX | 10 Quellen, 10 Exporte, 11 Texturen; Hashes/UVs/LODs/Bounds geprüft | [Asset-Abnahme](2026-11-16-asset-acceptance.md) |
| Echter Unreal-Import | 21 Assets validiert; fehlende/defekte Quellen erhalten alle 16 ursprünglichen kanonischen Dateien | `Saved/PaxImport/latest-success.json`, `Saved/QualityUpgrade/import-validation` |
| Rollback nach Promotion | Geometrie, Materialien, UVs und tatsächliche Kollisionsstruktur wiederhergestellt | `Saved/PaxImport/rollback_20261116T160618_355bb143.json` |
| Materialien | Alle sieben Graphen erst im Staging, dann produktiv gebaut; keine Shaderfehler im frischen Testlauf | `Saved/QualityUpgrade/import-validation/prepare-materials-v4.log` |

62 Unreal-Tests liefen ohne Warnung. Ein Test erzeugt absichtlich die Warnung für
den unbekannten Gebäudetyp 99. Die Tests verwenden `-culture=en`, damit die separaten
Engine-Startup-Smoke-Tests nicht an lokalisierten Meldungen scheitern. Die
projektspezifischen UI-Texte bleiben deutsch. Rotzustände der neuen Regressionen
wurden vor den Korrekturen tatsächlich ausgeführt und aufbewahrt.

## Vergleichbare Performance

Ausgangspunkt ist das gesicherte Git-Archiv `fd89527` mit separat verifiziertem
ursprünglichem Content. Nur die identische Messinstrumentierung wurde in die
rekonstruierte Baseline übertragen: SHA256
`DF6CDA3419CF32D806B763EF98568F38C138345209B0CE7B47D3BBF5D580AC2C`.

Beide Fassungen liefen dreimal mit zehn Sekunden Aufwärmen und jeweils 60 Sekunden
Messzeit. `Pax.Demo.FixedBattle.v2` fixiert Acht-Runden-Protokoll, Kamera, FOV und
Viewport. Plattform: Unreal 5.8.3, D3D12/SM5, RTX 5070 Laptop GPU, Ryzen AI 7 350,
32 GB RAM, Netzbetrieb, unveränderter ausgeglichener Windows-Energieplan.
Alle `sg.*`-Qualitätswerte stehen auf 3, 1920×1080, primäre und sekundäre
Auflösung 100 %, dynamische Auflösung aus, VSync und FPS-Limit aus.

| Kennzahl | Ausgangsstand | Neuer Ausbau |
|---|---:|---:|
| Median der mittleren FPS pro Lauf | 201,93 | **240,49** |
| Framezeit p50, alle Frames | 4,971 ms | **4,142 ms** |
| Framezeit p95, alle Frames | 6,024 ms | **5,015 ms** |
| Framezeit p99, alle Frames | 6,433 ms | **5,455 ms** |
| GameThread p95, Median der Läufe | **2,853 ms** | 3,045 ms |
| RenderThread p95, Median der Läufe | 5,980 ms | **5,014 ms** |
| GPU p95, Median der Läufe | 4,760 ms | **3,917 ms** |
| Prozess-RAM, Median | 2218 MiB | **2129 MiB** |

Das Gesamtpaket erzielt im Szenario **19,1 % mehr FPS** und **16,8 % geringere
p95-Framezeit**. Die GameThread-Zeit steigt um etwa 6,7 %; nicht jede Teilmetrik
verbessert sich. Alle drei neuen p95-Framezeiten liegen zwischen 4,929 und 5,087 ms
und damit deutlich unter dem Ziel von 16,67 ms für 60 FPS.

36.176 Baseline- und 43.414 Kandidatenframes wurden aus CSV neu berechnet und gegen
JSON geprüft. Ein unabhängiger Review bestätigt alle Werte, Profilgleichheit und
24 Artefakthashes. [Vergleich mit Rohdatenverweisen](../../Saved/QualityUpgrade/benchmarks/comparison-v2.json).
Die Hashes dokumentieren den Zustand bei der Auswertung. Frühere vorläufige
Messungen mit unterschiedlicher Kamera werden nicht als Vergleich verwendet.

**Messgrenze:** Offscreen-Engine-Frameintervalle und asynchrone CPU-/GPU-Werte.
Dies misst keine Display-Präsentationslatenz und garantiert keine Bildrate für
beliebig große Galaxien, andere Rechner oder spätere Spielfunktionen.

## Windows-Lieferung und Grenzen

Cook/Stage/Archive und sichtbare Bedienprüfung werden nach ihrem Abschluss hier
eingetragen. [Bedienhinweise](Windows-Spielabschnitt.txt).

Vollständiger LAN-Transport, vollständige Wirtschaftsüberarbeitung und reale
Android-Geräteabnahme bleiben spätere Meilensteine. Das Ergebnis ist der
freigegebene erste Qualitätsausbau, kein fertig produziertes AAA-Vollspiel.
Die Gefechte verwenden weiterhin die Flotten des vorhandenen Spielabschnitts.

Der ursprüngliche Stand ist unter `Saved/Backups/2026-11-16-upgrade-baseline`
gesichert. Da `Content` Git-ignoriert ist, reicht eine Git-Rücknahme für Assets
allein nicht. [Pipeline und Wiederherstellung](../Assetpipeline-und-Wiederherstellung.md).
Keine fremden Prozesse beendet, keine kostenpflichtigen Provider benutzt, kein
Commit oder Push erstellt.
