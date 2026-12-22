# Rang 1: Partieziel und Schwierigkeit als Spielregeln

## Ergebnis

- Partieziel und Schwierigkeit stehen jetzt im Partie-Setup (`FPaxCampaignSetup`)
  und gelten fest für die laufende Partie. Ein Wechsel in den Optionen oder im
  New-Game-Bildschirm ändert nur noch die Vorauswahl für neue Partien.
- Die Simulation wertet das Ziel aus, vergibt Warnstufen bei 75 % und 90 % und
  beendet die Partie mit Sieg oder Niederlage. Das Speicherformat 19 sichert die
  Felder; Partien mit Standardwerten behalten ihre bisherige Formatversion.
- Die KI wurde über 20 Seeds je Schwierigkeitsstufe und Ziel gemessen
  (240 Partien, 120 Minuten Grenze, 8 Systeme): Die Zielregeln greifen, die
  Stufen ändern Angriffstempo und Schlachtenzahl, aber nicht den Ausgang.

## Regeln

### Partieziel (`Setup.CampaignGoal`)

| Ziel | Bedingung | Zielwert bei 8 Systemen |
| --- | --- | --- |
| Frei (0) | Kein Ziel. Die Partie endet nur durch Ausschaltung. | – |
| Vorherrschaft (1) | Mehrheit **aller** Systeme: mindestens ein eigener, lebender Planet mit Bevölkerung > 0 je System. | 5 Systeme |
| Forschung (2) | 48 abgeschlossene Technologien. | 48 |
| Wirtschaft (3) | Energie + Legierungen + Einfluss zusammen. | 4000 |

- **Ausgang:** Zuerst zählt die Ausschaltung des Gegners (Grund `Conquest`).
  Danach gilt ein erreichtes Spielerziel: Der Spieler gewinnt, jeder andere
  Reich verliert (`Goal`). `GetOutcomeReason(EmpireId)` nennt den Grund.
- **Warnungen:** Stufe 1 ab 75 % (Bernstein), Stufe 2 ab 90 % (Koralle). Die
  Stufe steigt nur, wird nie wiederholt und löst keine Auto-Pause aus. Sie wird
  als Ereignis `CampaignGoalWarning` (EntityId = Stufe) gespeichert und im
  Statusstreifen unter dem Forschungsbanner, im Reich-Bildschirm und im
  Abschlussbericht angezeigt.
- **Kalibrierung:** 12 Technologien waren nach 3,7 Minuten erreicht. Für eine
  Partie von etwa einer Stunde wurde das Forschungsziel auf 48 gesetzt
  (Messung: 64,2 min). Das Wirtschaftsziel 4000 wird nach 60–65 Minuten erreicht.
- **Hinweis Vorherrschaft:** Bei 5 von 8 Systemen sind 4/5 = 80 % und 5/5 = Sieg.
  Die 90-%-Warnung ist mit diesem Zielwert daher nicht erreichbar; Stufe 1
  erscheint bei 4/5 (80 %), während 3/5 (60 %) noch darunter liegt.
- **Format:** Version 19 wird nur geschrieben, wenn Ziel ≠ Frei, Schwierigkeit ≠
  Offizier oder Warnstufe ≠ 0 ist. Sonst bleibt die bisherige Version erhalten.
  `NewGame` lehnt Ziel oder Schwierigkeit ohne erweiterten Katalog ab.

### Schwierigkeit (`Setup.AiDifficulty`)

| Stufe | Späher-Start | Angriff ab | Gewünschte Kriegsschiffe |
| --- | --- | --- | --- |
| Rekrut (0) | 300 s | zwei Schiffe Überzahl (eigene > Ziel + 1) | so viele wie der Gegner (mindestens 1) |
| Offizier (1) | 150 s | ein Schiff Überzahl (eigene > Ziel) | ein Schiff mehr als der Gegner (mindestens 2) |
| Admiral (2) | 75 s | Gleichstand gilt als ausreichend (eigene ≥ Ziel) | zwei Schiffe mehr als der Gegner (mindestens 3) |

- `GetAiDifficultyFor(EmpireId)` liefert für das gegnerische Reich die gewählte
  Stufe. Ein KI-gesteuerter Spieler rechnet immer mit Offizier (1).
- `SetAiAggression`, `GetAiAggression` und das Member im Subsystem wurden
  entfernt. Die Option „KI-Verhalten“ und die New-Game-Knöpfe ändern nur die
  Einstellung `AiAggression` in den Benutzervorgaben. `StartCampaign` kopiert
  Ziel und Schwierigkeit in das Setup der neuen Partie.
- Der New-Game-Bildschirm nennt die Faktoren der Stufe und den Regelhinweis
  „Gilt fest für diese Partie. Warnung bei 75 % und 90 %, Sieg bei 100 %.“

## Messung der KI

- Werkzeug: `Development/Tools/cmake/PaxAiMatrix/AiMatrixHarness.cpp`, Ziel
  `PaxAiMatrix` in `Tools/cmake/PaxSimTest/CMakeLists.txt`.
- Lauf: `PaxAiMatrix.exe --seeds 20 --minutes 120 --out Development/Docs/quality/balance/rank1-ai-matrix`
  (345 s, 16 Threads, 240 Partien, 8 Systeme, Setup wie die BuildShell-Vorgaben).
- Der Spieler wird per `SetEmpireAI(0, true)` von der KI gesteuert. Für Forschung
  und Wirtschaft spielt ein Ziel-Bot tall: keine Border-Offensive, keine
  Kolonisierung, keine neuen Kriegsschiffe; alle 600 Ticks ein Gebäude
  (Forschung bevorzugt Labor, Wirtschaft Mine/Kraftwerk; Wirtschaft investiert
  bis 3000 und hortet danach). Frei und Vorherrschaft nutzen die Standard-KI.
- Der Ziel-Bot ist ausdrücklich nur ein Messwerkzeug: `Setup.bGoalMeasurementBot`
  wird nicht gespeichert, nie vom Spiel gesetzt und nur vom Matrix-Harness
  eingeschaltet. `IsGoalMeasurementBot(EmpireId)` prüft das Flag, den erweiterten
  Katalog, das Spieler-Reich, `bAI` und die Ziele Forschung/Wirtschaft. Ohne das
  Flag verhält sich ein KI-gesteuerter Spieler wie bisher.
- Ausgabe: `rank1-ai-matrix/ai-matrix.json` und `ai-matrix.csv` (je Seed und
  aggregiert). Zwei Läufe mit einem Seed ergaben eine identische CSV.

| Stufe | Ziel | Siege | Niederlagen | Unentschieden | Offen | davon Ziel-Siege | Mittlere Dauer | Schlachten (Mittel) | Erste Schlacht |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Rekrut | Frei | 0 | 0 | 0 | 20 | 0 | 120,0 min | 181,6 | 29,4 min |
| Rekrut | Vorherrschaft | 0 | 0 | 0 | 20 | 0 | 120,0 min | 181,6 | 29,4 min |
| Rekrut | Forschung | 20 | 0 | 0 | 0 | 20 | 64,2 min | 147,3 | 5,8 min |
| Rekrut | Wirtschaft | 20 | 0 | 0 | 0 | 20 | 61,7 min | 140,8 | 5,8 min |
| Offizier | Frei | 0 | 0 | 0 | 20 | 0 | 120,0 min | 111,2 | 29,9 min |
| Offizier | Vorherrschaft | 0 | 0 | 0 | 20 | 0 | 120,0 min | 111,2 | 29,9 min |
| Offizier | Forschung | 20 | 0 | 0 | 0 | 20 | 64,2 min | 194,8 | 3,3 min |
| Offizier | Wirtschaft | 20 | 0 | 0 | 0 | 20 | 63,3 min | 194,8 | 3,3 min |
| Admiral | Frei | 0 | 0 | 0 | 20 | 0 | 120,0 min | 211,2 | 2,3 min |
| Admiral | Vorherrschaft | 0 | 0 | 0 | 20 | 0 | 120,0 min | 211,2 | 2,3 min |
| Admiral | Forschung | 20 | 0 | 0 | 0 | 20 | 64,2 min | 94,3 | 1,4 min |
| Admiral | Wirtschaft | 20 | 0 | 0 | 0 | 20 | 60,4 min | 94,3 | 1,4 min |

Streuung Forschung: immer 64,2 min. Streuung Wirtschaft: 56,1–64,8 min.

**Befund:**

- Forschung und Wirtschaft werden in jeder Stufe in 20 von 20 Partien über das
  Ziel gewonnen (100 %). Der Gegner kann den Ziel-Bot nicht aufhalten.
- Frei und Vorherrschaft enden in keiner Partie innerhalb von 120 Minuten. Das
  Ergebnis ist in beiden Zielen identisch, weil die Standard-KI kein Ziel
  verfolgt.
- Die Schwierigkeit ist messbar: Admiral greift früh an (erste Schlacht nach
  1,4–2,3 min statt etwa 30 min bei Rekrut) und liefert in Frei mehr Schlachten
  (211,2 statt 181,6). Die Siegquote ändert sich dadurch nicht.

**Grenzen der Messung:**

- Die KI erobert keine Planeten. In KI-gegen-KI-Partien ist ein
  Ausschaltungs-Sieg oder -Niederlage daher nicht möglich; der Gegner kann nur
  durch militärischen Druck stören.
- Der Ziel-Bot ist ein Messwerkzeug für die Zielregeln, keine Aussage über die
  Stärke der Standard-KI. Forschung und Wirtschaft sind dadurch sehr sicher
  gewinnbar. Das ist ein Balance-Hinweis für die nächste Runde, kein Fehler der
  Regel.
- Vorherrschaft mit 8 Systemen wird von der Standard-KI nicht erreicht, weil sie
  Verwaltung und Kolonieklasse nicht gezielt erforscht. Die Regel selbst ist
  unabhängig davon über den Codec- und Regeltest sowie die Sichtprüfung belegt.

## Tests

- Build `Editor-Rang1.log`: `Result: Succeeded` (UE 5.8, Win64 Development).
- Native CMake-Tests (`Campaign-FireControl-MSVC`, Release): `PaxAiMatrix`,
  `PaxCampaignTest`, `PaxAiOpeningTest` und `PaxCombatFeedbackTest` laufen mit
  Exit 0. `PaxExpandedResearchTest` hat einen Fehlschlag außerhalb dieses Rangs:
  `ResearchGoalAutomation` erwartet `ResearchGoalVersion==1`, aber
  `DoResearchGoal` setzt seit dem Format 18 für die Forschungs-Warteschlange den
  Wert 2. Die Datei wurde in Rang 1 nicht geändert.
- Neue Tests in `PaxTests/PaxCampaignRulesTests.cpp`:
  - `Pax.Campaign.Rules.CampaignGoal` (Ziel im Setup, Warnstufen 75 %/90 %,
    einmalige Ereignisse, Sieg/Niederlage über Ziel, Vorrang der Ausschaltung,
    Frei ohne Ziel und Warnung).
  - `Pax.Campaign.Rules.EconomyAndSupremacyGoal` (Wirtschaft 4000, Mehrheit
    aller Systeme, Ziel-Bot-Ziele ohne Offensive).
  - `Pax.Campaign.Rules.GoalCodec` (Format 19, Standardwerte behalten alte
    Version, Validierung).
  - `Pax.Campaign.UI.CampaignGoalRules` (New-Game-Hinweise und Faktoren,
    Vorauswahl ändert nur Prefs, Start kopiert ins Setup, Statusstreifen mit
    75-%- und 90-%-Farbe, Ereignisse, Abschluss-Overlay mit Ziel-Urteil,
    Streifen weicht dem Overlay, freie Partie blendet ihn aus).
- Angepasst: `Pax.Campaign.Session.AiProfiles`, `Pax.Campaign.Crew.CampaignGoal`
  (48 Technologien, Warnsuffixe der Überschrift), `Pax.Campaign.UI.PolishInteraction`.
- Gezielte Läufe: `Rang1-Rules` (3/3), `Rang1-UI` (4/4), `Rang1-GoalUI` (1/1),
  `Rang1-Audit-UI` (4/4 nach den Audit-Korrekturen).
- Volle Suite `Rang1-Full3/index.json`: **462 von 462 Tests erfolgreich**
  (vorher 458; +4 neue Tests).

## Sichtprüfung

Captures in `Rang1-Goal-Captures/` (Theme 0, Skript
`Development/Tools/ci/capture_presentation.ps1`, Erweiterung um
`-GoalWarning 1|2` und JSON-Nachweise):

| Datei | Ansicht | JSON-Nachweis |
| --- | --- | --- |
| `galaxy-warning75-research-1920x1080.png` | Galaxie, Forschungsziel 75 % | `goalStripVisible=true`, `goalWarningLevel=1`, „Partieziel · Forschung“ / „36/48 Technologien · Fast erreicht“ (Bernstein) |
| `galaxy-warning75-supremacy-1920x1080.png` | Galaxie, Vorherrschaft 75 % | `goalWarningLevel=1`, „Partieziel · Vorherrschaft“ / „13/17 Systeme · Fast erreicht“ (Bernstein) |
| `galaxy-warning90-research-960x540.png` | Galaxie kompakt, Forschungsziel 90 % | `goalWarningLevel=2`, „44/48 Technologien · Kurz vor dem Ziel“ (Koralle) |
| `newgame-goal-research-960x540.png` | Neues Spiel, Schwierigkeit und Partieziel | Schwierigkeitsstufen mit Faktoren-Hinweis, Partieziel-Knöpfe mit „Forschung“ gewählt, „Schließe 48 Technologien ab.“ und Regelhinweis |
| `outcome-goal-research-1920x1080.png` | Abschluss-Overlay, Ziel-Sieg | `outcomeReason=2` (Goal), „Sieg“, „Urteil: Sieg. Partieziel erreicht: Forschung (48/48 Technologien).“ |
| `outcome-goal-research-960x540.png` | Abschluss-Overlay kompakt | wie oben, `goalStripVisible=false` |
| `outcome-goal-economy-960x540.png` | Abschluss-Overlay, Wirtschaftsziel | `campaignGoal=3`, `outcomeReason=2` (Goal), „Urteil: Sieg. Partieziel erreicht: Wirtschaft (4000/4000 Ressourcen).“ |

- Alle sechs Läufe: `valid=true`, `captureGuard.valid=true`, keine schwarzen
  Bilder; das Skript prüfte zusätzlich `goalStripVisible`, `goalWarningLevel`,
  `goalTitle` und `outcomeReason`.
- Sichtprüfung mit Bildbetrachtung: Statusstreifen, Farben, Abstände und
  Abschluss-Overlay passen in 1920 × 1080 und 960 × 540; der Streifen
  überlappt weder Forschungstitel noch Karte.
- **Gefunden und behoben:** Im New-Game-Bildschirm bei 960 × 540 war der lange
  Regelhinweis unten abgeschnitten. Der Text lautet jetzt kürzer „Gilt fest für
  diese Partie. Warnung bei 75 % und 90 %, Sieg bei 100 %.“, ist vollständig
  sichtbar und die englische Übersetzung wurde angepasst. Die Neuaufnahme
  bestätigt es.
- Für die Captures musste das Skript um `-AllowOtherProjectProcesses` ergänzt
  werden: Es ignoriert nur Prozesse, deren Kommandozeile ausdrücklich eine
  andere `.uproject`-Datei nennt (hier ein paralleler UE-5.9-Lauf eines anderen
  Projekts). Ohne den Schalter bleibt der Guard unverändert streng.

## Audit und Nachbesserungen

Ein einzelner Audit-Durchlauf wurde nach den Änderungen ausgeführt. Umgesetzte
Punkte:

- Der Ziel-Bot liegt nicht mehr im normalen Spielpfad: eigenes, nicht
  gespeichertes Flag `bGoalMeasurementBot`, ein gemeinsamer Helfer
  `IsGoalMeasurementBot` statt zweier Kopien der Bedingung, und ein Test, dass
  ein normaler KI-Spieler nie als Ziel-Bot gilt.
- `UpdateCampaignGoalWarning` prüft kein festes Spieler-Reich 0 mehr, sondern
  das konfigurierte Spieler-Reich.
- Stärkere Tests: exakte Warnstufe 1 bei 3000/4000 Ressourcen, Admiral-Hinweis
  mit „75 s“, „Gleichstand“ und „zwei Kriegsschiffe mehr“, Format-19-Roundtrip
  nur mit Ziel bei Warnstufe 0 sowie Ablehnung von Warnstufe ohne Ziel und von
  Warnstufe 3.
- Zusätzliche Sichtprüfung: Abschluss-Overlay für das Wirtschaftsziel.
- Die Matrix wurde nach der Flag-Änderung erneut über alle 240 Partien
  gerechnet; die CSV ist mit dem ersten Lauf identisch.
- Offen (bewusst nicht umgesetzt): Die Zieltexte sind in mehreren UI-Dateien
  wiederholt; ein zentraler Textbesitzer in `PaxCampaignGoal` wäre ein
  sinnvoller nächster Aufräumschritt.

## Grenzen der Annahme

- Keine von einem Menschen gespielte Partie bis zum Partieziel; die Annahme
  stützt sich auf Regel- und UI-Tests, Fixtures für die Sichtprüfung und die
  KI-gegen-KI-Matrix.

## Geänderte Dateien (Auszug)

- Simulation: `PaxSim/FPaxCampaign.h`, `FPaxCampaign.cpp`,
  `FPaxCampaignAiBorder.cpp`, `FPaxCampaignEconomy.cpp`, `FPaxCampaignCodec.cpp`.
- Spiel/UI: `PaxGame/Public/PaxCampaignGoal.h`, `Private/PaxCampaignGoal.cpp`,
  `PaxAppShellWidget.h/.cpp`, `PaxCompactShell.cpp`, `PaxCampaignOutcomeOverlay.cpp`,
  `PaxCampaignBriefing.cpp`, `PaxCampaignSubsystem.h/.cpp`, `PaxCampaignSaves.cpp`,
  `PaxGameAudioSubsystem.cpp`, `PaxCombatFeedbackScreen.cpp`, `PaxEmpireScreen.cpp`,
  `PaxUiTheme.cpp`, `PaxPresentationCapture.cpp`.
- Tests: `PaxTests/PaxCampaignRulesTests.cpp` (neu),
  `PaxCampaignSessionTests.cpp`, `PaxCampaignPolishTests.cpp`.
- Werkzeuge: `Tools/cmake/PaxAiMatrix/AiMatrixHarness.cpp`,
  `Tools/cmake/PaxSimTest/CMakeLists.txt`, `Tools/ci/capture_presentation.ps1`,
  `Tools/ci/Get-PaxUnrealProcesses.ps1`.
