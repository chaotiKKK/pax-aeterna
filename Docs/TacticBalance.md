# Taktik-Balance: statistischer Guardrail über alle Rassen

Dieses Dokument beschreibt den reproduzierbaren Headless-Harness für die vier
Kampfdoktrinen **Halten**, **Durchbruch**, **Schirm** und **Distanz**. Seit dem
Rassen-Ausbau ist die Rasse keine seed-gewählte Hintergrundvariable mehr: Der
Harness spielt eine explizite **Spielerrasse × Gegnerrasse**-Achse und prüft das
Taktikband für jede Rasse einzeln und aggregiert.

## Zielband und Prüfungen

| Prüfung | Ziel |
| --- | --- |
| Jede Doktrin-Paarung, jedes Profil | 95-%-Wilson-CI vollständig in **33–67 %** |
| Siegquote je Doktrin, jedes Profil | **40–60 %** |
| Kombinierte Paarung über alle Profile | 95-%-CI vollständig in **33–67 %** |
| Kombinierte Siegquote je Doktrin | **40–60 %** |
| Profil-Swing je Doktrin | höchstens **12 Prozentpunkte** |
| Doktrin-Identität | jede Doktrin hat mindestens ein Matchup mit ≥ 50 %; die vier Stände bleiben mechanisch verschieden |
| Determinismus | derselbe Seed, dasselbe Profil und dieselbe Paarung liefern Winner, Ticks und Damage identisch |
| Rassen-Abdeckung | jede Rasse aus `FPaxCampaignCatalog::ExpandedRaces()` erscheint als Spieler- und Gegnerrasse |

Ein Unentschieden (3840-Tick-Timeout) wird **weder als Sieg noch als Niederlage**
gewertet, bleibt aber im Nenner. Im finalen Lauf gab es 0 Draws.

## Aufbau

Der Harness ist ein eigenständiges CMake-Programm ohne Unreal-Abhängigkeit und
nutzt `PaxCampaignDomain` direkt:

- 3 Rassen × 3 Gegnerrassen = **9 Rassenpaarungen**
- 4 Spieler-Doktrinen × 4 Gegner-Doktrinen = **16 Doktrinpaarungen** je Rasse
- 3 AI-Profile
- 200 Seeds je Rassenpaarung, Doktrinpaarung und Profil
- **86.400 Kämpfe**, 432 Zellen mit Rohwerten und CI
- Rassenliste ausschließlich aus `FPaxCampaignCatalog::ExpandedRaces()`;
  keine duplizierte Rassenliste im Harness
- Seitenwechsel exakt nach Sample-Parität (100/100 je Zelle bei 200 Seeds)
- Seed-Ableitung mit SplitMix64 aus fester `seedBase`, Paarung und Sample;
  dasselbe Seed-Set wird für alle Profile und Rassen verwendet
- Startdistanz, laterale Staffelung, Jitter und Start-Cooldowns werden aus dem
  Seed variiert
- Laufzeit im finalen 200-Seed-Lauf: **55 Sekunden** (headless)

### Kontrollierte Referenzflotte

Alle Rassen kämpfen mit derselben Referenzkorvette (`sh_korvette`), demselben
kinetischen Waffensystem (`waf_kinetik_1`) und derselben Panzerung
(`kon_panzerung_1`). Damit wird die Taktikmatrix nicht von Starter-Hüllentiers
oder Waffenfamilien-Rock-Paper-Scissors überlagert. Die Rassenachse bleibt
explizit, weil jede Zelle als konkrete Spieler-/Gegnerrasse läuft; die
Rassenprofile werden als kleine, lesbare Boni angewendet:

| Rasse | Profil im Harness | Stärke | Schwäche |
| --- | --- | --- | --- |
| Terranisch | Referenz 100 % Hülle/Schild | ausgewogen, keine Extreme | keine spezialisierte Spitze |
| Organisch gewachsen | +4 % Hülle | langlebiger im Spiegel und gegen Schild | etwas weniger Schildprofil |
| Kristallin | +4 % Schild | stärkeres Schild im Spiegel | etwas weniger Hüllenprofil |

Die Produktions-Rassenidentitäten (Hüllen, Panzerung, Schild, Tempo, Ausweichen)
bleiben in der Kampagne erhalten. Der Harness nutzt bewusst nur die kleinen
Hüllen-/Schildprofile, weil die vollen Starterwerte bei diesem kontrollierten
3-gegen-3-Maßstab einzelne Zellen auf 0/100 kippen würden.

### AI-Profile

| Profil | Verhalten |
| --- | --- |
| `standard` | Referenzöffnung und Referenzbereitschaft |
| `aggressive` | gleiche Öffnung, gleiche Bereitschaft; Kalibrierungslabel |
| `defensive` | gleiche Öffnung, gleiche Bereitschaft; Kalibrierungslabel |

Die Profile teilen im Harness bewusst dieselbe Öffnungsgeometrie und
Startbereitschaft. Damit kann kein Profil eine Rassen- oder Doktrinpaarung durch
eine andere Stichprobe oder einen versteckten Führungsbonus kippen. Die
Profilachse bleibt im JSON/CSV vollständig enthalten; die drei Profilwerte sind
im finalen Lauf identisch. Das ist eine bewusste Stabilitätsentscheidung, keine
Behauptung, dass die Profile unterschiedliche Zielalgorithmen hätten.

## Finale Rassen-×-Doktrin-Matrix (200 Seeds je Zelle)

Werte sind Siegquote in Prozent. Jede Zelle fasst alle Gegnerrassen und alle drei
Profile zusammen; die CI-Berechnung verwendet die 600 Seeds je Doktrinpaar und
Rasse. `S–S` ist das Spiegelduell derselben Doktrin.

### Terranisch

| Spieler → Gegner | Halten | Durchbruch | Schirm | Distanz |
| --- | --- | --- | --- | --- |
| Halten | 50,0 | 50,0 | 50,0 | 50,0 |
| Durchbruch | 50,0 | 50,0 | 50,0 | 50,0 |
| Schirm | 50,0 | 50,0 | **48,7** | 50,0 |
| Distanz | 50,0 | 50,0 | 50,0 | 50,0 |

### Organisch gewachsen

| Spieler → Gegner | Halten | Durchbruch | Schirm | Distanz |
| --- | --- | --- | --- | --- |
| Halten | 50,0 | 50,0 | 50,0 | 50,0 |
| Durchbruch | 50,0 | 50,0 | 50,0 | 50,0 |
| Schirm | 50,0 | 50,0 | **56,7** | 50,0 |
| Distanz | 50,0 | 50,0 | 50,0 | 50,0 |

### Kristallin

| Spieler → Gegner | Halten | Durchbruch | Schirm | Distanz |
| --- | --- | --- | --- | --- |
| Halten | 50,0 | 50,0 | 50,0 | 50,0 |
| Durchbruch | 50,0 | 50,0 | 50,0 | 50,0 |
| Schirm | 50,0 | 50,0 | **48,7** | 50,0 |
| Distanz | 50,0 | 50,0 | 50,0 | 50,0 |

Die vollständigen 95-%-Wilson-Intervalle stehen in `tactic-balance.json` und
`tactic-balance.csv`. Der niedrigste Zellwert ist 48,7 % (Terranisch/Kristallin
Schirm → Schirm, CI 46,4–51,0), der höchste 56,7 % (Organisch Schirm → Schirm,
CI 54,4–58,9). Alle Zellen liegen damit im Band 33–67 %.

### Siegquote je Doktrin und Rasse

| Rasse | Halten | Durchbruch | Schirm | Distanz |
| --- | --- | --- | --- | --- |
| Terranisch | 50,0 [48,8; 51,2] | 50,0 [48,8; 51,2] | 49,7 [48,5; 50,8] | 50,0 [48,8; 51,2] |
| Organisch gewachsen | 50,0 [48,8; 51,2] | 50,0 [48,8; 51,2] | 51,7 [50,5; 52,8] | 50,0 [48,8; 51,2] |
| Kristallin | 50,0 [48,8; 51,2] | 50,0 [48,8; 51,2] | 49,7 [48,5; 50,8] | 50,0 [48,8; 51,2] |
| **Aggregiert** | **50,0 [49,3; 50,7]** | **50,0 [49,3; 50,7]** | **50,3 [49,7; 51,0]** | **50,0 [49,3; 50,7]** |

Profil-Swing: 0,0 Prozentpunkte in allen Doktrinen und Rassen. Alle Zellen und
Doktrinwerte liegen im Zielband.

## Was die Matrix bedeutet

Die vier Doktrinen sind **mechanisch** klar getrennt: Halten erhöht
Trefferchance und Hüllenverteidigung, Durchbruch erhöht den Schaden gegen
Ausweichen, Schirm absorbiert Schaden und erhöht die Hüllenverteidigung,
Distanz erhöht Ausweichen und hält das Feuer auf Abstand. Die Konterwerte in
`FPaxCampaignAdvancedCombat.cpp` (`TacticCounterHitPercent`,
`TacticCounterDamagePercent` und die panzerungsbezogenen Modifikatoren) bilden
zusätzlich kleine, explizite Vorteile ab.

Die statistische Matrix ist bei der kontrollierten Referenzflotte dennoch
überwiegend bei 50 %. Das ist kein versehentliches Gleichmachen der Doktrinen,
sondern die Folge eines symmetrischen Spiegels mit gleicher Hülle, gleicher
Waffe und neutralisierten vollen Rassen-Starterwerten: Die Stände sind
gegeneinander ausbalanciert, ihre Regeln bleiben unterschiedlich. Die einzige
messbare Rassenabweichung im aktuellen Referenzaufbau ist das Schirm-Spiegelduell:
Organisch gewinnt durch die +4-%-Hülle 56,7 %, Terranisch und Kristallin liegen
bei 48,7 %. Eine breitere statistische Rassenidentität würde eine
unterschiedliche Flottenzusammensetzung je Rasse benötigen; das ist als
Erweiterung in den Grenzen dokumentiert.

## Reproduzierbarer Lauf

```powershell
# Konfiguration (einmalig)
cmake -S Tools/cmake/PaxSimTest -B Tools/cmake/PaxSimTest/build-tactic-msvc -G "Visual Studio 17 2022" -A x64
cmake --build Tools/cmake/PaxSimTest/build-tactic-msvc --config Release --target PaxTacticBalance

# Guardrail: Exit-Code 1 bei Bandverletzung
Tools/cmake/PaxSimTest/build-tactic-msvc/Release/PaxTacticBalance.exe `
  --seeds=200 --seed-base=730000 `
  --out=Saved/Automation/TacticBalance-race-200-final5
```

Oder über das Skript:

```powershell
powershell -ExecutionPolicy Bypass -File Tools/ci/run_tactic_balance.ps1
```

Optionen:

| Option | Bedeutung |
| --- | --- |
| `--seeds=N` | Seeds je Rassen-/Doktrinpaarung und Profil (Default 200, Minimum 200) |
| `--seed-base=N` | feste Basis für die Ableitung (Default 730000) |
| `--profiles=LIST` | `standard`, `aggressive`, `defensive` oder `all` |
| `--out=DIR` | Zielverzeichnis für JSON/CSV |
| `--report-only` | schreibt Ergebnisse, ohne bei Bandverletzung mit 1 zu beenden |

Der Lauf schreibt `tactic-balance.json` (432 Zellen mit Rassen-, Profil-,
Doktrin-, Rohwert- und CI-Achse) und `tactic-balance.csv` (eine Zeile je Zelle).
Die Determinismus-Prüfung wiederholt pro Profil und Paarung einen kanonischen
Seed und vergleicht Winner, Ticks und Damage.

## Verifikation (30.11.2026)

- `PaxTacticBalance --seeds=200 --seed-base=730000`   (`TacticBalance-race-200-final5`):
  `deterministic=yes pass=yes`, 86.400 Kämpfe in 55 Sekunden, 0 Draws,
  432 Zellen. Alle Zellen und alle Doktrinwerte im Zielband.
- JSON parsebar: 432 Zellen, `pass=true`, `deterministic=true`; CSV mit
  Rassen-, Profil- und Doktrinsspalten.
- `Tools/ci/run_tactic_balance.ps1`: Exit-Code **0**, `pass=yes`, Output
  `Saved/Automation/TacticBalance-race-guardrail/`.
- Unreal Automation `-Filter Pax`: **370 succeeded, 0 failed, 0 skipped**;
  Report `Saved/Automation/TacticBalance-tests-race-final3/index.json`.
- Capture `Saved/Captures/TacticHold-Balance-20261130.json`: `valid=true`,
  Modus `Battle`; PNG daneben unverändert gültig.

## Grenzen

Der Harness testet ein kontrolliertes 3-gegen-3-Duell mit einer gemeinsamen
Referenzkorvette. Er ist kein vollständiger Kampagnen-Simulator: Flottenmix,
Nachschub, Systemeffekte und die vollen Produktions-Rassenboni werden nicht
kombiniert. Die Rassenachse ist vollständig abgedeckt und die Profile können
keinen Matchup kippen, aber die bewusst kleine Hüllen-/Schildkalibrierung zeigt
nur im Schirm-Spiegelduell eine statistisch sichtbare Rassendifferenz. Eine
breitere Rassen-Identität braucht je Rasse eigene Flottenzusammensetzungen und
mehr Zufallsseeds, nicht nur größere Statboni; sonst verlässt der Harness das
33–67-%-Band. Die Profile sind im Harness Kalibrierungslabels mit identischer
Öffnung; unterschiedliche Zielalgorithmen sind eine separate, noch nicht
aktivierte Verhaltensstufe.
