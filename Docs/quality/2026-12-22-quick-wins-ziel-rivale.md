# Quick Wins: Standardziel, Endlosspiel-Kennzeichnung, Rivalenanzeige

Stand: 2026-12-22. Keine Änderung an der Simulation, am Speicherformat oder an
der Matrix. Diese Fassung ordnet die FreePort-Fixtures, den Capture-Pfad und die
Belege dauerhaft und nennt nur tatsächlich ausgeführte Läufe mit ihren
Belegpfaden.

## Ergebnis

- **Standard-Zielvorgabe:** Neue Partien starten mit dem Partieziel **Forschung**
  (`UPaxGameUserSettings::DefaultCampaignGoal = 2`, Property `CampaignGoal = 2`).
  `SetToDefaults()` setzt das Ziel wieder auf Forschung, `ValidateSettings()`
  klemmt den Wert auf 0–3, und der New-Game-Bildschirm fällt ohne Einstellungen
  ebenfalls auf Forschung zurück (belegt durch
  `Pax.Campaign.Session.AiProfiles` und `Pax.Campaign.UI.CampaignGoalRules`).
- **Bestands-Config-Migration:** `CampaignGoalDefaultVersion` markiert die
  einmalige Umstellung. Dateien ohne Marke mit dem früheren Standardwert
  `CampaignGoal=0` werden einmalig auf Forschung gesetzt und die Marke auf 1
  geschrieben; eine danach bewusst gewählte Einstellung „Frei“ (0) bleibt
  erhalten (belegt durch `Pax.Campaign.UI.CampaignGoalRules` an einer
  Legacy-Config). Die vorhandene
  `Project/Saved/Config/WindowsEditor/GameUserSettings.ini` enthält
  `AiAggression=1`, `CampaignGoal=2` und `CampaignGoalDefaultVersion=1`.
- **„Frei“ als Endlosspiel:** `FPaxCampaignGoalTracker::GoalName(Free)` liefert
  „Frei (Endlosspiel)“, die Beschreibung lautet „Endlosspiel ohne Siegbedingung.
  Die Partie läuft weiter, bis eine Seite ausscheidet.“ Die Kurzbeschreibung ist
  „Endlosspiel ohne Siegbedingung.“ Der New-Game-Knopf nutzt `GoalName`; der
  Regelhinweis unter den Zielknöpfen zeigt bei „Frei“ „Endlosspiel: keine
  Warnstufen, kein Sieg durch ein Ziel. Die Partie endet nur durch
  Ausschaltung.“ statt der 75-/90-%- und 100-%-Regel. Englische Texte sind
  ergänzt (belegt durch `Pax.Campaign.Crew.CampaignGoal` und
  `Pax.Campaign.UI.CampaignGoalRules`).
- **Rivale sichtbar auf allen Partie-Bildschirmen:** Der Zielstreifen unter dem
  Forschungsbanner (`CampaignGoalStrip`, sichtbar auf Galaxie, Planet, Forschung,
  Werft, Flotte, Gefecht und Reich) zeigt dauerhaft eine zweite Zeile
  `CampaignGoalStripRival`: `Rivale (<Name>): <Fortschritt>`. Bei 75 % erscheint
  „· Fast erreicht“ in Bernstein, ab 90 % „· Kurz vor dem Ziel“ in Koralle;
  darunter bleibt die Zeile neutral. Die eigene Zeile und der eigene
  Fortschrittsbalken behalten ihre bisherige Warnfarbe. Die Rivalenzeile bleibt
  auch bei 150 % Textgröße in 960×540 und 1280×720 ungeclippt (belegt durch
  `Pax.Campaign.UI.RivalGoalPresentation` und `Pax.Campaign.UI.GoalStripLayout`).
- **Warnung im Lagebericht:** `PaxBriefing::BuildBriefing` erzeugt für den
  Rivalen ab 75 % einen Eintrag `CampaignGoalRivalWarning` (75 % = Warning,
  ab 90 % = Critical, Ziel „Reich öffnen“) mit Name, Ziel, Fortschritt, Prozent
  und dem Hinweis, dass das gegnerische Reich bei 100 % gewinnt; eine
  Frei-Partie zeigt keine Rivalenwarnung (belegt durch
  `Pax.Campaign.UI.RivalGoalPresentation` und `Pax.Campaign.UI.CommandBriefing`).
- **Playthrough-Replays:** Das optionale JSON-Feld `campaignGoal` (0–3,
  Standard 0) pinnt das Ziel eines Menü-Replays. Das Prüfprotokoll enthält
  `campaignGoal` und `startedThroughMenu`. Replays ohne Feld starten mit
  `campaignGoal=0` (Frei), ein Replay mit `campaignGoal=2` startet mit Forschung
  und läuft bis zum Hash-Check durch (belegt durch die drei Playthrough-Läufe
  unter „Finale Läufe“).
- **Capture-Beleg:** Das Capture-JSON enthält zusätzlich `goalRivalWarningLevel`
  und `goalRivalStatus`. Der finale Lauf schrieb
  `goalRivalStatus="Rivale (Organisch gewachsen): 44/48 Technologien · Kurz vor
  dem Ziel"` und `goalRivalWarningLevel=2`; die Skriptprüfung auf Rivalenzeile
  und erwartete Warnstufe lief durch (Exit 0, siehe „Finale Läufe“).

## Kanonischer Fixture-/Capture-Baum

Kanonisch ist **`Development/Tools/ci/`**. Dafür sprechen die Repo-Vorgaben:
`Development` ist der Quellbaum (Doku und bisherige Qualitätsberichte verweisen
auf `Development/Tools/ci/capture_presentation.ps1`; `Shipping-Visual/README.md`
bezeichnet diesen Pfad als „gespiegelt nach `Project/Tools/ci/`“), und die
Capture-Erweiterung mit Rivalenprüfung liegt dort. Der Playthrough-Runner liegt
jetzt ebenfalls im kanonischen Baum unter
`Development/Tools/ci/run_playthrough.ps1` und bindet
`Invoke-PaxBenchmarkProcess.ps1` aus demselben Ordner ein. **`Project/Tools/ci/`**
ist der gespiegelte Laufzeitbaum: Root-Skripte (`Run-Native-Validation.ps1`,
`Test-Visible-Release.ps1`, `Test-PublicPair.ps1`, `Import-Meshy-Ui.ps1`)
verwenden ihn, deshalb bleibt er erhalten und wurde für den
FreePort-Campaign-Playthrough-Pfad synchronisiert:

- `capture_presentation.ps1`, `Get-PaxUnrealProcesses.ps1`,
  `Invoke-PaxBenchmarkProcess.ps1`, `run_playthrough.ps1` und
  `verify_freeport_playthrough_mirror.ps1` sind von `Development/Tools/ci/`
  nach `Project/Tools/ci/` kopiert und byte-gleich. Beide Fassungen von
  `capture_presentation.ps1` und `run_playthrough.ps1` wurden mit dem
  PowerShell-Parser fehlerfrei geparst.
- Alle 14 Fixture-JSONs im obersten Ordner von `Development/Tools/ci/fixtures/`
  sind nach `Project/Tools/ci/fixtures/` kopiert; die Dateilisten sind gleich
  und jede Datei ist byte-gleich. Damit enthält `Project/Tools/ci/fixtures/`
  keine alten 1.0.5-Fog-Fixtures mehr als aktuelle Fixtures.
- `fixtures/README.md` und `fixtures/legacy-1.0.5/` (README und zwei
  Legacy-JSONs) sind in beiden Bäumen byte-gleich vorhanden.
- Die Ein-Baum-Regel prüft `Development/Tools/ci/verify_freeport_playthrough_mirror.ps1`
  fail-closed per SHA-256 über die neun Spiegeldateien und die Fixture-JSON-Liste.
  Im sauberen Zustand melden beide Fassungen
  `PASS freeport mirror identical: 9 mirrored files and 14 fixture JSONs`
  (Exit 0). Der Spiegel ist außerdem ausführbar: Playthrough und Capture aus
  `Project/Tools/ci/` endeten mit Exit 0 und denselben Hash-/Statuswerten wie
  die Development-Läufe; eine temporäre Drift führte nachweislich zu Exit 1
  (siehe „Mirror-Läufe und Fail-closed-Nachweis“).
- Andere CI-Skripte und historische Unterordner unter
  `Development/Tools/ci/fixtures/` (alte Arbeitsfixtures und -läufe) sind nicht
  Teil des FreePort-Pfads und wurden nicht verändert.

## Fixtures und Taktik-/Kolonie-Stand

Alle drei FreePort-Fixtures sind Format 14 und liegen im kanonischen Ordner
`Development/Tools/ci/fixtures/` (gespiegelt nach
`Project/Tools/ci/fixtures/`):

- `Development/Tools/ci/fixtures/campaign-playthrough-fog-shield-42.json`:
  `campaignGoal` fehlt (Standard 0), `finalTick=9170`,
  `tableStateHash=10596606654803642389`, 32 Orders,
  `capturedPlanets=[82,83,62]`. Die Grenzwache startet auf Schild (Taktik 2,
  „Grenzwache auf Schirm stellen“); das Sol-Gefecht ab Tick 2380 nutzt
  Durchbruch (Taktik 1, „Grenzwache auf Durchbruch stellen“); Berichtsbefehl
  Tick 2460 Taktik 0 („Nach Gefechtssieg Stellung halten“); Einsatzflotte
  Tick 8650 Taktik 1 („Einsatzflotte auf Durchbruch stellen“).
- `Development/Tools/ci/fixtures/campaign-playthrough-fog-keep-range-42.json`:
  `campaignGoal` fehlt (Standard 0), `finalTick=9170`,
  `tableStateHash=12594299295980169790`, 32 Orders,
  `capturedPlanets=[82,83,62]`. Grenzwache zu Beginn auf Schild (Taktik 2,
  „Grenzwache auf Schirm stellen“); Sol-Gefecht ab Tick 2380 mit
  Waffenreichweite (Taktik 3, „Grenzwache haelt Waffenreichweite“);
  Berichtsbefehl Tick 2460 Taktik 0; Einsatzflotte Tick 8650 Taktik 1.
- `Development/Tools/ci/fixtures/campaign-playthrough-fog-goal2-42.json`:
  `campaignGoal=2`, `finalTick=9470`, `tableStateHash=6907789880261541560`,
  31 Orders, `capturedPlanets=[82,62,22]`. Grenzwache zu Beginn auf Durchbruch
  (Taktik 1, „Grenzwache auf Durchbruch stellen“); Gefecht Tick 8981 Taktik 1
  („Landungskorvette auf Durchbruch stellen“); Berichtsbefehl Tick 9010
  Taktik 0; Einsatzflotte Tick 8650 Taktik 1. Design-IDs 5 (Distanzbomber) und
  6 (Landungskorvette) sind die Ziel-2-Zuordnung.

Die bewusste Abweichung der Kolonien: Die 1.0.5-Originale hatten
`capturedPlanets=[82,83,22]`; die migrierten Shield- und KeepRange-Fixtures
haben `[82,83,62]` (Kolonieauswahl 22 → 62), die Goal-2-Fixture `[82,62,22]`.
Die ursprünglichen 1.0.5-Fixtures liegen dauerhaft dokumentiert unter
`Development/Tools/ci/fixtures/legacy-1.0.5/` (gespiegelt nach
`Project/Tools/ci/fixtures/legacy-1.0.5/`):
`campaign-playthrough-fog-shield-42.json` mit `finalTick=3723`, Hash
`13552253079209200375`, 37 Orders, `[82,83,22]`, und
`campaign-playthrough-fog-keep-range-42.json` mit `finalTick=3728`, Hash
`12176868452957503790`, 37 Orders, `[82,83,22]`. Beide sind reine
Archivbelege und mit dem aktuellen Regelstand nicht mehr lauffähig.

## Finale Läufe

### Playthrough-Replays (Format 14)

Ausgeführt mit dem gebauten Editor (`Project/PaxAeterna.uproject`) über:

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Development/Tools/ci/run_playthrough.ps1 -Fixture Development/Tools/ci/fixtures/<Fixture> -OutputDir QuickWins-Ziel-Rivale-Belege/<Lauf>
```

| Fixture | Beleg | campaignGoal | startedThroughMenu | Tick | State-Hash | Orders | Battle/Shots | Ergebnis |
| --- | --- | ---: | --- | ---: | --- | ---: | --- | --- |
| `campaign-playthrough-fog-shield-42.json` | `QuickWins-Ziel-Rivale-Belege/playthrough-fog-shield-42/result.json` | 0 | `true` | 9170 | `10596606654803642389` | 32 | `battleId=1`, 12 Shots | `pass=true`, `runner.log` `exitCode=0` |
| `campaign-playthrough-fog-keep-range-42.json` | `QuickWins-Ziel-Rivale-Belege/playthrough-fog-keep-range-42/result.json` | 0 | `true` | 9170 | `12594299295980169790` | 32 | `battleId=1`, 12 Shots | `pass=true`, `runner.log` `exitCode=0` |
| `campaign-playthrough-fog-goal2-42.json` | `QuickWins-Ziel-Rivale-Belege/playthrough-fog-goal2-42/result.json` | 2 | `true` | 9470 | `6907789880261541560` | 31 | `battleId=1`, 7 Shots | `pass=true`, `runner.log` `exitCode=0` |

Alle drei `result.json` haben außerdem gemeinsam: `failure=""`,
`decisionEventsVersion=0`, `survivingOwnShips=2`, `rivalShips=0`,
`rivalPlanets=0`, `playerOutcome="Victory"`, `rivalOutcome="Defeat"`,
`saveLoadVerified=true`, `fogOfWarEnabled=true`, `clockStopped=true`,
`lateCommandRejected=true`; `researchScreen`, `shipyardScreen`, `battleScreen`
und `battleReportScreen` sind jeweils `true`. Jeder Laufordner enthält nur
`result.json`, `result.png`, `playthrough.log` und `runner.log`. Alle drei
`runner.log` nennen als `callerScript` den kanonischen Runner
`Development\Tools\ci\run_playthrough.ps1`, als Fixture-Argument die jeweilige
Datei unter `Development\Tools\ci\fixtures\` und `exitCode=0`.

### Capture

Ausgeführt mit dem kanonischen Skript:

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Development/Tools/ci/capture_presentation.ps1 -Mode Galaxy -CampaignGoal 2 -GoalWarning 2 -Width 1280 -Height 720 -Output QuickWins-Ziel-Rivale-Belege/capture-galaxy-goal2/capture-galaxy-goal2 -Project Project/PaxAeterna.uproject
```

Ergebnis (Exit 0 laut `capture-galaxy-goal2.PSScriptRunner.log`; JSON, PNG,
Engine-Log und Runner-Log liegen unter
`QuickWins-Ziel-Rivale-Belege/capture-galaxy-goal2/`):

- `valid=true`, `campaignGoal=2`, `goalTitle="Partieziel · Forschung"`,
  `goalStatus="44/48 Technologien · Kurz vor dem Ziel"`, `goalWarningLevel=2`,
  `goalStripVisible=true`
- `goalRivalStatus="Rivale (Organisch gewachsen): 44/48 Technologien · Kurz vor
  dem Ziel"`, `goalRivalWarningLevel=2`
- `captureGuard.valid=true`, `imagesChecked=1`, `imagesBlack=0`,
  `viewport=[1280,720]`, `actualScreen="Galaxy"`, `aiDifficulty=1`,
  `stateHash=15075043883937437164`; PNG mit 663128 Bytes vorhanden
- Die Skriptprüfung prüft bei `GoalWarning > 0` und
  `CampaignGoal in (2,3)`, dass `goalRivalStatus` mit `Rivale` oder `Rival`
  beginnt und `goalRivalWarningLevel` der erwarteten Warnstufe entspricht; der
  Lauf passierte beide Prüfungen ohne Abbruch.

### Mirror-Läufe und Fail-closed-Nachweis

Alle neuen Belege liegen unter `QuickWins-Ziel-Rivale-Belege/mirror-proof/`.
Die Bestandsbelege unter `QuickWins-Ziel-Rivale-Belege/` (ohne `mirror-proof/`)
und `QuickWins-Rival-Tests8/` blieben unverändert (SHA-256-Vorher/Nachher in
`QuickWins-Ziel-Rivale-Belege/mirror-proof/existing-evidence-integrity.txt`).

**Playthrough aus dem Spiegel.** Ausgeführt mit
`Project/Tools/ci/run_playthrough.ps1` und dem Fixture aus dem Spiegel:

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Project/Tools/ci/run_playthrough.ps1 -Fixture Project/Tools/ci/fixtures/campaign-playthrough-fog-goal2-42.json -OutputDir QuickWins-Ziel-Rivale-Belege/mirror-proof/playthrough-fog-goal2-42
```

- Beleg: `QuickWins-Ziel-Rivale-Belege/mirror-proof/playthrough-fog-goal2-42/result.json`
  und `runner.log`; `pass=true`, `exitCode=0`, `campaignGoal=2`,
  `startedThroughMenu=true`, Tick 9470,
  `stateHash=6907789880261541560`, 31 Orders, `battleId=1`, 7 Shots.
- `runner.log` nennt
  `callerScript=...\Project\Tools\ci\run_playthrough.ps1` und
  `-PaxCampaignPlaythrough=...\Project\Tools\ci\fixtures\campaign-playthrough-fog-goal2-42.json`.
- Gegenüber dem Development-Lauf
  `QuickWins-Ziel-Rivale-Belege/playthrough-fog-goal2-42/result.json` sind alle
  Werte gleich; einziger Unterschied ist der Ausgabepfad `terminalSavePath`
  unter `mirror-proof/`.

**Capture aus dem Spiegel.** Ausgeführt mit
`Project/Tools/ci/capture_presentation.ps1`:

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Project/Tools/ci/capture_presentation.ps1 -Mode Galaxy -CampaignGoal 2 -GoalWarning 2 -Width 1280 -Height 720 -Output QuickWins-Ziel-Rivale-Belege/mirror-proof/capture-galaxy-goal2/capture-galaxy-goal2 -Project Project/PaxAeterna.uproject
```

- Beleg: `QuickWins-Ziel-Rivale-Belege/mirror-proof/capture-galaxy-goal2/capture-galaxy-goal2.json`
  und `.PSScriptRunner.log`; `captureGuard.valid=true`, Exit 0,
  `campaignGoal=2`, `goalWarningLevel=2`, `goalRivalWarningLevel=2`,
  `goalStripVisible=true`,
  `goalRivalStatus="Rivale (Organisch gewachsen): 44/48 Technologien · Kurz vor dem Ziel"`,
  `stateHash=15075043883937437164`, `viewport=[1280,720]`,
  `actualScreen="Galaxy"`, `aiDifficulty=1`.
- `capture-galaxy-goal2.PSScriptRunner.log` nennt
  `callerScript=...\Project\Tools\ci\capture_presentation.ps1` und `exitCode=0`.
- Gegenüber dem Development-Capture
  `QuickWins-Ziel-Rivale-Belege/capture-galaxy-goal2/capture-galaxy-goal2.json`
  sind alle Status-, Hash- und Guard-Gültigkeitswerte gleich; nur die
  Bildmesswerte `captureGuard.minMeanLuma` (16,5222 → 15,8848) und
  `captureGuard.minNonBlackPercent` (40,2778 → 39,2986) weichen ab. Das PNG
  liegt vor (622246 Bytes; Development: 663128 Bytes); die PNG-Dateien sind
  nicht byte-gleich.

**Fail-closed-Nachweis.** Protokoll:
`QuickWins-Ziel-Rivale-Belege/mirror-proof/verify-failclosed.log`. Geprüft mit
`Development/Tools/ci/verify_freeport_playthrough_mirror.ps1`:

- Sauberer Ausgangszustand: `PASS freeport mirror identical: 9 mirrored files
  and 14 fixture JSONs`, Exit 0.
- Drift 1: Zeile `TEMP-DRIFT-PROBE-2026-12-22` an
  `Project/Tools/ci/fixtures/README.md` angehängt (SHA-256
  `adfd357a...` → `78bb8aa0...`); Prüfskript meldete
  `FAIL different: fixtures\README.md`, Exit 1.
- Rollback 1: Datei aus `Development/Tools/ci/fixtures/README.md` kopiert;
  SHA-256 wieder
  `adfd357a69cc28cb09f928b14ff2c44f2734c33a87382617fdea773d6e23814c`;
  `cmp` Exit 0; `git diff --no-index` Exit 0.
- Drift 2: Zeilenumbruch an
  `Project/Tools/ci/fixtures/campaign-playthrough-fog-goal2-42.json` angehängt
  (SHA-256 `1683644b...` → `d5790f04...`); Prüfskript meldete
  `FAIL different fixture: campaign-playthrough-fog-goal2-42.json`, Exit 1.
- Rollback 2: Datei aus `Development/Tools/ci/fixtures/` kopiert; SHA-256
  wieder
  `1683644ba6c3a69afc35021eb2b415e097170a3b911d45915699cf617741e1f6`;
  `cmp` Exit 0; `git diff --no-index` Exit 0.
- Sauberer Endzustand: Prüfskript aus `Development/Tools/ci/` und aus
  `Project/Tools/ci/` meldete jeweils PASS mit Exit 0.
- Git-Kontext: Im Arbeitsordner existiert kein Git-Repository; `git status
  --short` endet mit `fatal: not a git repository` (Exit 128). `git status` ist
  daher nicht anwendbar; der Rollback ist per Prüfskript, SHA-256, `cmp` und
  `git diff --no-index` (beide Exit 0) belegt.

### Gezielte Quick-Wins-Testsuite

Ausgeführt mit `Run-Test-Direct.ps1` (Filter der zwölf Tests, Report
`QuickWins-Rival-Tests8`): **12 von 12 Tests erfolgreich**, 0 Fehler, 0
„not run“, 0 Warnungen (`QuickWins-Rival-Tests8/index.json`, `reportCreatedOn`
`2026.12.22-19.22.19`):

- `Pax.Campaign.Crew.CampaignGoal`: Endlosspiel-Name, Beschreibung, EN-Texte
  für Label, Beschreibung, Regelhinweis, Rivalenstreifen-Format und
  Lagebericht.
- `Pax.Campaign.Rules.CampaignGoal`: Schwellen 75 %/90 % (Simulation
  unverändert).
- `Pax.Campaign.Session.AiProfiles`: Standardwerte der Einstellungen.
- `Pax.Campaign.UI.CampaignGoalRules`: Migration einer Legacy-Config
  (`CampaignGoal=0`, Marke 0) auf Forschung, danach bleibt eine explizite
  „Frei“-Wahl erhalten; `SetToDefaults` setzt Forschung; Forschung ist im
  New-Game-Bildschirm vorausgewählt; „Frei (Endlosspiel)“ ist beschriftet,
  wählbar und zeigt die Endlosspiel-Beschreibung sowie den
  Endlosspiel-Regelhinweis; Rückwahl auf Forschung stellt den
  75-/90-/100-%-Hinweis wieder her; Start kopiert Ziel und Schwierigkeit;
  eigene Schwellen und Ausgang unverändert.
- `Pax.Campaign.UI.RivalGoalPresentation`: Rivalenzeile im Zielstreifen mit
  Name und Fortschritt; 35/48 ohne Warnung, 36/48 Bernstein + „Fast erreicht“
  + Lagebericht (Warning), 43/48 ohne zweite Warnung, 44/48 Koralle + „Kurz vor
  dem Ziel“ + Lagebericht (Critical); auf allen sieben Partie-Bildschirmen ist
  der Streifen sichtbar und die Rivalenzeile samt Farbe vorhanden; „Frei“
  zeigt Endlosspiel-Label, keine Rivalenzeile, keinen Streifen und keine
  Lagebericht-Warnung.
- `Pax.Campaign.UI.GoalStripLayout`: Forschungspartie mit Rivale bei 44/48
  (90 %, Warnstufe 2), alle sieben Partie-Bildschirme × DE/EN × Textgröße
  100 %/150 % × 960×540/1280×720 (56 Fälle): Streifen und Rivalenzeile
  sichtbar, Fortschritt und Warnsuffix im Text, Rivalenzeile nicht geclippt
  (`Desired <= Local + 1,5`), innerhalb des Streifens und Viewports, keine
  Überlappung mit `ShellPages` oder `CampaignFooterRow`.
- `Pax.Campaign.UI.CommandBriefing`: bestehendes Lagebericht-Verhalten
  unverändert (Frei-Partie ohne Rivalenwarnung).
- `Pax.Campaign.UI.CompactMenuContract`, `Pax.Campaign.UI.LayoutMatrix`:
  New-Game-Seite und alle Bildschirme in 960×540 und 1280×720, DE/EN,
  Textgröße 100/125/150 % ohne Überlauf/Überlappung (LayoutMatrix startet
  weiterhin eine Frei-Partie; den Zielstreifen prüft `GoalStripLayout`).
- `Pax.Campaign.UI.CampaignOutcome`, `Pax.Campaign.UI.PolishInteraction`,
  `Pax.Campaign.UI.StartFocusAndSpace`: unverändert grün.

Die Suite wurde für den Mirror-Nachweis nicht erneut ausgeführt;
`QuickWins-Rival-Tests8/index.json` ist unverändert und weist weiter 12
erfolgreiche, 0 fehlgeschlagene und 0 nicht ausgeführte Tests aus.

Build-Basis ist unverändert `Editor-QuickWins-Replay-Build1.log` (`Result:
Succeeded`, 137,93 s); in dieser Runde wurde kein Quellcode geändert.

## Belegablage

- `QuickWins-Ziel-Rivale-Belege/`: dauerhafte Belege der finalen
  Development-Läufe. `playthrough-fog-shield-42/`,
  `playthrough-fog-keep-range-42/` und `playthrough-fog-goal2-42/` enthalten
  jeweils `result.json`, `result.png`, `runner.log` und `playthrough.log`;
  `capture-galaxy-goal2/` enthält `capture-galaxy-goal2.json`, `.png`, `.log`
  und `.PSScriptRunner.log`.
- `QuickWins-Ziel-Rivale-Belege/mirror-proof/`: Belege der Mirror-Läufe
  (`playthrough-fog-goal2-42/`, `capture-galaxy-goal2/`), Fail-closed-Protokoll
  `verify-failclosed.log`, Integritätsnachweis
  `existing-evidence-integrity.txt` und `README.md`. Die zuvor vorhandenen
  Belege unter `QuickWins-Ziel-Rivale-Belege/` und `QuickWins-Rival-Tests8/`
  blieben unverändert.
- `QuickWins-Rival-Tests8/index.json`: Testreport der zwölf gezielten Tests.
- `Development/Tools/ci/fixtures/legacy-1.0.5/`: dauerhafte Legacy-Backups
  (gespiegelt nach `Project/Tools/ci/fixtures/legacy-1.0.5/`).
- Runner und Mirror-Prüfung: `Development/Tools/ci/run_playthrough.ps1` und
  `Development/Tools/ci/verify_freeport_playthrough_mirror.ps1` (gespiegelt nach
  `Project/Tools/ci/`). Der frühere Scratch-Ordner `QuickWins-Replay/` wurde
  entfernt; dort liegen keine Werkzeuge, Ergebnisse oder Backups mehr.

## Grenzen

- Keine Sichtprüfung des Capture-PNGs; belegt sind JSON-Werte, PNG-Existenz und
  Capture-Guard. Die PNG-Dateien des Development- und des Mirror-Captures sind
  nicht byte-gleich. Die konkrete Optik des zweizeiligen Streifens auf
  1920×1080 und 960×540 sollte einmal im Spiel angesehen werden; die
  Layoutabdeckung belegt `Pax.Campaign.UI.GoalStripLayout`.
- Nicht geprüft: eigener Hinweiston oder Chronikeintrag für die Rivalenwarnung;
  die Läufe belegen die Anzeige in Zielstreifen, Capture-JSON und Lagebericht.
- Die Format-14-Fixtures prüfen den aktuellen Ablauf, nicht mehr den
  historischen 1.0.5-Stand. Die Shield-Fixture nutzt Schild nur in der
  Eröffnung und kämpft das Sol-Gefecht mit Durchbruch; die KeepRange-Fixture
  nutzt Schild in der Eröffnung und Waffenreichweite im Gefecht. Die
  1.0.5-Originale sind reine Archivbelege unter `legacy-1.0.5/`.
- Der Capture-Lauf deckt den Galaxie-Bildschirm bei 1280×720 mit Forschung und
  Warnstufe 2 ab; die anderen Partie-Bildschirme, Textgrößen und Auflösungen
  deckt `Pax.Campaign.UI.GoalStripLayout` ab.
- In `Project/Tools/ci/` sind nur die FreePort-Dateien
  (`capture_presentation.ps1`, `Get-PaxUnrealProcesses.ps1`,
  `Invoke-PaxBenchmarkProcess.ps1`, `run_playthrough.ps1`,
  `verify_freeport_playthrough_mirror.ps1`, Fixture-JSONs, `fixtures/README.md`,
  `fixtures/legacy-1.0.5/`) mit `Development/Tools/ci/` synchronisiert; andere
  CI-Skripte wurden nicht angeglichen. Der Spiegel wurde mit dem
  Goal-2-Playthrough und dem Galaxy-Capture ausgeführt (beide Exit 0, gleiche
  Hash-/Statuswerte; siehe „Mirror-Läufe und Fail-closed-Nachweis“); die
  Shield- und KeepRange-Fixture wurden über den Spiegel nicht erneut
  ausgeführt.
- Im Arbeitsordner gibt es kein Git-Repository; `git status` ist nicht
  anwendbar (Exit 128). Der Rollback-Nachweis nutzt deshalb Prüfskript,
  SHA-256, `cmp` und `git diff --no-index`.
- Die Matrix wurde nicht neu gefahren, weil Simulation und Zustand unverändert
  sind.
