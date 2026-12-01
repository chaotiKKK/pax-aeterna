# Balance-Report: Rassen × Taktik-Archetypen

Stand: 2026-12-01 · generiert aus den finalen Headless-Läufen.

Dieser Report ist die überprüfbare Bilanz des Taktik-/Rassen-Passes. Er wird
nicht von Hand gepflegt: `Tools/balance/generate_balance_report.py` liest die
beiden `tactic-balance.json`-Dateien und die Produktionsmatrix und schreibt
diesen Text sowie die Zell-CSVs neu. Alle Prozentwerte sind Siege geteilt durch
alle Kämpfe; Unentschieden bleiben im Nenner und zählen weder als Sieg noch als
Niederlage.

## 1. Zielband und Prüfumfang

| Prüfung | Zielband | Ergebnis |
| --- | --- | --- |
| Taktik-Paarung, aggregiert über alle Rassen/Profile (Hauptmatrix) | 95-%-Wilson-CI vollständig in **33–67 %** | siehe offene Punkte |
| Taktik je Rasse (Rassen-Achse) | **33–67 %** | bestanden |
| Taktik je Rasse (Doktrin, 40–60 %) | **40–60 %** | siehe offene Punkte |
| Detaillierte Rassenpaar × Taktik-Zelle | **5–95 %** als Near-Lock-Guard | bestanden |
| Determinismus | gleicher Seed → gleiches Ergebnis | ja |
| Replikate | getrennte Seed-Blöcke, keine Überschneidung | ja |

Die **Hauptmatrix** ist die belastbare Balance-Aussage: alle Rassen, alle
Profile und alle Seeds gemeinsam. Die 432 einzelnen Rassenpaarzellen sind
Diagnosewerte für bewusste Rassen-Konter. Einzelne Zellen außerhalb 33–67 %
sind deshalb als **offene Hard-Counter** ausgewiesen; sie sind keine
Durchschnittswerte und werden nicht schöngerechnet.

## 2. Methode

- Kontrollierte Matrix: `Tools/cmake/PaxTacticBalance/TacticBalanceHarness.cpp`
  mit `--loadout=native` (echte Starterhüllen, Waffen und Rassenpakete).
- 3 Rassen × 3 Gegnerrassen × 4 × 4 Taktiken × 3 Profile × 200 Seeds × 2
  Seitenwechsel × 3 Replikate = **9,600 Seed-Blöcke**;
  daraus **259,200 Kämpfe** in der
  kontrollierten Matrix.
- 6 Schiffe je Seite. Die Vergrößerung von 3 auf 6 Schiffe glättet
  Ein-Schiff-Kill-Schwellen; die Produktionsmatrix bleibt bei ihren 3
  Starterhüllen und prüft zusätzlich die Kampagnenintegration.
- Der Kampf-Roll enthält jetzt den Kampagnen-Seed. Vorher waren die
  Trefferfolgen seed-unabhängig; die 200 Seeds variierten nur die
  Startgeometrie, und die Wilson-CIs überschätzten die Evidenz. Die
  Änderung ist eine Determinismus-/Reproduzierbarkeitskorrektur, keine neue
  Kampfregel.
- Reproduktion:
  `PaxTacticBalance --seeds=200 --repeats=3 --seed-base=850000 --profiles=all --loadout=native`
  bzw. `--loadout=reference` und `--seed-base=840000`.
- Die drei Profile (`standard`, `aggressive`, `defensive`) teilen weiterhin
  dieselbe Eröffnungsgeometrie und Bereitschaft. Sie sind Kalibrierungslabels,
  keine separaten AI-Verhalten; der Report behauptet keine Profilwirkung.

## 3. Hauptmatrix (alle Rassen, alle Profile)

| Spieler \ Gegner | Hold | Breakthrough | Shield | KeepRange |
| --- | --- | --- | --- | --- |
| Hold | 51.56 % [50.8, 52.3] | 53.39 % [52.6, 54.2] | 47.44 % [46.7, 48.2] | 50.24 % [49.5, 51.0] |
| Breakthrough | 46.93 % [46.2, 47.7] | 48.89 % [48.1, 49.7] | 47.19 % [46.4, 48.0] | 47.07 % [46.3, 47.8] |
| Shield | 52.04 % [51.3, 52.8] | 49.59 % [48.8, 50.4] | 48.85 % [48.1, 49.6] | 51.26 % [50.5, 52.0] |
| KeepRange | 49.80 % [49.0, 50.6] | 50.00 % [49.2, 50.8] | 49.48 % [48.7, 50.3] | 49.67 % [48.9, 50.4] |

| Taktik | Siegquote | 95-%-CI | Ø Ticks | Ø Verluste | Crew Start → Ende |
| --- | --- | --- | --- | --- | --- |
| Hold | 50.66 % | [50.3, 51.0] | 39.01 | 4.45 | 600.0 → 155.4 |
| Breakthrough | 47.52 % | [47.1, 47.9] | 36.27 | 4.62 | 600.0 → 138.1 |
| Shield | 50.44 % | [50.1, 50.8] | 36.94 | 4.49 | 600.0 → 151.2 |
| KeepRange | 49.74 % | [49.4, 50.1] | 37.66 | 4.53 | 600.0 → 146.7 |

Alle vier Taktiken liegen in der Hauptmatrix im 33–67-%-Band. Die
Doktrin-Siegquoten liegen zwischen 47.5 %
und 50.7 %.

## 4. Rasse × Taktik

| Rasse | Taktik | Siegquote | 95-%-CI |
| --- | --- | --- | --- |
| Terranisch | Hold | 55.11 % | [54.4, 55.8] |
| Terranisch | Breakthrough | 49.60 % | [48.9, 50.3] |
| Terranisch | Shield | 51.33 % | [50.7, 52.0] |
| Terranisch | KeepRange | 54.47 % | [53.8, 55.1] |
| Organisch gewachsen | Hold | 53.72 % | [53.1, 54.4] |
| Organisch gewachsen | Breakthrough | 51.88 % | [51.2, 52.5] |
| Organisch gewachsen | Shield | 48.88 % | [48.2, 49.5] |
| Organisch gewachsen | KeepRange | 47.82 % | [47.2, 48.5] |
| Kristallin | Hold | 43.14 % | [42.5, 43.8] |
| Kristallin | Breakthrough | 41.08 % | [40.4, 41.7] |
| Kristallin | Shield | 51.10 % | [50.4, 51.8] |
| Kristallin | KeepRange | 46.92 % | [46.3, 47.6] |

## 5. Rassenpaare (Doktrin aggregiert)

| Rassenpaar | Taktik-Siegquoten |
| --- | --- |
| Terranisch vs Terranisch | Hold: 51.96 % / Breakthrough: 45.38 % / Shield: 47.79 % / KeepRange: 52.17 % |
| Terranisch vs Organisch gewachsen | Hold: 49.25 % / Breakthrough: 43.50 % / Shield: 46.42 % / KeepRange: 49.08 % |
| Terranisch vs Kristallin | Hold: 64.12 % / Breakthrough: 59.92 % / Shield: 59.79 % / KeepRange: 62.17 % |
| Organisch gewachsen vs Terranisch | Hold: 64.21 % / Breakthrough: 49.50 % / Shield: 42.58 % / KeepRange: 51.46 % |
| Organisch gewachsen vs Organisch gewachsen | Hold: 43.17 % / Breakthrough: 45.92 % / Shield: 64.96 % / KeepRange: 42.50 % |
| Organisch gewachsen vs Kristallin | Hold: 53.79 % / Breakthrough: 60.21 % / Shield: 39.08 % / KeepRange: 49.50 % |
| Kristallin vs Terranisch | Hold: 38.08 % / Breakthrough: 34.79 % / Shield: 38.29 % / KeepRange: 41.58 % |
| Kristallin vs Organisch gewachsen | Hold: 42.04 % / Breakthrough: 41.29 % / Shield: 66.92 % / KeepRange: 47.33 % |
| Kristallin vs Kristallin | Hold: 49.29 % / Breakthrough: 47.17 % / Shield: 48.08 % / KeepRange: 51.83 % |

## 6. Dauer, Verluste, Crew und Ressourcen

| Messgröße | Minimum | Maximum |
| --- | --- | --- |
| Ø Ticks je Zelle | 33.07 | 49.66 |
| Ø Schiffsverluste je Seite | 2.17 | 5.84 |
| Ø überlebende Crew je Seite | 15.8 | 382.8 |

Die Crew- und Munitionsendwerte sind überlebende Besatzung bzw. Munition aus
dem Hüllenstatus; die Simulation verbraucht Crew und Munition nicht als
Attrition-Ressource. Das ist eine Messgrenze, keine neue Regel. Die
Ressourcenstände bleiben in den kurzen Duellen praktisch konstant
(Kampagnenstock, kein vollständiger Wirtschaftslauf).

## 7. Ausreißer in den Detailzellen

Zielband der Detailzellen: 33–67 %. Zusätzlich gilt der Near-Lock-Guard
5–95 %; eine Zelle außerhalb dieses Guards wäre ein praktisch unspielbarer
Hard-Lock. Im finalen Lauf:

- Zellen außerhalb 33–67 %: **48 von 432**
- Zellen außerhalb 5–95 %: **0**
- Referenzmatrix außerhalb 33–67 %: **0 von 432**
- Referenzmatrix außerhalb 5–95 %: **0**

Die auffälligsten Detailzellen (Rassenpaar × Taktik, über alle Profile):

| Spieler-Rasse | Gegner-Rasse | Spieler-Taktik | Gegner-Taktik | Siegquote | 95-%-CI |
| --- | --- | --- | --- | --- | --- |
| Terranisch | Organisch gewachsen | Shield | Hold | 7.50 % | [5.7, 9.9] |
| Terranisch | Organisch gewachsen | Shield | Hold | 7.50 % | [5.7, 9.9] |
| Terranisch | Organisch gewachsen | Shield | Hold | 7.50 % | [5.7, 9.9] |
| Organisch gewachsen | Kristallin | Shield | Shield | 12.83 % | [10.4, 15.7] |
| Organisch gewachsen | Kristallin | Shield | Shield | 12.83 % | [10.4, 15.7] |
| Organisch gewachsen | Kristallin | Shield | Shield | 12.83 % | [10.4, 15.7] |
| Organisch gewachsen | Organisch gewachsen | Hold | Shield | 16.83 % | [14.1, 20.0] |
| Organisch gewachsen | Organisch gewachsen | Hold | Shield | 16.83 % | [14.1, 20.0] |
| Organisch gewachsen | Organisch gewachsen | Hold | Shield | 16.83 % | [14.1, 20.0] |
| Organisch gewachsen | Terranisch | Shield | Shield | 19.50 % | [16.5, 22.9] |
| Organisch gewachsen | Terranisch | Shield | Shield | 19.50 % | [16.5, 22.9] |
| Organisch gewachsen | Terranisch | Shield | Shield | 19.50 % | [16.5, 22.9] |
| Organisch gewachsen | Organisch gewachsen | KeepRange | Shield | 25.17 % | [21.9, 28.8] |
| Organisch gewachsen | Organisch gewachsen | KeepRange | Shield | 25.17 % | [21.9, 28.8] |
| Organisch gewachsen | Organisch gewachsen | KeepRange | Shield | 25.17 % | [21.9, 28.8] |
| Kristallin | Organisch gewachsen | Hold | Hold | 27.67 % | [24.2, 31.4] |
| Kristallin | Organisch gewachsen | Hold | Hold | 27.67 % | [24.2, 31.4] |
| Kristallin | Organisch gewachsen | Hold | Hold | 27.67 % | [24.2, 31.4] |
| Kristallin | Terranisch | Breakthrough | Hold | 30.83 % | [27.3, 34.6] |
| Kristallin | Terranisch | Breakthrough | Hold | 30.83 % | [27.3, 34.6] |
| Kristallin | Terranisch | Breakthrough | Hold | 30.83 % | [27.3, 34.6] |
| Kristallin | Terranisch | Hold | Hold | 32.67 % | [29.0, 36.5] |
| Kristallin | Terranisch | Hold | Hold | 32.67 % | [29.0, 36.5] |
| Kristallin | Terranisch | Hold | Hold | 32.67 % | [29.0, 36.5] |

Referenzmatrix (gleiche Referenzhülle für alle Rassen, isoliert die Taktik):

Keine.

### Einordnung

Die verbleibenden Extreme sind **Rassen-×-Taktik-Hard-Counter**, nicht
Durchschnittsdominanz. Ursache ist die diskrete Kampfauflösung: wenige
Hüllen-/Schildschwellen und Salven entscheiden über einen Schiffskill; ein
einzelner zusätzlicher Treffer kippt eine ganze Zelle. Beispiele sind
Organisch-Plasma gegen Terranisch-Schild und Kristallin-Laser gegen
Organisch-Schild. Eine echte Einebnung würde eine Modelländerung brauchen
(Schadensvarianz, größere Hüllenpools oder Fokusfeuer-Streuung), nicht nur
einen weiteren Datenwert. Diese Modelländerung ist als **offene Entscheidung**
dokumentiert und nicht eigenmächtig eingebaut.

## 8. Produktionsmatrix (Unreal, echte Kampagne)

Die produktionsnahe Matrix `Pax.Campaign.Balance.CampaignMatrix` lief mit
**9,216 Kämpfen**, **0** ungültigen Ergebnissen und
**0** Determinismusfehlern. `pass=True`; Pathologien:
`[]`.

| Rasse | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Rasse | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Terranisch | 53.06 % | [0.0, 0.0] | 3072 |
| Organisch gewachsen | 50.20 % | [0.0, 0.0] | 3072 |
| Kristallin | 53.12 % | [0.0, 0.0] | 3072 |

| Taktik | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Taktik | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
| Hold | 46.14 % | [0.0, 0.0] | 2304 |
| Breakthrough | 52.04 % | [0.0, 0.0] | 2304 |
| Shield | 58.68 % | [0.0, 0.0] | 2304 |
| KeepRange | 51.65 % | [0.0, 0.0] | 2304 |

Die Produktionsmatrix prüft Rasse/Taktik bei 35–65 % und Zell-CIs gegen
10/90; sie ist die Integrations-/Kampagnenprüfung, während die kontrollierte
6×6-Matrix die statistische Hauptaussage liefert.


## 9. Angewandte Werte

| Wert | Aktuell |
| --- | --- |
| Laser | Schaden 1000 ‰, Treffer +12 %, Cooldown 7 |
| Kinetik | Schaden 1100 ‰, Treffer +0 %, Cooldown 8 |
| Plasma | Schaden 950 ‰, Treffer +2 %, Cooldown 8 |
| Organisch-Starter `sh_org_kokon` | Schild-Override 150 ‰ |
| Hold | Treffer +3 %, Hüllendefensive +3 % |
| Breakthrough | Schaden +10 % |
| Shield | Absorption +0 %, Schaden −2 %, Hüllendefensive +2 %, Plasma-DoT-Resistenz 25 % |
| KeepRange | Ausweichen +2 %, Schaden −1 % |

Die Werte stehen in `Data/CombatBalance/({'version': 1, 'weaponFamilies': {'laser': {'damagePermille': 1000, 'cooldownTicks': 7, 'salvoDelta': 0, 'hitBonusPercent': 12}, 'maser': {'damagePermille': 900, 'cooldownTicks': 7, 'salvoDelta': 0, 'hitBonusPercent': 8}, 'kinetik': {'damagePermille': 1100, 'cooldownTicks': 8, 'salvoDelta': 0, 'hitBonusPercent': 0}, 'plasma': {'damagePermille': 950, 'cooldownTicks': 8, 'salvoDelta': 0, 'hitBonusPercent': 2}, 'ion': {'damagePermille': 400, 'cooldownTicks': 6, 'salvoDelta': 0, 'hitBonusPercent': 4}, 'graviton': {'damagePermille': 1250, 'cooldownTicks': 10, 'salvoDelta': 0, 'hitBonusPercent': 2}, 'torpedo': {'damagePermille': 1000, 'cooldownTicks': 10, 'salvoDelta': 0, 'hitBonusPercent': -4}, 'jaeger': {'damagePermille': 900, 'cooldownTicks': 7, 'salvoDelta': 0, 'hitBonusPercent': 6}, 'bomber': {'damagePermille': 1100, 'cooldownTicks': 9, 'salvoDelta': 0, 'hitBonusPercent': 2}, 'bombardement': {'damagePermille': 1000, 'cooldownTicks': 12, 'salvoDelta': 0, 'hitBonusPercent': 0}}, 'shield': {'strengthPermille': 1100}, 'armour': {'strengthPermille': 1100}, 'engine': {'speedPermille': 1000}, 'moduleOverrides': {'waf_laser_1': {'range': 2500}}}, {'version': 1, 'roles': {'Aufklärung': {'hullPermille': 700, 'shieldPermille': 0, 'armour': 0, 'evasionPercent': 22, 'battleSpeed': 340, 'initiative': 18}, 'Jäger': {'hullPermille': 750, 'shieldPermille': 0, 'armour': 0, 'evasionPercent': 18, 'battleSpeed': 320, 'initiative': 16}, 'Eskorte': {'hullPermille': 950, 'shieldPermille': 120, 'armour': 40, 'evasionPercent': 10, 'battleSpeed': 260, 'initiative': 12}, 'Linie': {'hullPermille': 1100, 'shieldPermille': 200, 'armour': 90, 'evasionPercent': 5, 'battleSpeed': 210, 'initiative': 10}, 'Träger': {'hullPermille': 1000, 'shieldPermille': 150, 'armour': 60, 'evasionPercent': 3, 'battleSpeed': 190, 'initiative': 8}, 'Kapital': {'hullPermille': 1300, 'shieldPermille': 300, 'armour': 160, 'evasionPercent': 0, 'battleSpeed': 150, 'initiative': 6}, 'Zivil': {'hullPermille': 500, 'shieldPermille': 0, 'armour': 0, 'evasionPercent': 2, 'battleSpeed': 180, 'initiative': 4}, 'Support': {'hullPermille': 650, 'shieldPermille': 80, 'armour': 30, 'evasionPercent': 6, 'battleSpeed': 200, 'initiative': 8}, 'Spezial': {'hullPermille': 850, 'shieldPermille': 80, 'armour': 60, 'evasionPercent': 4, 'battleSpeed': 200, 'initiative': 8}}, 'hulls': {'sh_sonde': {'hullPermille': 600, 'battleSpeed': 380}, 'sh_spaeher': {'hullPermille': 700, 'evasionPercent': 26}, 'sh_superwaffe': {'hullPermille': 1000, 'battleSpeed': 130}, 'sh_festung': {'hullPermille': 1450}, 'sh_kri_urkristall': {'hullPermille': 1500}, 'sh_org_weltfresser': {'hullPermille': 1100}, 'sh_landungsschiff': {'hullPermille': 600}, 'sh_org_kokon': {'shieldPermille': 150}}}).json` und
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die generierte Datei
`Source/PaxSim/FPaxCombatBalance.cpp` wird mit
`python -B Tools/combat/generate_combat_balance.py` erzeugt. Der Generator-Hash
im finalen Lauf: `authentic race starter designs (hull, weapon family, racial armour)`.

## 10. Offene Entscheidungen

1. **Detail-Hard-Counter**: Einzelne Rassenpaar × Taktik-Zellen bleiben
   außerhalb 33–67 %. Sie sind im Abschnitt 7 vollständig gelistet. Eine
   Modelländerung (Varianz/Fokusfeuer) wäre nötig, um sie zuverlässig zu
   glätten; sie wurde nicht eigenmächtig eingebaut.
2. **Profil-AI**: `standard`, `aggressive`, `defensive` sind identische
   Kalibrierungslabels. Echte AI-Verhaltensprofile wären ein eigener Pass.
3. **Crew/Munition**: Die Simulation verbraucht Crew und Munition nicht als
   Attrition; die Endwerte sind überlebende Besatzung/Munition. Echte
   Verbrauchsregeln wären eine Regeländerung.
4. **Fleet-Size**: Der kontrollierte Harness misst 6×6, die Produktionsmatrix
   3×3. Beide Werte sind ausgewiesen; sie sind nicht austauschbar.

## 11. Reproduzierbarkeit

- Native: `Saved/Automation/TacticBalance-Native-6v6/tactic-balance.json`
- Referenz: `Saved/Automation/TacticBalance-Reference-6v6/tactic-balance.json`
- Produktion: `Saved\Automation\CampaignBalanceMatrix-final-32\campaign-balance-summary.json`
- SHA-256 native: `0e4f592003a3da6d835e4a3aba52cb648633670ec925d15de81d32b855c79fcf`
- SHA-256 reference: `1f9302c7db4f80327fe33b7d33a3be1e63b8fa7b6d1875f85146f3bbec22e6e1`
- SHA-256 production: `439d671c0c5c0a1c9da3c90c880ca19651276a644cc49885ea34a7f82a5ee0e5`
- Zell-CSV: `native-cells.csv`, `reference-cells.csv` (eine Zeile je Zelle).
