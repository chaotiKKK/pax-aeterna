# Balance-Report: Rassen × Taktik-Archetypen

Stand: 2026-12-01 · generiert aus den finalen Headless-Läufen.

Dieser Report ist die überprüfbare Bilanz des Taktik-/Rassen-Passes. Er wird
nicht von Hand gepflegt: `Tools/balance/generate_balance_report.py` liest die
`tactic-balance.json`-Artefakte und die Produktionsmatrix und schreibt diesen
Text sowie die Zell-CSVs neu. Alle Prozentwerte sind Siege geteilt durch alle
Kämpfe; Unentschieden bleiben im Nenner und zählen weder als Sieg noch als
Niederlage. Die **vollständige Matrix** umfasst 144 eindeutige
Rassenpaar × Taktik-Zellen; die Profilauflösung mit 432 Zellen
steht zusätzlich in `native-cells.csv`.

## 1. Ergebnis

| Prüfung | Ziel | Ergebnis |
| --- | --- | --- |
| Taktik-Paarung, aggregiert (Hauptmatrix) | 95-%-Wilson-CI vollständig in **33–67 %** | bestanden |
| Taktik je Rasse (Doktrin) | **40–60 %** | bestanden |
| Rassenpaar-Doktrin | **33–67 %** | bestanden |
| Einzelne Rassenpaar × Taktik-Zelle | **5–95 %** Near-Lock-Guard | bestanden |
| Determinismus | gleicher Seed → gleiches Ergebnis | ja |
| Replikate | getrennte Seed-Blöcke, keine Überschneidung | ja |

**Fazit:** `pass=True`; stärkste Doktrin **KeepRange**
(54.91 %), schwächste **Breakthrough** (46.39 %),
Spanne **8.52 pp**. Entscheidungsvielfalt der 144 Zellen:
**0.572–0.743** (normalisierte Shannon-Entropie der
Ausgänge Sieg/Niederlage/Draw; 1,0 = maximal gemischt, 0 = nur ein Ausgang).

## 2. Methode

- Kontrollierte Matrix: `Tools/cmake/PaxTacticBalance/TacticBalanceHarness.cpp`
  mit `--loadout=native` (echte Starterhüllen, Waffen und Rassenpakete).
- 3 Rassen × 3 Gegnerrassen
  × 4 × 4 Taktiken × 3 Profile
  × 200 Seeds × 2 Seitenwechsel × 3 Replikate.
- **259,200 Kämpfe** in der Profilauflösung; **144** Zellen in der
  aggregierten Rassenpaar × Taktik-Matrix.
- Profile: standard, aggressive, defensive. Sie teilen dieselbe Eröffnungsgeometrie;
  der Report behauptet keine separaten AI-Verhalten.
- Seed-Basis: `850000`; Replikate:
  `3` Blöcke, `9,600`
  Seeds, Überlappung `0`.
- Reproduktion:
  `PaxTacticBalance --seeds=200 --repeats=3 --seed-base=850000 --profiles=all --loadout=native`.

## 3. Hauptmatrix (alle Rassen, alle Profile)

| Spieler \ Gegner | Hold | Breakthrough | Shield | KeepRange |
| --- | --- | --- | --- | --- |
| Hold | 51.69 % [50.9, 52.5] | 48.56 % [47.8, 49.3] | 53.31 % [52.5, 54.1] | 38.72 % [38.0, 39.5] |
| Breakthrough | 52.22 % [51.5, 53.0] | 48.63 % [47.9, 49.4] | 42.17 % [41.4, 42.9] | 42.54 % [41.8, 43.3] |
| Shield | 46.76 % [46.0, 47.5] | 54.50 % [53.7, 55.3] | 48.48 % [47.7, 49.3] | 45.81 % [45.0, 46.6] |
| KeepRange | 60.52 % [59.8, 61.3] | 53.28 % [52.5, 54.0] | 55.87 % [55.1, 56.6] | 49.98 % [49.2, 50.8] |

| Taktik | Siegquote | 95-%-CI | Ø Ticks | Entscheidungsvielfalt | Ø Verluste |
| --- | --- | --- | --- | --- | --- |
| Hold | 48.07 % | [47.7, 48.5] | 39.03 | 0.669 | 4.57 |
| Breakthrough | 46.39 % | [46.0, 46.8] | 35.70 | 0.664 | 4.69 |
| Shield | 48.89 % | [48.5, 49.3] | 36.89 | 0.661 | 4.59 |
| KeepRange | 54.91 % | [54.5, 55.3] | 37.30 | 0.655 | 4.33 |

## 4. Rasse × Taktik (kompakte Archetypen-Matrix)

Die geforderte Rasse-×-Taktik-Sicht steht zuerst als Pivot-Tabelle. Jede Zelle
enthält Siegquote und Bandstatus; die Detailzeilen darunter liefern CI,
Entscheidungsvielfalt und Dauer je Zelle.

| Rasse | Hold | Breakthrough | Shield | KeepRange |
| --- | --- | --- | --- | --- |
| Terranisch | 50.22 % ok | 44.33 % ok | 49.25 % ok | 54.71 % ok |
| Organisch gewachsen | 47.36 % ok | 51.40 % ok | 44.97 % ok | 54.24 % ok |
| Kristallin | 46.62 % ok | 43.43 % ok | 52.44 % ok | 55.79 % ok |

| Taktik | Archetyp |
| --- | --- |
| Hold | Defensiv / Turtling |
| Breakthrough | Aggressiv / Eskorte |
| Shield | Schildwall / Geleitschutz |
| KeepRange | Fernkampf / Artillerie |

Die Engine besitzt vier kämpfbare Doktrinen. **Mobilität/Flanken** ist die
Geschwindigkeits- und Schließachse von `Breakthrough`; **Wirtschaft/Aufbau**
ist eine strategische Kampagnenachse und keine eigene Gefechtsdoktrin. Beide
werden nicht als zusätzliche Save-Taktik erfunden. Die Produktionsmatrix in
Abschnitt 10 misst die wirtschaftliche Seite über Ressourcen-Telemetrie und
die echte Kampagnenflotte.

| Rasse | Taktik | Siegquote | 95-%-CI | Entscheidungsvielfalt | Ø Ticks |
| --- | --- | --- | --- | --- | --- |
| Terranisch | Hold | 50.22 % | [49.6, 50.9] | 0.666 | 38.8 |
| Terranisch | Breakthrough | 44.33 % | [43.7, 45.0] | 0.661 | 36.0 |
| Terranisch | Shield | 49.25 % | [48.6, 49.9] | 0.653 | 37.0 |
| Terranisch | KeepRange | 54.71 % | [54.0, 55.4] | 0.649 | 37.4 |
| Organisch gewachsen | Hold | 47.36 % | [46.7, 48.0] | 0.668 | 39.8 |
| Organisch gewachsen | Breakthrough | 51.40 % | [50.7, 52.1] | 0.671 | 35.9 |
| Organisch gewachsen | Shield | 44.97 % | [44.3, 45.6] | 0.667 | 37.9 |
| Organisch gewachsen | KeepRange | 54.24 % | [53.6, 54.9] | 0.659 | 38.1 |
| Kristallin | Hold | 46.62 % | [46.0, 47.3] | 0.673 | 38.6 |
| Kristallin | Breakthrough | 43.43 % | [42.8, 44.1] | 0.654 | 35.2 |
| Kristallin | Shield | 52.44 % | [51.8, 53.1] | 0.658 | 35.8 |
| Kristallin | KeepRange | 55.79 % | [55.1, 56.5] | 0.655 | 36.4 |

## 5. Vollständige Rassenpaar × Taktik-Matrix

Jede Zeile ist eine eindeutige Zelle: Spieler-Rasse, Gegner-Rasse, Spieler-Taktik,
Gegner-Taktik. `Siege` ist `Siege / Kämpfe`; die Quote enthält Draws im Nenner.
`Entscheidungsvielfalt` ist die normalisierte Shannon-Entropie der drei Ausgänge.
`⚠ Problem` markiert Zellen außerhalb 33–67 %, `⛔ Near-Lock` außerhalb 5–95 %.

### Terranisch

| Gegner-Rasse | Spieler-Taktik | Gegner-Taktik | Siege | Siegquote | 95-%-CI | Draw | Entscheidungsvielfalt | Ø Ticks | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Terranisch | Hold | Hold | 951/1800 | 52.83 % | [50.5, 55.1] | 2.5 % | 0.718 | 47.3 | ok |
| Terranisch | Hold | Breakthrough | 930/1800 | 51.67 % | [49.4, 54.0] | 0.3 % | 0.649 | 35.0 | ok |
| Terranisch | Hold | Shield | 981/1800 | 54.50 % | [52.2, 56.8] | 0.5 % | 0.652 | 34.8 | ok |
| Terranisch | Hold | KeepRange | 747/1800 | 41.50 % | [39.2, 43.8] | 0.5 % | 0.644 | 36.5 | ok |
| Terranisch | Breakthrough | Hold | 894/1800 | 49.67 % | [47.4, 52.0] | 0.0 % | 0.631 | 34.9 | ok |
| Terranisch | Breakthrough | Breakthrough | 828/1800 | 46.00 % | [43.7, 48.3] | 1.5 % | 0.690 | 36.1 | ok |
| Terranisch | Breakthrough | Shield | 714/1800 | 39.67 % | [37.4, 41.9] | 0.2 % | 0.622 | 35.1 | ok |
| Terranisch | Breakthrough | KeepRange | 741/1800 | 41.17 % | [38.9, 43.5] | 0.8 % | 0.656 | 36.8 | ok |
| Terranisch | Shield | Hold | 786/1800 | 43.67 % | [41.4, 46.0] | 0.5 % | 0.650 | 35.6 | ok |
| Terranisch | Shield | Breakthrough | 915/1800 | 50.83 % | [48.5, 53.1] | 0.7 % | 0.663 | 34.5 | ok |
| Terranisch | Shield | Shield | 858/1800 | 47.67 % | [45.4, 50.0] | 0.7 % | 0.662 | 36.0 | ok |
| Terranisch | Shield | KeepRange | 792/1800 | 44.00 % | [41.7, 46.3] | 0.3 % | 0.643 | 37.9 | ok |
| Terranisch | KeepRange | Hold | 1023/1800 | 56.83 % | [54.5, 59.1] | 0.8 % | 0.660 | 36.4 | ok |
| Terranisch | KeepRange | Breakthrough | 1008/1800 | 56.00 % | [53.7, 58.3] | 0.8 % | 0.662 | 36.4 | ok |
| Terranisch | KeepRange | Shield | 1062/1800 | 59.00 % | [56.7, 61.3] | 0.5 % | 0.641 | 38.1 | ok |
| Terranisch | KeepRange | KeepRange | 885/1800 | 49.17 % | [46.9, 51.5] | 0.3 % | 0.649 | 38.1 | ok |
| Organisch gewachsen | Hold | Hold | 882/1800 | 49.00 % | [46.7, 51.3] | 0.8 % | 0.669 | 47.8 | ok |
| Organisch gewachsen | Hold | Breakthrough | 777/1800 | 43.17 % | [40.9, 45.5] | 0.3 % | 0.641 | 35.2 | ok |
| Organisch gewachsen | Hold | Shield | 1038/1800 | 57.67 % | [55.4, 59.9] | 0.0 % | 0.620 | 36.1 | ok |
| Organisch gewachsen | Hold | KeepRange | 630/1800 | 35.00 % | [32.8, 37.2] | 0.8 % | 0.630 | 36.3 | ok |
| Organisch gewachsen | Breakthrough | Hold | 891/1800 | 49.50 % | [47.2, 51.8] | 0.3 % | 0.649 | 36.2 | ok |
| Organisch gewachsen | Breakthrough | Breakthrough | 699/1800 | 38.83 % | [36.6, 41.1] | 1.5 % | 0.672 | 35.5 | ok |
| Organisch gewachsen | Breakthrough | Shield | 648/1800 | 36.00 % | [33.8, 38.2] | 0.7 % | 0.629 | 35.8 | ok |
| Organisch gewachsen | Breakthrough | KeepRange | 618/1800 | 34.33 % | [32.2, 36.6] | 1.0 % | 0.633 | 36.4 | ok |
| Organisch gewachsen | Shield | Hold | 948/1800 | 52.67 % | [50.4, 55.0] | 0.0 % | 0.630 | 38.0 | ok |
| Organisch gewachsen | Shield | Breakthrough | 864/1800 | 48.00 % | [45.7, 50.3] | 0.3 % | 0.649 | 35.3 | ok |
| Organisch gewachsen | Shield | Shield | 948/1800 | 52.67 % | [50.4, 55.0] | 0.7 % | 0.662 | 38.7 | ok |
| Organisch gewachsen | Shield | KeepRange | 858/1800 | 47.67 % | [45.4, 50.0] | 0.5 % | 0.656 | 40.8 | ok |
| Organisch gewachsen | KeepRange | Hold | 1029/1800 | 57.17 % | [54.9, 59.4] | 0.5 % | 0.646 | 37.2 | ok |
| Organisch gewachsen | KeepRange | Breakthrough | 810/1800 | 45.00 % | [42.7, 47.3] | 1.0 % | 0.672 | 35.7 | ok |
| Organisch gewachsen | KeepRange | Shield | 1026/1800 | 57.00 % | [54.7, 59.3] | 0.0 % | 0.622 | 38.8 | ok |
| Organisch gewachsen | KeepRange | KeepRange | 822/1800 | 45.67 % | [43.4, 48.0] | 0.3 % | 0.646 | 38.7 | ok |
| Kristallin | Hold | Hold | 1098/1800 | 61.00 % | [58.7, 63.2] | 2.0 % | 0.681 | 48.0 | ok |
| Kristallin | Hold | Breakthrough | 951/1800 | 52.83 % | [50.5, 55.1] | 0.5 % | 0.655 | 35.6 | ok |
| Kristallin | Hold | Shield | 1092/1800 | 60.67 % | [58.4, 62.9] | 0.3 % | 0.628 | 36.0 | ok |
| Kristallin | Hold | KeepRange | 771/1800 | 42.83 % | [40.6, 45.1] | 0.2 % | 0.632 | 36.4 | ok |
| Kristallin | Breakthrough | Hold | 966/1800 | 53.67 % | [51.4, 56.0] | 0.8 % | 0.666 | 35.7 | ok |
| Kristallin | Breakthrough | Breakthrough | 942/1800 | 52.33 % | [50.0, 54.6] | 0.8 % | 0.668 | 36.4 | ok |
| Kristallin | Breakthrough | Shield | 897/1800 | 49.83 % | [47.5, 52.1] | 0.3 % | 0.649 | 35.9 | ok |
| Kristallin | Breakthrough | KeepRange | 738/1800 | 41.00 % | [38.7, 43.3] | 0.8 % | 0.656 | 36.9 | ok |
| Kristallin | Shield | Hold | 858/1800 | 47.67 % | [45.4, 50.0] | 0.5 % | 0.656 | 36.4 | ok |
| Kristallin | Shield | Breakthrough | 1074/1800 | 59.67 % | [57.4, 61.9] | 0.2 % | 0.624 | 35.3 | ok |
| Kristallin | Shield | Shield | 999/1800 | 55.50 % | [53.2, 57.8] | 0.5 % | 0.650 | 36.9 | ok |
| Kristallin | Shield | KeepRange | 738/1800 | 41.00 % | [38.7, 43.3] | 0.2 % | 0.627 | 38.6 | ok |
| Kristallin | KeepRange | Hold | 1140/1800 | 63.33 % | [61.1, 65.5] | 0.2 % | 0.608 | 36.4 | ok |
| Kristallin | KeepRange | Breakthrough | 1050/1800 | 58.33 % | [56.0, 60.6] | 0.2 % | 0.628 | 36.2 | ok |
| Kristallin | KeepRange | Shield | 1050/1800 | 58.33 % | [56.0, 60.6] | 0.3 % | 0.636 | 37.6 | ok |
| Kristallin | KeepRange | KeepRange | 912/1800 | 50.67 % | [48.4, 53.0] | 0.2 % | 0.641 | 39.0 | ok |

### Organisch gewachsen

| Gegner-Rasse | Spieler-Taktik | Gegner-Taktik | Siege | Siegquote | 95-%-CI | Draw | Entscheidungsvielfalt | Ø Ticks | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Terranisch | Hold | Hold | 1035/1800 | 57.50 % | [55.2, 59.8] | 1.7 % | 0.685 | 48.2 | ok |
| Terranisch | Hold | Breakthrough | 984/1800 | 54.67 % | [52.4, 57.0] | 0.0 % | 0.627 | 36.1 | ok |
| Terranisch | Hold | Shield | 906/1800 | 50.33 % | [48.0, 52.6] | 0.3 % | 0.649 | 36.9 | ok |
| Terranisch | Hold | KeepRange | 765/1800 | 42.50 % | [40.2, 44.8] | 0.5 % | 0.647 | 37.0 | ok |
| Terranisch | Breakthrough | Hold | 1020/1800 | 56.67 % | [54.4, 58.9] | 0.7 % | 0.654 | 34.8 | ok |
| Terranisch | Breakthrough | Breakthrough | 1029/1800 | 57.17 % | [54.9, 59.4] | 1.2 % | 0.670 | 35.6 | ok |
| Terranisch | Breakthrough | Shield | 801/1800 | 44.50 % | [42.2, 46.8] | 0.3 % | 0.644 | 36.0 | ok |
| Terranisch | Breakthrough | KeepRange | 912/1800 | 50.67 % | [48.4, 53.0] | 1.5 % | 0.692 | 36.4 | ok |
| Terranisch | Shield | Hold | 780/1800 | 43.33 % | [41.1, 45.6] | 0.5 % | 0.649 | 36.3 | ok |
| Terranisch | Shield | Breakthrough | 1005/1800 | 55.83 % | [53.5, 58.1] | 0.3 % | 0.643 | 34.9 | ok |
| Terranisch | Shield | Shield | 747/1800 | 41.50 % | [39.2, 43.8] | 0.5 % | 0.644 | 38.2 | ok |
| Terranisch | Shield | KeepRange | 852/1800 | 47.33 % | [45.0, 49.6] | 0.5 % | 0.655 | 38.5 | ok |
| Terranisch | KeepRange | Hold | 1119/1800 | 62.17 % | [59.9, 64.4] | 0.5 % | 0.628 | 36.1 | ok |
| Terranisch | KeepRange | Breakthrough | 1077/1800 | 59.83 % | [57.6, 62.1] | 0.8 % | 0.650 | 36.2 | ok |
| Terranisch | KeepRange | Shield | 990/1800 | 55.00 % | [52.7, 57.3] | 0.3 % | 0.644 | 41.2 | ok |
| Terranisch | KeepRange | KeepRange | 957/1800 | 53.17 % | [50.9, 55.5] | 0.8 % | 0.667 | 38.9 | ok |
| Organisch gewachsen | Hold | Hold | 918/1800 | 51.00 % | [48.7, 53.3] | 2.0 % | 0.707 | 49.3 | ok |
| Organisch gewachsen | Hold | Breakthrough | 792/1800 | 44.00 % | [41.7, 46.3] | 0.8 % | 0.664 | 36.0 | ok |
| Organisch gewachsen | Hold | Shield | 897/1800 | 49.83 % | [47.5, 52.1] | 1.5 % | 0.692 | 39.1 | ok |
| Organisch gewachsen | Hold | KeepRange | 675/1800 | 37.50 % | [35.3, 39.8] | 1.0 % | 0.649 | 37.0 | ok |
| Organisch gewachsen | Breakthrough | Hold | 1005/1800 | 55.83 % | [53.5, 58.1] | 0.7 % | 0.656 | 35.8 | ok |
| Organisch gewachsen | Breakthrough | Breakthrough | 870/1800 | 48.33 % | [46.0, 50.6] | 1.7 % | 0.697 | 35.6 | ok |
| Organisch gewachsen | Breakthrough | Shield | 723/1800 | 40.17 % | [37.9, 42.4] | 1.2 % | 0.666 | 36.5 | ok |
| Organisch gewachsen | Breakthrough | KeepRange | 828/1800 | 46.00 % | [43.7, 48.3] | 0.8 % | 0.667 | 36.5 | ok |
| Organisch gewachsen | Shield | Hold | 882/1800 | 49.00 % | [46.7, 51.3] | 2.7 % | 0.726 | 39.6 | ok |
| Organisch gewachsen | Shield | Breakthrough | 936/1800 | 52.00 % | [49.7, 54.3] | 1.2 % | 0.680 | 35.8 | ok |
| Organisch gewachsen | Shield | Shield | 882/1800 | 49.00 % | [46.7, 51.3] | 2.2 % | 0.712 | 42.9 | ok |
| Organisch gewachsen | Shield | KeepRange | 921/1800 | 51.17 % | [48.9, 53.5] | 0.8 % | 0.669 | 41.5 | ok |
| Organisch gewachsen | KeepRange | Hold | 1122/1800 | 62.33 % | [60.1, 64.5] | 0.5 % | 0.627 | 36.9 | ok |
| Organisch gewachsen | KeepRange | Breakthrough | 861/1800 | 47.83 % | [45.5, 50.1] | 1.2 % | 0.681 | 36.3 | ok |
| Organisch gewachsen | KeepRange | Shield | 927/1800 | 51.50 % | [49.2, 53.8] | 0.8 % | 0.669 | 42.2 | ok |
| Organisch gewachsen | KeepRange | KeepRange | 876/1800 | 48.67 % | [46.4, 51.0] | 1.2 % | 0.681 | 39.9 | ok |
| Kristallin | Hold | Hold | 1227/1800 | 68.17 % | [66.0, 70.3] | 1.0 % | 0.610 | 49.0 | ⚠ Problem |
| Kristallin | Hold | Breakthrough | 804/1800 | 44.67 % | [42.4, 47.0] | 0.2 % | 0.636 | 35.7 | ok |
| Kristallin | Hold | Shield | 651/1800 | 36.17 % | [34.0, 38.4] | 0.2 % | 0.606 | 36.3 | ok |
| Kristallin | Hold | KeepRange | 576/1800 | 32.00 % | [29.9, 34.2] | 0.5 % | 0.597 | 36.3 | ⚠ Problem |
| Kristallin | Breakthrough | Hold | 1125/1800 | 62.50 % | [60.2, 64.7] | 1.2 % | 0.649 | 35.5 | ok |
| Kristallin | Breakthrough | Breakthrough | 1128/1800 | 62.67 % | [60.4, 64.9] | 0.3 % | 0.619 | 36.1 | ok |
| Kristallin | Breakthrough | Shield | 687/1800 | 38.17 % | [35.9, 40.4] | 0.7 % | 0.639 | 35.5 | ok |
| Kristallin | Breakthrough | KeepRange | 975/1800 | 54.17 % | [51.9, 56.5] | 0.7 % | 0.659 | 36.7 | ok |
| Kristallin | Shield | Hold | 648/1800 | 36.00 % | [33.8, 38.2] | 0.5 % | 0.621 | 36.3 | ok |
| Kristallin | Shield | Breakthrough | 903/1800 | 50.17 % | [47.9, 52.5] | 1.2 % | 0.681 | 35.4 | ok |
| Kristallin | Shield | Shield | 579/1800 | 32.17 % | [30.0, 34.4] | 0.0 % | 0.572 | 37.3 | ⚠ Problem |
| Kristallin | Shield | KeepRange | 579/1800 | 32.17 % | [30.0, 34.4] | 0.0 % | 0.572 | 38.0 | ⚠ Problem |
| Kristallin | KeepRange | Hold | 1215/1800 | 67.50 % | [65.3, 69.6] | 0.3 % | 0.591 | 36.2 | ⚠ Problem |
| Kristallin | KeepRange | Breakthrough | 1152/1800 | 64.00 % | [61.8, 66.2] | 0.7 % | 0.625 | 36.3 | ok |
| Kristallin | KeepRange | Shield | 678/1800 | 37.67 % | [35.5, 39.9] | 0.7 % | 0.637 | 38.9 | ok |
| Kristallin | KeepRange | KeepRange | 741/1800 | 41.17 % | [38.9, 43.5] | 0.0 % | 0.617 | 38.5 | ok |

### Kristallin

| Gegner-Rasse | Spieler-Taktik | Gegner-Taktik | Siege | Siegquote | 95-%-CI | Draw | Entscheidungsvielfalt | Ø Ticks | Status |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Terranisch | Hold | Hold | 735/1800 | 40.83 % | [38.6, 43.1] | 1.5 % | 0.679 | 47.5 | ok |
| Terranisch | Hold | Breakthrough | 912/1800 | 50.67 % | [48.4, 53.0] | 0.0 % | 0.631 | 35.7 | ok |
| Terranisch | Hold | Shield | 930/1800 | 51.67 % | [49.4, 54.0] | 0.3 % | 0.649 | 36.0 | ok |
| Terranisch | Hold | KeepRange | 738/1800 | 41.00 % | [38.7, 43.3] | 1.0 % | 0.662 | 36.6 | ok |
| Terranisch | Breakthrough | Hold | 756/1800 | 42.00 % | [39.7, 44.3] | 0.5 % | 0.645 | 36.0 | ok |
| Terranisch | Breakthrough | Breakthrough | 834/1800 | 46.33 % | [44.0, 48.6] | 1.3 % | 0.685 | 36.8 | ok |
| Terranisch | Breakthrough | Shield | 675/1800 | 37.50 % | [35.3, 39.8] | 0.5 % | 0.629 | 35.6 | ok |
| Terranisch | Breakthrough | KeepRange | 714/1800 | 39.67 % | [37.4, 41.9] | 0.5 % | 0.638 | 36.6 | ok |
| Terranisch | Shield | Hold | 747/1800 | 41.50 % | [39.2, 43.8] | 0.0 % | 0.618 | 36.1 | ok |
| Terranisch | Shield | Breakthrough | 951/1800 | 52.83 % | [50.5, 55.1] | 0.7 % | 0.661 | 35.6 | ok |
| Terranisch | Shield | Shield | 813/1800 | 45.17 % | [42.9, 47.5] | 0.0 % | 0.627 | 36.6 | ok |
| Terranisch | Shield | KeepRange | 756/1800 | 42.00 % | [39.7, 44.3] | 0.3 % | 0.638 | 38.4 | ok |
| Terranisch | KeepRange | Hold | 930/1800 | 51.67 % | [49.4, 54.0] | 0.7 % | 0.662 | 36.7 | ok |
| Terranisch | KeepRange | Breakthrough | 963/1800 | 53.50 % | [51.2, 55.8] | 0.5 % | 0.654 | 36.9 | ok |
| Terranisch | KeepRange | Shield | 1056/1800 | 58.67 % | [56.4, 60.9] | 1.0 % | 0.660 | 38.3 | ok |
| Terranisch | KeepRange | KeepRange | 921/1800 | 51.17 % | [48.9, 53.5] | 0.3 % | 0.649 | 38.3 | ok |
| Organisch gewachsen | Hold | Hold | 654/1800 | 36.33 % | [34.1, 38.6] | 1.2 % | 0.649 | 48.5 | ok |
| Organisch gewachsen | Hold | Breakthrough | 759/1800 | 42.17 % | [39.9, 44.5] | 0.7 % | 0.653 | 35.9 | ok |
| Organisch gewachsen | Hold | Shield | 1131/1800 | 62.83 % | [60.6, 65.0] | 0.3 % | 0.618 | 36.5 | ok |
| Organisch gewachsen | Hold | KeepRange | 645/1800 | 35.83 % | [33.7, 38.1] | 0.7 % | 0.628 | 36.6 | ok |
| Organisch gewachsen | Breakthrough | Hold | 984/1800 | 54.67 % | [52.4, 57.0] | 0.2 % | 0.637 | 36.4 | ok |
| Organisch gewachsen | Breakthrough | Breakthrough | 651/1800 | 36.17 % | [34.0, 38.4] | 0.5 % | 0.622 | 36.5 | ok |
| Organisch gewachsen | Breakthrough | Shield | 888/1800 | 49.33 % | [47.0, 51.6] | 0.3 % | 0.649 | 35.4 | ok |
| Organisch gewachsen | Breakthrough | KeepRange | 621/1800 | 34.50 % | [32.3, 36.7] | 0.2 % | 0.597 | 36.6 | ok |
| Organisch gewachsen | Shield | Hold | 1164/1800 | 64.67 % | [62.4, 66.8] | 0.3 % | 0.608 | 36.7 | ok |
| Organisch gewachsen | Shield | Breakthrough | 1161/1800 | 64.50 % | [62.3, 66.7] | 0.5 % | 0.616 | 34.5 | ok |
| Organisch gewachsen | Shield | Shield | 1191/1800 | 66.17 % | [63.9, 68.3] | 0.3 % | 0.600 | 37.4 | ok |
| Organisch gewachsen | Shield | KeepRange | 1221/1800 | 67.83 % | [65.6, 70.0] | 0.3 % | 0.589 | 39.7 | ⚠ Problem |
| Organisch gewachsen | KeepRange | Hold | 1143/1800 | 63.50 % | [61.2, 65.7] | 0.2 % | 0.607 | 36.5 | ok |
| Organisch gewachsen | KeepRange | Breakthrough | 726/1800 | 40.33 % | [38.1, 42.6] | 0.2 % | 0.624 | 35.8 | ok |
| Organisch gewachsen | KeepRange | Shield | 1170/1800 | 65.00 % | [62.8, 67.2] | 0.5 % | 0.613 | 38.0 | ok |
| Organisch gewachsen | KeepRange | KeepRange | 1065/1800 | 59.17 % | [56.9, 61.4] | 0.2 % | 0.625 | 38.3 | ok |
| Kristallin | Hold | Hold | 873/1800 | 48.50 % | [46.2, 50.8] | 3.3 % | 0.743 | 48.4 | ok |
| Kristallin | Hold | Breakthrough | 957/1800 | 53.17 % | [50.9, 55.5] | 1.0 % | 0.673 | 33.0 | ok |
| Kristallin | Hold | Shield | 1011/1800 | 56.17 % | [53.9, 58.4] | 0.7 % | 0.655 | 33.9 | ok |
| Kristallin | Hold | KeepRange | 726/1800 | 40.33 % | [38.1, 42.6] | 1.0 % | 0.660 | 34.1 | ok |
| Kristallin | Breakthrough | Hold | 819/1800 | 45.50 % | [43.2, 47.8] | 0.0 % | 0.627 | 33.2 | ok |
| Kristallin | Breakthrough | Breakthrough | 897/1800 | 49.83 % | [47.5, 52.1] | 1.2 % | 0.681 | 33.3 | ok |
| Kristallin | Breakthrough | Shield | 798/1800 | 44.33 % | [42.1, 46.6] | 1.3 % | 0.682 | 32.7 | ok |
| Kristallin | Breakthrough | KeepRange | 744/1800 | 41.33 % | [39.1, 43.6] | 0.8 % | 0.657 | 33.6 | ok |
| Kristallin | Shield | Hold | 762/1800 | 42.33 % | [40.1, 44.6] | 0.8 % | 0.660 | 33.1 | ok |
| Kristallin | Shield | Breakthrough | 1020/1800 | 56.67 % | [54.4, 58.9] | 0.7 % | 0.654 | 32.6 | ok |
| Kristallin | Shield | Shield | 837/1800 | 46.50 % | [44.2, 48.8] | 0.8 % | 0.668 | 34.1 | ok |
| Kristallin | Shield | KeepRange | 705/1800 | 39.17 % | [36.9, 41.4] | 2.2 % | 0.695 | 35.1 | ok |
| Kristallin | KeepRange | Hold | 1083/1800 | 60.17 % | [57.9, 62.4] | 0.8 % | 0.649 | 34.0 | ok |
| Kristallin | KeepRange | Breakthrough | 984/1800 | 54.67 % | [52.4, 57.0] | 1.0 % | 0.671 | 33.7 | ok |
| Kristallin | KeepRange | Shield | 1092/1800 | 60.67 % | [58.4, 62.9] | 1.8 % | 0.678 | 34.8 | ok |
| Kristallin | KeepRange | KeepRange | 918/1800 | 51.00 % | [48.7, 53.3] | 0.5 % | 0.656 | 35.4 | ok |

## 6. Problemzellen

- Rassenpaar × Taktik außerhalb 33–67 %: **6 / 144**
- Rassenpaar × Taktik außerhalb 5–95 %: **0**
- Profilzellen außerhalb 33–67 %: **18 / 432**
- Profilzellen außerhalb 5–95 %: **0**

Die verbleibenden Detailkanten sind Randzellen, keine strukturellen Locks:
Nach dem Tuning liegt die größte Bandabweichung bei **1.17 pp**;
alle 95-%-CIs schneiden das 33–67-%-Band, und keine Zelle verletzt den
5–95-%-Near-Lock-Guard. Ein Test mit nur einem zusätzlichen Kristallin-
Schildpunkt bzw. fünf Hüllenpunkten kippte in einem früheren Kandidatenlauf
sofort in 6,88 %/92,5 % bzw. 0 %/99,4 %: Die diskreten Salven- und
Schildschwellen sind die Ursache. Deshalb wurde keine rassenspezifische
Sonderregel hart eingebaut; die 6 Randzellen bleiben als
dokumentierte Produktentscheidung sichtbar.

| Spieler-Rasse | Gegner-Rasse | Spieler-Taktik | Gegner-Taktik | Siegquote | 95-%-CI | Status | Vielfalt | Entscheidung |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Organisch gewachsen | Kristallin | Hold | KeepRange | 32.00 % | [29.9, 34.2] | ⚠ Problem | 0.597 | offene Produktentscheidung |
| Organisch gewachsen | Kristallin | Shield | Shield | 32.17 % | [30.0, 34.4] | ⚠ Problem | 0.572 | offene Produktentscheidung |
| Organisch gewachsen | Kristallin | Shield | KeepRange | 32.17 % | [30.0, 34.4] | ⚠ Problem | 0.572 | offene Produktentscheidung |
| Organisch gewachsen | Kristallin | KeepRange | Hold | 67.50 % | [65.3, 69.6] | ⚠ Problem | 0.591 | offene Produktentscheidung |
| Kristallin | Organisch gewachsen | Shield | KeepRange | 67.83 % | [65.6, 70.0] | ⚠ Problem | 0.589 | offene Produktentscheidung |
| Organisch gewachsen | Kristallin | Hold | Hold | 68.17 % | [66.0, 70.3] | ⚠ Problem | 0.610 | offene Produktentscheidung |

### Near-Lock-Guard

Keine.

## 7. Entscheidungsvielfalt, Dauer und Ausgang

| Spieler-Taktik | Ø Vielfalt | Min | Max | Ø Ticks | Zellen Spieler | Zellen Gegner | Zellen Draw |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Hold | 0.652 | 0.597 | 0.743 | 39.0 | 19 | 17 | 0 |
| Breakthrough | 0.652 | 0.597 | 0.697 | 35.7 | 11 | 24 | 1 |
| Shield | 0.645 | 0.572 | 0.726 | 36.9 | 17 | 19 | 0 |
| KeepRange | 0.644 | 0.591 | 0.681 | 37.3 | 28 | 8 | 0 |

Die Zellen dauern im Mittel **32.6–49.3 Ticks**. Eine hohe
Vielfalt bedeutet, dass eine Zelle nicht nur von einem einzigen Ausgang
beherrscht wird; sie ersetzt keine Stichprobe, sondern zeigt, ob die
Entscheidung überhaupt multiple Ausgänge erzeugt.

## 8. Dominanz- und Lebendigkeitsprüfung

### Beste Antwort je Rasse und Taktik

| Rasse | Taktik | Beste Antwort | Siegquote | 95-%-CI | Status |
| --- | --- | --- | --- | --- | --- |
| Terranisch | Hold | Kristallin / Hold | 61.00 % | [58.7, 63.2] | lebendig |
| Terranisch | Breakthrough | Kristallin / Hold | 53.67 % | [51.4, 56.0] | lebendig |
| Terranisch | Shield | Kristallin / Breakthrough | 59.67 % | [57.4, 61.9] | lebendig |
| Terranisch | KeepRange | Kristallin / Hold | 63.33 % | [61.1, 65.5] | lebendig |
| Organisch gewachsen | Hold | Kristallin / Hold | 68.17 % | [66.0, 70.3] | lebendig |
| Organisch gewachsen | Breakthrough | Kristallin / Breakthrough | 62.67 % | [60.4, 64.9] | lebendig |
| Organisch gewachsen | Shield | Terranisch / Breakthrough | 55.83 % | [53.5, 58.1] | lebendig |
| Organisch gewachsen | KeepRange | Kristallin / Hold | 67.50 % | [65.3, 69.6] | lebendig |
| Kristallin | Hold | Organisch gewachsen / Shield | 62.83 % | [60.6, 65.0] | lebendig |
| Kristallin | Breakthrough | Organisch gewachsen / Hold | 54.67 % | [52.4, 57.0] | lebendig |
| Kristallin | Shield | Organisch gewachsen / KeepRange | 67.83 % | [65.6, 70.0] | lebendig |
| Kristallin | KeepRange | Organisch gewachsen / Shield | 65.00 % | [62.8, 67.2] | lebendig |

### Gewinnfähige Antwort je Rassenpaar

| Rassenpaar | Beste Zelle (Spieler vs Gegner) | Siegquote | 95-%-CI | Antwort |
| --- | --- | --- | --- | --- |
| Terranisch vs Terranisch | KeepRange vs Shield | 59.00 % | [56.7, 61.3] | Antwort vorhanden |
| Terranisch vs Organisch gewachsen | Hold vs Shield | 57.67 % | [55.4, 59.9] | Antwort vorhanden |
| Terranisch vs Kristallin | KeepRange vs Hold | 63.33 % | [61.1, 65.5] | Antwort vorhanden |
| Organisch gewachsen vs Terranisch | KeepRange vs Hold | 62.17 % | [59.9, 64.4] | Antwort vorhanden |
| Organisch gewachsen vs Organisch gewachsen | KeepRange vs Hold | 62.33 % | [60.1, 64.5] | Antwort vorhanden |
| Organisch gewachsen vs Kristallin | Hold vs Hold | 68.17 % | [66.0, 70.3] | Antwort vorhanden |
| Kristallin vs Terranisch | KeepRange vs Shield | 58.67 % | [56.4, 60.9] | Antwort vorhanden |
| Kristallin vs Organisch gewachsen | Shield vs KeepRange | 67.83 % | [65.6, 70.0] | Antwort vorhanden |
| Kristallin vs Kristallin | KeepRange vs Shield | 60.67 % | [58.4, 62.9] | Antwort vorhanden |

- Taktiken ohne eine einzige Zelle über 50 %: **keine**
- Rassenpaare ohne eine einzige gewinnfähige Antwort: **keine**

Damit ist keine Taktik als wirkungslos markiert und keine Rasse ohne
gewinnfähige Antwort, sofern die Tabellen oben keine Zeile als `chancenlos`
bzw. `keine gewinnfähige Antwort` ausweisen. Einzelne harte Konter bleiben als
Problemzellen sichtbar; sie werden nicht als Durchschnittsdominanz verkauft.

## 9. Vorher/Nachher

### Aggregierte Doktrin

| Taktik | Vorher | Nachher | Delta |
| --- | --- | --- | --- |
| Hold | 44.80 % | 48.07 % | +3.27 pp |
| Breakthrough | 47.11 % | 46.39 % | -0.72 pp |
| Shield | 50.80 % | 48.89 % | -1.91 pp |
| KeepRange | 55.73 % | 54.91 % | -0.82 pp |

### Rasse × Taktik

| Rasse | Taktik | Vorher | Nachher | Delta |
| --- | --- | --- | --- | --- |
| Terranisch | Hold | 47.97 % | 50.22 % | +2.25 pp |
| Terranisch | Breakthrough | 45.75 % | 44.33 % | -1.42 pp |
| Terranisch | Shield | 51.43 % | 49.25 % | -2.18 pp |
| Terranisch | KeepRange | 56.25 % | 54.71 % | -1.54 pp |
| Organisch gewachsen | Hold | 44.92 % | 47.36 % | +2.44 pp |
| Organisch gewachsen | Breakthrough | 52.88 % | 51.40 % | -1.47 pp |
| Organisch gewachsen | Shield | 48.57 % | 44.97 % | -3.60 pp |
| Organisch gewachsen | KeepRange | 55.89 % | 54.24 % | -1.65 pp |
| Kristallin | Hold | 41.50 % | 46.62 % | +5.13 pp |
| Kristallin | Breakthrough | 42.69 % | 43.43 % | +0.74 pp |
| Kristallin | Shield | 52.40 % | 52.44 % | +0.04 pp |
| Kristallin | KeepRange | 55.06 % | 55.79 % | +0.74 pp |

### Schlüsselzellen

| Schlüsselzelle | Vorher | Nachher | Delta |
| --- | --- | --- | --- |
| Organisch gewachsen vs Kristallin · Hold vs Shield | 26.33 % | 36.17 % | +9.83 pp |
| Kristallin vs Organisch gewachsen · Breakthrough vs KeepRange | 29.67 % | 34.50 % | +4.83 pp |
| Terranisch vs Organisch gewachsen · Breakthrough vs KeepRange | 30.50 % | 34.33 % | +3.83 pp |
| Kristallin vs Organisch gewachsen · Hold vs Hold | 32.83 % | 36.33 % | +3.50 pp |
| Organisch gewachsen vs Organisch gewachsen · Shield vs Hold | 67.83 % | 49.00 % | -18.83 pp |
| Organisch gewachsen vs Kristallin · KeepRange vs Breakthrough | 68.67 % | 64.00 % | -4.67 pp |
| Organisch gewachsen vs Kristallin · KeepRange vs Hold | 70.17 % | 67.50 % | -2.67 pp |
| Organisch gewachsen vs Kristallin · Hold vs Hold | 70.33 % | 68.17 % | -2.17 pp |
| Kristallin vs Organisch gewachsen · Shield vs Hold | 75.00 % | 64.67 % | -10.33 pp |

### Problemzellen und Prüfstatus

| Prüfung | Vorher | Nachher |
| --- | --- | --- |
| Rassenpaar × Taktik außerhalb 33–67 % | 9 / 144 | 6 / 144 |
| Rassenpaar × Taktik außerhalb 5–95 % | 0 | 0 |
| Profilzellen außerhalb 33–67 % | 27 / 432 | 18 / 432 |
| `pass` des Harness | True | True |

### Geänderte Werte

| Stellschraube | Schlüssel | Vorher | Nachher | Begründung |
| --- | --- | --- | --- | --- |
| Schild gegen Halten | TacticCounterHitPercent(Shield, Hold) / TacticCounterDamagePercent(Shield, Hold) | Treffer +4 %, Schaden +2 % | Treffer +1 %, Schaden +5 % | Die Schild-Kante war in der Kristallin-gegen-Organisch-Zelle zu stark; die Gegenkante Halten gegen Schild wurde zugleich auf +1 Treffer und +4 Schaden angehoben. Mit dem festen Halten-Feuerpunkt trifft Schirm eine stehende Halten-Linie mit +5 % Schaden. |
| Halten gegen Schild | TacticCounterHitPercent(Hold, Shield) / TacticCounterDamagePercent(Hold, Shield) | Treffer +0 %, Schaden +2 % | Treffer +1 %, Schaden +4 % | Organisch-Halten verlor gegen Kristallin-Schild; der Brace-Konter macht Halten handlungsfähig, ohne den Schild-Aggregatwert aus dem Band zu drücken. |
| Durchbruch gegen Distanz | TacticCounterHitPercent(Breakthrough, KeepRange) / TacticCounterDamagePercent(Breakthrough, KeepRange) | Treffer +0 %, Schaden +0 % | Treffer +1 %, Schaden +2 % | Terranisch- und Kristallin-Durchbruch lagen unter dem Band; der Schließ-Konter bringt beide Zellen zurück. |
| Distanz gegen Halten | TacticCounterDamagePercent(KeepRange, Hold) | 11 % | 10 % | Die stärkste Distanz-Kante wird um einen Punkt zurückgenommen. |
| Schild gegen Durchbruch | TacticCounterHitPercent(Shield, Breakthrough) / TacticCounterDamagePercent(Shield, Breakthrough) | Treffer +1 %, Schaden +0 % | Treffer +3 %, Schaden +2 % | Der Schild benötigt gegen Durchbruch eine lesbare Antwort; die Erhöhung stützt die Organisch-Schild-Identität, ohne die 45-52-%-Formationskorridore zu verlassen. |
| Organisch-Kokon-Schild | sh_org_kokon.shieldPermille (Rumpf-Schild 14 → 13) | 150 ‰ | 135 ‰ | Die Organisch-Hülle war in den Kristallin-Halten-/Distanz-Zellen zu widerstandsfähig; die kleine Absenkung erhält den Kokon als robuste Nahkampfidentität. |
| Organisch-Kokon-Konter | OrganicCocoonShieldDamageBonusPercent | 0 % | +1 % | Der Kokon erhält als Schildformation einen kleinen, nur an diese Hülle gebundenen Schadenspunkt. |
| Laser-Treffer | weaponFamilies.laser.hitBonusPercent | 12 % | 14 % | Kristallin verlor die Breakthrough-/Halten-Kante gegen Organisch; der Präzisionspunkt stärkt die Laser-Identität ohne Rohschadenssprung. |
| Plasma-Schaden | weaponFamilies.plasma.damagePermille | 950 ‰ | 980 ‰ | Die Organisch-Plasma-Identität wird gestärkt, ohne die Schild-Plasma-Resistenz aufzugeben. |
| Kristallin-Prisma | sh_kri_prisma.evasionPercent | Basis | 11 % | Das Prisma erhält eine kleine Ausweichkante, die zu seiner Glas-/Kristallidentität passt. |
| Durchbruch-Schaden | BreakthroughDamageBonusPercent | 10 % | 8 % | Durchbruch bleibt der aggressive Schließer; mit dem festen Halten-Feuerpunkt geht der Schadensbonus auf 8 % zurück, während 110 % Tempo und der Schließabstand auf 50 % der Waffenreichweite den Vorstoß tragen. |
| Distanz-Ausweichen | KeepRangeEvasionBonusPercent | 4 % | 3 % | Distanz bleibt die stärkste Doktrin, wird aber nicht zur ausweichdominanten Pflichtwahl. |
| Halten-Hüllendefensive | HoldHullDefencePercent | 2 % | 6 % | Der feste Feuerpunkt der Doktrin Halten braucht eine gepanzerte Hülle; die Taktikmatrix hält mit 48 % den Korridor 45–52 % ein. |
| Halten-Feuerpunkt | HoldFiringPointPercent (vorher Literal 0.90 in FPaxCampaignCombat.cpp) | 0.90 (Literal) | 90 % | Der Feuerpunkt wird als Konstante geführt und von Kampf, Spielertext und Report gemeinsam gelesen; das Verhalten bleibt unverändert. |

Die Tabelle nennt den aktuellen Stand der Stellschrauben in `Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die Matrixzahlen in den Abschnitten 3–10 stammen aus dem in Abschnitt 12 genannten Lauf. Einzelne Zwischenstände mit gleichem Seed-Block stehen in `Saved/Automation/TacticBalance-Candidate-*` und werden hier nicht als unabhängige Evidenz ausgegeben.

## 10. Produktionsmatrix (Unreal, echte Kampagne)

Die produktionsnahe Matrix `Pax.Campaign.Balance.CampaignMatrix` lief mit
**2,304 gewerteten Kämpfen**
(8 Seeds je Zelle × 2 Seiten,
Seed-Basis 811000), **0** ungültigen
Ergebnissen und **0** Determinismusfehlern.
`pass=True`; Pathologien: `[]`.

| Rasse | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Terranisch | 45.05 % | [41.6, 48.6] | 768 |
| Organisch gewachsen | 50.26 % | [46.7, 53.8] | 768 |
| Kristallin | 51.04 % | [47.5, 54.6] | 768 |

| Taktik | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Hold | 45.83 % | [41.8, 49.9] | 576 |
| Breakthrough | 47.40 % | [43.3, 51.5] | 576 |
| Shield | 48.78 % | [44.7, 52.9] | 576 |
| KeepRange | 53.12 % | [49.0, 57.2] | 576 |


## 11. Angewandte Werte

| Wert | Aktuell |
| --- | --- |
| Laser | Schaden 1000 ‰, Treffer +14 %, Cooldown 7 |
| Kinetik | Schaden 1100 ‰, Treffer +0 %, Cooldown 8 |
| Plasma | Schaden 980 ‰, Treffer +2 %, Cooldown 8 |
| Kristallin-Prisma | Ausweichen 11 %, Schild: kein Override |
| Organisch-Kokon | Ausweichen kein Override, Schild-Override 135 ‰ |

### Taktik-Stance-Werte (aktueller Quellstand)

| Taktik | Wirkung im Kampf |
| --- | --- |
| Hold | Treffer +2 %, Hüllendefensive +6 %, fester Feuerpunkt 90 % der Waffenreichweite, Tempo 100 % |
| Breakthrough | Schaden +8 %, Tempo 110 %, Schließabstand 50 % der Waffenreichweite, Ausweichen 0 % |
| Shield | Absorption 0 %, Schaden −2 %, Hüllendefensive +2 %, Schildregeneration +2 Prozentpunkte je Runde, Plasma-DoT-Resistenz 25 %, Tempo 90 % |
| KeepRange | Ausweichen +3 %, Schaden 0 %, Standoff 72–90 %, Tempo 100 % |
| Organisch-Kokon als Shield | Schaden +1 % (nur Hülle `sh_org_kokon`) |

### Taktik-Konterwerte (aktueller Quellstand)

Zeilen sind der Angreifer, Spalten der Verteidiger; `—` heißt kein Konterbonus.

| Angreifer \ Verteidiger | Hold | Breakthrough | Shield | KeepRange |
| --- | --- | --- | --- | --- |
| Hold | — | — | Treffer +1 %, Schaden +4 % | — |
| Breakthrough | Treffer +1 %, Schaden +3 % | — | Treffer +1 % | Treffer +1 %, Schaden +2 % |
| Shield | Treffer +1 %, Schaden +5 % | Treffer +3 %, Schaden +2 % | — | — |
| KeepRange | Treffer +2 %, Schaden +10 % | Treffer +1 %, Schaden +7 % | Schaden +3 % | — |

Die Taktik- und Konterwerte sind der aktuelle Quellstand in
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die Matrixzahlen in den
Abschnitten 3–10 stammen aus dem in Abschnitt 12 genannten Lauf. Die
Spielertexte in `PaxCombatFeedbackScreen.cpp` werden aus `FPaxTacticBalance()`
gespeist und folgen diesem Block.

Die Werte stehen in `Data/CombatBalance/{modules,hulls}.json` und
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die generierte Datei
`Source/PaxSim/FPaxCombatBalance.cpp` wird mit
`python -B Tools/combat/generate_combat_balance.py` erzeugt.
Generator-Hash: `2c240b26c3989efa18459c580fb103db099938f692adeb5797f8eb8852421b1c`.

## 12. Reproduzierbarkeit

- Native: `Saved\Automation\TacticBalance-Release-1.0.2\tactic-balance.json`
- Baseline: `Saved\Automation\TacticBalance-Final-20261201d\tactic-balance.json`
- Produktion: `Saved\Automation\CampaignBalanceMatrix-Release-1.0.2b\campaign-balance-summary.json`
- SHA-256 native: `e379306f1e899b6dacce007a4c17a438c0e921fe23a1e10d6f8c02d91d221fd5`
- SHA-256 baseline: `a56afbd17c57ca16922c742d54330b814ffd47e5d8500970344bfb87bf07ca74`
- SHA-256 Produktion: `90b16d80281d57d24e709375eb7d64a05fc0647afc9cc92a9d7b0917011ec9c7`
- Zell-CSV: `native-cells.csv` (432 Profilzellen), `native-matrix.csv`
  (144 aggregierte Zellen), `native-outliers.csv`,
  `native-profile-outliers.csv`; Baseline-CSVs nur bei vorhandenem Baseline-Artefakt.

## 13. Offene Entscheidungen

1. **Verbleibende Randzellen**: Die Tabelle in Abschnitt 6 nennt jede
   aggregierte Rassenpaar × Taktik-Zelle außerhalb 33–67 %; die
   18 Profilzellen außerhalb des Bandes stehen vollständig
   in `native-profile-outliers.csv`. Nach dem Tuning sind es
   6 Randzellen mit maximal 1.17 pp
   Bandabweichung, alle CIs überlappen das Band. Ursache ist die diskrete
   Salven-/Kill-Auflösung: Schon +1 Kristallin-Schild oder +5 Kristallin-Hülle
   erzeugte im Kandidatenlauf 6,88 %/92,5 % bzw. 0 %/99,4 %. Eine
   Modelländerung (mehr Varianz, größere Hüllenpools, Fokusfeuer-Streuung)
   wäre eine eigene Produktentscheidung und wurde nicht eigenmächtig gebaut.
2. **Profil-AI**: `standard`, `aggressive`, `defensive` sind Kalibrierungslabels,
   keine separaten Verhaltensbäume.
3. **Crew/Munition**: Die Simulation verbraucht Crew und Munition nicht als
   Attrition; Endwerte sind überlebende Besatzung/Munition.
4. **Fleet-Size**: Der Harness misst 6×6; die Produktionsmatrix nutzt ihre
   eigene Kampagnenflotte. Beide Werte sind getrennt ausgewiesen.
