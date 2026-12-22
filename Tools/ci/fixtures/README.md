# Campaign-Playthrough-Fixtures

Kanonischer Baum für die FreePort-Campaign-Playthrough-Fixtures und den
Capture-Lauf ist `Development/Tools/ci/` (Quelle und Doku). `Project/Tools/ci/`
ist der gespiegelte Laufzeitbaum für Builds über `Project/PaxAeterna.uproject`.
Die Fixture-JSONs dieses Ordners, `legacy-1.0.5/`, `fixtures/README.md`,
`capture_presentation.ps1`, `Get-PaxUnrealProcesses.ps1`,
`Invoke-PaxBenchmarkProcess.ps1`, `run_playthrough.ps1` und
`verify_freeport_playthrough_mirror.ps1` sind in beiden Bäumen byte-gleich zu
halten. `Development/Tools/ci/verify_freeport_playthrough_mirror.ps1` prüft das
fail-closed (SHA-256 und Fixture-Dateilisten).

## Format-14-FreePort-Replays (aktueller Regelstand)

| Fixture | campaignGoal | finalTick | tableStateHash | Orders | capturedPlanets |
| --- | ---: | ---: | --- | ---: | --- |
| `campaign-playthrough-fog-shield-42.json` | 0 (Feld fehlt) | 9170 | `10596606654803642389` | 32 | `[82,83,62]` |
| `campaign-playthrough-fog-keep-range-42.json` | 0 (Feld fehlt) | 9170 | `12594299295980169790` | 32 | `[82,83,62]` |
| `campaign-playthrough-fog-goal2-42.json` | 2 | 9470 | `6907789880261541560` | 31 | `[82,62,22]` |

Taktikstand: Die beiden 1.0.5-migrierten Fixtures setzen die Grenzwache zu
Beginn auf Schild (Taktik 2). Im Sol-Gefecht ab Tick 2380 nutzt die
Shield-Fixture Durchbruch (Taktik 1), die KeepRange-Fixture Waffenreichweite
(Taktik 3). Die Goal-2-Fixture nutzt in Öffnung und Gefecht Durchbruch
(Taktik 1). Die Labels der Taktikbefehle entsprechen den Taktikwerten.

## Playthrough-Lauf

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -File Development/Tools/ci/run_playthrough.ps1 -Fixture Development/Tools/ci/fixtures/<Fixture> -OutputDir <Ordner>
```

Der Lauf schreibt `result.json`, `runner.log`, `playthrough.log` und
`result.png` in den Ausgabeordner. Der Runner liegt auch im Spiegel
`Project/Tools/ci/`.

## Legacy 1.0.5

`legacy-1.0.5/` enthält die ursprünglichen Fog-Fixtures (Shield: Tick 3723,
Hash `13552253079209200375`; KeepRange: Tick 3728, Hash
`12176868452957503790`; jeweils 37 Orders und `capturedPlanets [82,83,22]`).
Sie passen nicht mehr zum aktuellen Regelstand und sind reine Archivbelege;
die aktuellen Fassungen liegen eine Ebene höher.

Die übrigen `*.json` und historischen Unterordner in diesem Ordner sind ältere
Arbeitsfixtures bzw. -läufe und nicht Teil der FreePort-Belegreihe vom
2026-12-22.
