# Rang 3 (Rivale) – Ziel-KI, Diplomatie, Anzeige, Determinismus

Stand: 2026-12-21, geprüft mit Seed 1, 5 und 20 Seeds im Nativ-Harness `PaxAiMatrix` sowie den UE-Tests
(`Pax.Campaign.Rules.*`, `Pax.Campaign.UI.*`). Der Simulationskern ist `Development/Source/PaxSim`.

## Auftrag und Ergebnis

Die Rang-3-Ziel-KI des Rivalen ist umgesetzt, deterministisch und über 20 Seeds (240 Partien) gemessen.
Die Rang-4-Arbeit ist nicht Teil dieses Auftrags; `Frei` bleibt das verifizierte Verhalten.
Neu in dieser Runde: Die drei Schwierigkeitsstufen der Ziel-KI spielen messbar unterschiedlich stark.
Der Rivale verfolgt auf jeder Stufe das Partieziel, nutzt auf jeder Stufe Diplomatie (Angebote, Verträge,
Geschenke, Handelsgeschäfte) und bleibt in `Frei` vollständig passiv.

- **20-Seed-Matrix (12 Zeilen, 240 Partien, 260,8 s):** Jedes Ziel ist monoton getrennt (in der
  mittleren Siegzeit Rekrut > Offizier > Admiral, in Rivale-Siegen nicht fallend).
  - Vorherrschaft: 67,7 min (Rekrut, 8/20 Rivale-Siege) → 53,5 min (Offizier, 20/20) → 38,1 min (Admiral, 20/20).
    Auf Rekrut gewinnt der Mess-Bot 12 von 20 Partien; die Partie ist nicht mehr aussichtslos.
  - Forschung: 64,2 min (Rekrut, 0/20 Rivale-Siege) → 63,7 min (Offizier, 20/20) → 53,3 min (Admiral, 20/20).
  - Wirtschaft: 55,9 min (Rekrut, 16/20 Rivale-Siege) → 48,6 min (Offizier, 20/20) → 40,7 min (Admiral, 20/20).
- **`Frei`:** 60/60 Partien offen, 0 Diplomatie-Aktionen, Relation bleibt überall 20. Seed-1-Hashes der
  `Frei`-Zeilen: Rekrut `17539218777873508718`, Offizier `18221305336228374185`, Admiral
  `16938993397741434931`. Die `Frei`-Zeilen (Seeds 1–5, 15 Zeilen) hatten im 5-Seed-Lauf dieselben
  Hashes und Werte wie die Matrix vor der Stufenänderung.
- **Determinismus:** Seed 1 wurde aus der fertigen 20-Seed-CSV erneut gefahren (12 Zeilen, `stateHash`,
  `ticks`, `minutes`): 0 Abweichungen.
- **Tests:** `ctest -C Release` 17/17 grün (u. a. `PaxCampaignTest` 26 PASS / 0 FAIL, `PaxAiOpeningTest`,
  `PaxExpandedResearchTest` 13/13, `PaxRangeTacticsTest`, `PaxCampaignAbilityTest` 7/7). UE-Filter mit
  16 Tests (`Rang3-Core9`, Build `Rang3j`) 16/16 erfolgreich, 0 Fehler, 0 Warnungen. Neu sind drei
  Nativ-Tests (Investitionskadenz, Kolonie-Ziel, Stufen-Tempo) und der UE-Test
  `Pax.Campaign.Rules.RivalGoalDifficulty`; `Pax.Campaign.UI.RivalGoalPresentation` prüft die neuen
  Hinweistexte je Stufe auf Deutsch und die englischen Übersetzungen für Rekrut und Offizier.
- **Anzeige:** Die Hinweise im Neues-Spiel-Menü nennen Tempo, Geschenk-Kadenz und die Gebäude-Kadenz
  (nur bei Forschungs- oder Wirtschaftsziel; bei Vorherrschaft 60 s) und stimmen mit dem Code überein.

## Umfang und Abgrenzung

1. Dieselbe Matrix wie in der letzten Runde (12 Zeilen, 20 Seeds, 8 Systeme, 120 min Limit, Threads 16)
   mit dem Build-Shell-Default-Profil.
2. Geändert wurde nur die Ziel-KI des Rivalen in Ziel-Partien (`State.Setup.CampaignGoal != 0` und
   `EmpireId != State.PlayerEmpireId`): Forschungstempo, Wirtschaftstempo und Geschenk-Kadenz sind
   stufenabhängig. Die Investitionskadenz (900/600/450 Ticks) bleibt wie verifiziert. Die Systemwahl ist
   in `ChooseGoalColonyTarget` ausgelagert, ohne das Verhalten zu ändern.
3. Die Matrix ist die einzige Referenz für die Stufentrennung. Sie spielt beide Reiche als KI
   (Reich 0: Spieler, Reich 1: Rivale).

## Regeln und Daten

### Profil

`State.Setup.bExpandedCatalog`, `PhysicalWorldVersion=1`, `CombatFeedbackVersion=1`,
`ResearchPacingVersion=1`, `SalvageVersion=1`, `FreeTravelVersion=1`, `RangeTacticsVersion=1`,
`EscortVersion=1`, `CombatBalanceVersion=1`, `FreePortVersion=1`, `FogOfWarVersion=1`.
Neues Spiel: Schiff, 2 Systeme, 8 Systeme gesamt, 4 Startgebäude, 48 Technologien, Startgeld 1500,
Ziel-Ticks 7200 (120 min), Wahlkosten 1000, Koloniekosten 800, Flottenkapazität 2, Baukostenfaktor 5,
Startgebäude-Stufe 2.

### Ziel und Sieg

- **Vorherrschaft:** Mehrheit aller Systeme: `Systems/2 + 1` Systeme mit je eigenem bewohntem Planeten
  (bei 8 Systemen 5; `EvaluateGoalProgress`).
- **Forschung:** 48 Technologien abschließen; Warnung bei 75 % und 90 %.
- **Wirtschaft:** 4000 gespeicherte Ressourcen (Energie + Legierungen + Einfluss).
- Eine Ziel-Partie endet mit `Goal` sofort bei Erreichen des Ziels. `Frei` endet nur durch Eroberung des
  letzten Systems oder durch das Limit; die Messung wertet `Ongoing` nicht als Sieg.

### Diplomatie

- Start: alle Reiche im Krieg, Relation 20. Aktionen: Kontakt 8009, Handel 8010, Bündnis 8011,
  Föderation 8012, Kriegserklärung 8014, Handelsvertrag 8016 (erst ab Handelsvertrag), Geschenk 8021
  (Kosten 25 Einfluss, +12 Relation, Abklingzeit 240 Ticks), Annahme 8013.
- Schwellen: Kontakt 20, Handel 35, Bündnis 55, Föderation 75. Annahme bringt +8/+12/+15/+18,
  Ablehnung −4, Geschenk +12, Handelsgeschäft (8016) +2, Kriegserklärung −30.
- Angebote steigen nur um eine Stufe (Kontakt → Handel → Bündnis → Föderation). Ein Angebot an ein
  KI-Reich wird sofort nach den Schwellen beantwortet (annehmen oder ablehnen), ein Angebot an ein
  menschliches Reich bleibt 1200 Ticks offen. Die KI erklärt nie Krieg (8014). Die Ziel-KI sendet
  zusätzlich Geschenke und (ab Handelsvertrag) Ressourcen-Handelsgeschäfte.
- **Zählerkorrektur (2026-12-21):** Nimmt ein KI-Reich ein Angebot automatisch an, zählt der Vertrag jetzt
  für beide Partner (wie bei ausdrücklicher Annahme 8013). Vorher zählte er nur beim Anbieter; dadurch
  zeigte die Matrix für den Rivalen 0 Verträge, wenn der Spieler-Bot zuerst anbot, obwohl die Beziehung
  auf Stufe 4 stand. Die Korrektur ändert nur die Statistikzähler, nicht den Spielzustand
  (Seed-1-Hashes unverändert).

### Stufenmodell der Ziel-KI (neu)

Gilt nur für Partien mit aktivem Partieziel und nur für das Rivale-Reich. In `Frei` und für das
Spieler-Reich gelten 100 % Tempo und die Standard-Geschenk-Kadenz.

| Stufe | Forschungstempo | Wirtschaftstempo (Energie, Legierungen, Einfluss) | Geschenk-Kadenz | Gebäude-Kadenz (nur Forschungs-/Wirtschaftsziel) |
| --- | --- | --- | --- | --- |
| Rekrut | 80 % | 80 % | 1200 Ticks (120 s) | 900 Ticks (90 s) |
| Offizier | 100 % | 100 % | 600 Ticks (60 s) | 600 Ticks (60 s) |
| Admiral | 120 % | 120 % | 240 Ticks (24 s) | 450 Ticks (45 s) |

- **Forschungstempo:** skaliert die Basisforschungsrate in `GetBaseResearchRateFPPerMinute`
  (`FPaxCampaignResearch.cpp`) für `CampaignGoal != 0` und `EmpireId != PlayerEmpireId`;
  `AiGoalTempoPercentFor(0/1/2)` = 80/100/120. Spieler-Reich und `Frei` bleiben bei 100 %.
- **Wirtschaftstempo:** skaliert den Ertrag je Wirtschaftstakt in `AdvanceExpandedEconomy`
  (`FPaxCampaignEconomy.cpp`) für Energie, Legierungen und Einfluss (Credits).
- **Geschenk-Kadenz:** `AiGoalGiftIntervalFor(0/1/2)` = 1200/600/240 Ticks in `AdvanceAiDiplomacy`
  (`FPaxCampaignAbilities.cpp`). Da die erweiterte KI nur alle 50 Ticks entscheidet, prüft
  `IsAiDecisionTick(Tick, Interval)` das Fenster `Tick % Interval < 50`; sonst würde `Tick % 240 == 0`
  nur alle 1200 Ticks mit einem KI-Takt zusammentreffen. Der Wert 240 gleicht der bisherigen
  Geschenk-Abklingzeit.
- **Investitionskadenz (unverändert):** `AiGoalInvestmentIntervalFor(0/1/2)` = 900/600/450 Ticks, gilt
  nur für Forschungs- und Wirtschaftsziele. Für Vorherrschaft baut der Rivale diese Gebäude auf allen
  Stufen im Standardtakt alle 600 Ticks. Kein stufenabhängiger Ausbau der Ziel-Forschungslinie.

### Ziel-Investition und Kolonie-Ziel

- Die Kadenz ist der Zeitabstand zwischen zwei Ziel-Gebäudejobs: `State.Tick % Interval == 0` mit
  900/600/450 Ticks für Rekrut/Offizier/Admiral. Ziel-Gebäude sind Gebäude mit `labor`, `mine` oder
  `kraft` im Schlüssel (bevorzugte Familie zuerst, die andere als Ausweichoption). Andere Bauten warten
  nicht auf die Kadenz; die Werft `pb_werft_1` baut die KI zuerst, wenn keine Werft steht.
- Die Investitionskadenz ist ein Deckel auf die Errichtungsrate, kein Bonus. Im Kadenztest erhält der
  Rivale Technologie 1051 (Expertensysteme) direkt in den Forschungsstand; sie schaltet das
  Forschungszentrum `pb_labor_2` frei, damit ein Ziel-Gebäude ab Tick 0 verfügbar ist und der erste Job
  den Kadenz-Takt zeigt.
- Kolonie-Ziel: Die Arche ist ein Siedlerschiff (`IsGoalArkDesign`: HullId 1 oder Hull-Schlüssel
  `sh_kolonie`, `sh_org_samenkapsel`, `sh_kri_garten`). `ChooseGoalColonyTarget` verlangt eine Arche in
  einem eigenen System und wählt einen neutralen, kolonisierbaren Planeten außerhalb dieses Systems:
  zuerst in einem neuen (nicht eigenen) System, dann in einem anderen eigenen System. Gibt die Regel 0
  zurück, greift die normale Kolonisationsprüfung (`CanColonize`), die auch den Zweitplaneten im eigenen
  System erlaubt.

### Anzeige-Daten

- Karte, Zielzeile, Diplomatiekarte und Ergebnistafel lesen nur Zustand: `State.CampaignGoal`,
  `State.GoalValue`, `State.CampaignGoalReachedTick`, `State.AiGoalCurrent(Gebäude)`,
  `State.Relation(…).Value/Level/Pending…`.
- Die Anzeige berechnet keine Ziel- oder Diplomatiewerte selbst. `RivalGoalPresentation` prüft die
  Hinweistexte je Stufe auf Deutsch und die englischen Übersetzungen für Rekrut und Offizier.

## Messung

### Reproduktion

```
cd Resume-20261216
cmake --build Campaign-FireControl-MSVC --config Release --target PaxAiMatrix
./Campaign-FireControl-MSVC/Release/PaxAiMatrix.exe --seeds 20 --minutes 120 \
  --out "D:/PaxAeterna-Work/Resume-20261216/Development/Docs/quality/balance/rank3-ai-matrix"
```

Gleiche Parameter wie die Vormessung: Seeds 1..20, 8 Systeme, 120 min, 16 Threads; Laufzeit 260,8 s
(failed=no, 240 Zeilen). Einzelzelle: `--cell <diff> <goal>`; Trace: `--trace <seed> <diff> <goal>`.
Die CSV hat dieselben Spalten wie zuvor; neu sind Trace-Felder `pRate/rRate/rBld`. Ergebnisdateien:
`Development/Docs/quality/balance/rank3-ai-matrix/ai-matrix.{csv,json}`.

### 20-Seed-Matrix (240 Partien)

Bedeutung: `wins` = Spieler-Siege, `losses` = Rivale-Siege, `mean` = mittlere Partiezeit in Minuten
(Zeit bis zum Zielerfolg des Siegers), `min/max` = Spannweite über die 20 Seeds, `pSys/rSys` = mittlere
Systeme am Ende, `rDip` = mittlere Diplomatie-Aktionen des Rivalen, `rTrty` = Partien mit mindestens
einem Vertrag des Rivalen, `rel` = mittlerer Beziehungswert am Ende.

| Stufe | Ziel | Sieger (Spieler/Rivale) | Rivale-Ziel erreicht | mean | median | min | max | pSys | rSys | rDip | rTrty | rel |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Rekrut | Frei | 0/0, 20 offen | 0/20 | 120,0 | – | – | – | 2,4 | 2,4 | 0,0 | 0/20 | 20 |
| Rekrut | Vorherrschaft | 12/8 | 8/20 | 67,7 | 67,7 | 66,7 | 68,3 | 4,6 | 4,4 | 35,6 | 20/20 | 100 |
| Rekrut | Forschung | 20/0 | 0/20 | 64,2 | 64,2 | 64,2 | 64,2 | 1,0 | 4,0 | 12,4 | 20/20 | 100 |
| Rekrut | Wirtschaft | 4/16 | 16/20 | 55,9 | 56,0 | 54,0 | 57,7 | 1,0 | 2,0 | 8,0 | 20/20 | 100 |
| Offizier | Frei | 0/0, 20 offen | 0/20 | 120,0 | – | – | – | 2,5 | 2,4 | 0,0 | 0/20 | 20 |
| Offizier | Vorherrschaft | 0/20 | 20/20 | 53,5 | 57,2 | 46,3 | 57,7 | 3,6 | 5,0 | 33,8 | 20/20 | 100 |
| Offizier | Forschung | 0/20 | 20/20 | 63,7 | 63,7 | 63,7 | 63,7 | 1,0 | 4,0 | 12,8 | 20/20 | 100 |
| Offizier | Wirtschaft | 0/20 | 20/20 | 48,6 | 52,0 | 43,6 | 52,0 | 1,0 | 3,2 | 10,8 | 20/20 | 100 |
| Admiral | Frei | 0/0, 20 offen | 0/20 | 120,0 | – | – | – | 2,5 | 2,0 | 0,0 | 0/20 | 20 |
| Admiral | Vorherrschaft | 0/20 | 20/20 | 38,1 | 40,1 | 35,2 | 40,2 | 3,0 | 5,0 | 22,2 | 20/20 | 100 |
| Admiral | Forschung | 0/20 | 20/20 | 53,3 | 53,3 | 53,3 | 53,3 | 1,0 | 4,0 | 12,8 | 20/20 | 100 |
| Admiral | Wirtschaft | 0/20 | 20/20 | 40,7 | 43,5 | 36,4 | 43,5 | 1,0 | 3,2 | 10,8 | 20/20 | 100 |

Alle 60 `Frei`-Partien sind offen (20 je Stufe), mit 0 Diplomatie-Aktionen des Rivalen und
Beziehungswert 20. In allen 180 Ziel-Partien nutzt der Rivale Diplomatie (jede Partie: mindestens ein
Angebot/Geschenk und mindestens ein Vertrag; 0 offene Angebote, da beide Reiche KI sind). Zielstand des
Rivalen am Ende: Vorherrschaft 4,4/5 im Mittel auf Rekrut, sonst 5/5; Forschung 42/48 auf Rekrut, sonst
48/48; Wirtschaft 16/20 auf Rekrut erreicht (Mittel 3981/4000), 20/20 auf Offizier und Admiral.

### Stufentrennung (20 Seeds)

| Ziel | Kennzahl | Rekrut | Offizier | Admiral | monoton? |
| --- | --- | --- | --- | --- | --- |
| Vorherrschaft | mittlere Siegzeit (min) | 67,7 | 53,5 | 38,1 | ja, fallend |
| Vorherrschaft | Rivale-Siege | 8/20 | 20/20 | 20/20 | ja, steigend |
| Vorherrschaft | Spieler-Siege | 12/20 | 0/20 | 0/20 | ja, fallend |
| Forschung | mittlere Siegzeit (min) | 64,2 | 63,7 | 53,3 | ja, fallend |
| Forschung | Rivale-Siege | 0/20 | 20/20 | 20/20 | ja, steigend |
| Forschung | Rivale-Technologien am Ende | 42 | 48 | 48 | ja, steigend |
| Wirtschaft | mittlere Siegzeit (min) | 55,9 | 48,6 | 40,7 | ja, fallend |
| Wirtschaft | Rivale-Siege | 16/20 | 20/20 | 20/20 | ja, steigend |
| Wirtschaft | Rivale-Systeme am Ende | 2,0 | 3,2 | 3,2 | ja, steigend |

Warum das so ist:

- Das Forschungstempo trennt direkt: Rekrut braucht für die Ziel-Forschungslinie 25 % länger
  (80 % Rate), Admiral 16,7 % kürzer (120 %). Bei 48 Technologien sind das die 64,2 / 63,7 / 53,3 min.
  Auf Rekrut erforscht der Rivale nur 42 Technologien und verliert gegen den Mess-Bot (48 Technologien).
- Das Wirtschaftstempo wirkt auf Energie, Legierungen und Einfluss, also auf Kolonien, Gebäude und
  Zielpunkte (55,9 / 48,6 / 40,7 min).
- Vorherrschaft hängt an Kolonien und Systemen: Rekrut verliert 4,6 : 4,4 Systeme, Offizier gewinnt
  5,0 : 3,6, Admiral 5,0 : 3,0. Die Trennung kommt hier aus dem Wirtschafts- und Forschungstempo; die
  Investitionskadenz 900/600/450 gilt für Vorherrschaft nicht (Standardtakt 600 Ticks).
- Die Geschenk-Kadenz (120 / 60 / 24 s) und die Angebote bleiben auf allen Stufen aktiv; die
  Diplomatie-Häufigkeit sinkt mit der Stufe nicht, weil höhere Stufen früher Verträge abschließen und
  danach weniger Geschenke brauchen (Rekrut 2,0 / Offizier 3,0 / Admiral 5,0 Geschenke im Mittel bei
  Vorherrschaft; Forschung und Wirtschaft 5,0 / 6,0 / 6,0).

## Befunde

### 1. Ziel-KI (Rivale)

- `AdvanceExpandedAI` arbeitet alle 50 Ticks. Für ein Reich mit Partieziel laufen je Takt:
  Diplomatie (`AdvanceAiDiplomacy`), Ziel-Forschung (`AimAiGoalResearch`), Kolonien und Arche
  (`ChooseGoalColonyTarget`), Werft falls nötig, Ziel-Gebäude im Kadenzraster, danach Flotte/Verteidigung.
- **Vorherrschaft:** Ziel ist die Mehrheit aller Systeme mit eigenem bewohntem Planeten. Die Arche sucht
  zuerst ein neues System; die KI baut eigene Archen, solange Verwaltungskapazität und ein neutraler
  Planet vorhanden sind. Gebäude (Labor, Mine, Kraftwerk) baut sie im Standardtakt alle 600 Ticks; die
  Kadenz 900/600/450 gilt für Vorherrschaft nicht.
- **Forschung:** Ziel sind 48 Technologien; die Ziel-Forschung folgt dem Forschungszielpfad
  (`AimAiGoalResearch`). Gebäude: Labore zuerst, Wirtschaftsgebäude als Ausweichoption. Die Kadenz
  900/600/450 begrenzt nur die Ziel-Gebäudejobs.
- **Wirtschaft:** Ziel sind 4000 gespeicherte Ressourcen; die KI baut bevorzugt Industriegebäude
  (Mine/Kraftwerk), Labore als Ausweichoption, und nutzt den Handel ab Handelsvertrag. Ab 3000 von 4000
  Punkten hortet sie (keine weiteren Ausgaben). Die Kadenz gilt nur für diese Ziel-Gebäude.
- Kolonie-Ziel (Arche): neues System vor Zweitplanet im eigenen System; das ist die geprüfte Systemwahl.

### 2. Diplomatie

- Der Rivale nutzt auf allen Stufen Diplomatie: in allen 180 Ziel-Partien entsteht ein Vertrag
  (20/20 in jeder Zeile), der Beziehungswert steht am Ende auf 100. 1870 Handelsgeschäfte über alle
  Ziel-Partien (maximal 36 in einer Partie).
- Der Rivale erklärt nie Krieg. Auf Rekrut Vorherrschaft bietet der Spieler-Bot zuerst an (der Rivale
  nimmt automatisch an und zählt den Vertrag jetzt mit); auf Offizier und Admiral bietet der Rivale in
  durchschnittlich 3,0–3,6 Fällen selbst an.
- In `Frei` gibt es 0 Aktionen und 0 Verträge in 60/60 Partien.

### 3. Determinismus

- Seed 1, 12 Zeilen: `stateHash`, `ticks`, `minutes` stimmen mit einem erneuten 1-Seed-Lauf überein
  (0 Abweichungen).
- Die `Frei`-Zeilen (Seeds 1–5, 15 Zeilen) hatten im 5-Seed-Lauf dieselben Hashes und Werte wie die
  Matrix vor der Stufenänderung (Seed-1-Hashes siehe oben).
- Die Stufenänderung ist vollständig im Zustand: Tempo und Kadenz werden aus `State.Setup.CampaignGoal`,
  `State.Setup.AiDifficulty` (über `GetAiDifficultyFor`) und `State.Tick` abgeleitet; es gibt kein neues
  serielles Feld.

## Schwierigkeit (Ziel-Partien)

Die Stufenwerte und die 20-Seed-Messung stehen oben unter „Stufenmodell der Ziel-KI“ und „Messung“.
Kurzfassung für den Spieler:

- **Rekrut:** 80 % Forschungs- und Wirtschaftstempo, Geschenk höchstens alle 120 s; bei Forschungs- oder
  Wirtschaftsziel Gebäude nur alle 90 s (bei Vorherrschaft alle 60 s). Der Mess-Bot gewinnt 12/20 Partien
  bei Vorherrschaft, 20/20 bei Forschung, 4/20 bei Wirtschaft.
- **Offizier:** 100 % Tempo, Geschenk alle 60 s, Gebäude alle 60 s. Der Mess-Bot verliert alle drei Ziele
  (Vorherrschaft 53,5, Forschung 63,7, Wirtschaft 48,6 min).
- **Admiral:** 120 % Tempo, Geschenk alle 24 s; bei Forschungs- oder Wirtschaftsziel Gebäude alle 45 s
  (bei Vorherrschaft alle 60 s). Der Mess-Bot verliert alle drei Ziele deutlich (Vorherrschaft 38,1,
  Forschung 53,3, Wirtschaft 40,7 min).

Die Partiezeit bis zum Zielerfolg des Siegers ist die Tickzahl, bei der die Partie endet
(`CampaignOutcome`). Gegen den Mess-Bot ist Rekrut keine aussichtslose Partie mehr: 12/20 Spieler-Siege
bei Vorherrschaft, 20/20 bei Forschung, 4/20 bei Wirtschaft. Gegen einen menschlichen Spieler sind die
Zahlen ein Richtwert, weil der Mess-Bot nicht diplomatisch spielt und nur die Ziel-KI des Rivalen bewertet.

Die Hinweise im Neues-Spiel-Menü und der Kadenztext entsprechen dem Code:

- `RivalGoalPresentation` prüft für jede Stufe den deutschen Text (Gebäude-Kadenz mit Geltung nur für
  Forschungs-/Wirtschaftsziel und 60 s bei Vorherrschaft, Tempo, Geschenk-Kadenz); für Englisch prüft er
  die Rekrut-Übersetzung (`20 % slower`, `only for a research or economy goal every 90 s (for supremacy
  every 60 s)`) und die Offizier-Übersetzung (`research and economy buildings every 60 s`).
- `LayoutMatrix` und `CompactMenuContract` bestehen mit den längeren Hinweistexten.

## Anzeige

- **Diplomatiekarte:** In der Matrix mit beiden Reichen als KI entstehen keine offenen Angebote
  (`pendingOffer` 0). Die Karte zeigt Beziehung, Stufe, offene Angebote (Annehmen/Ablehnen) und die
  sichtbare Aktion. Dieses Verhalten hängt nicht von der Stufe ab; die Karte bleibt unverändert.
- **Hinweise (Neues Spiel):** Jede Stufe nennt in einem Hinweistext Tempo (20 % langsamer / normal /
  20 % schneller), Geschenk-Kadenz (120/60/24 s) und Gebäude-Kadenz (90/60/45 s; ausdrücklich nur bei
  Forschungs- oder Wirtschaftsziel, bei Vorherrschaft 60 s). Die Texte stehen auf Deutsch und Englisch
  in `PaxAppShellWidget.cpp` und `PaxUiTheme.cpp`.
- **Zielzeile:** `Ziel: … 42/48` (Forschung), `3981/4000` (Wirtschaft), `4/5` (Vorherrschaft) mit
  Fortschritt (Forschung: Warnung bei 75 % und 90 %).
- **Ergebnistafel:** `Sieg`/`Niederlage` mit Grund `Goal` und der Tickzahl; bei `Frei` weiter `offen`.

### Geprüfte Anzeige-Pfade

| Pfad | Was geprüft wurde | Ergebnis |
| --- | --- | --- |
| `Pax.Campaign.UI.DiplomacyCard` | Karte rendert Relation, Stufe, offenes Angebot, Übersetzung | ok |
| `Pax.Campaign.UI.RivalGoalPresentation` | Hinweistext je Stufe, DE komplett; EN für Rekrut und Offizier | ok |
| `Pax.Campaign.UI.LayoutMatrix` | Alle Layouts mit den Ziel-/Hinweistexten | ok |
| `Pax.Campaign.UI.CompactMenuContract` | Kompaktes Menü mit Hinweistexten | ok |
| `Pax.Campaign.UI.CampaignGoalRules` | Regelanzeige Ziel | ok |
| `Pax.Campaign.UI.CampaignOutcome` | Sieg/Niederlage/offen | ok |
| `Pax.Campaign.UI.PolishInteraction` | Schwierigkeitswahl und Hinweistext im Setup | ok |

## Tests

### Nativ

`ctest -C Release` im Build-Ordner `Campaign-FireControl-MSVC`: 17/17 grün. Einzelne Gruppen:

- `PaxCampaignTest`: 26 PASS / 0 FAIL. Neu in dieser Runde:
  12. `RivalGoalCadence`: Forschungsziel, Rivale erhält Technologie 1051 (Expertensysteme, schaltet das
      Forschungszentrum `pb_labor_2` frei); der erste Ziel-Gebäudejob (Schlüssel mit `labor`/`mine`/`kraft`)
      startet exakt bei Tick 900 / 600 / 450 (Rekrut / Offizier / Admiral).
  13. `RivalGoalColonyTarget`: Seed 7, Vorherrschaft, Offizier. Arche (Schiff 4) in System 8; eigener
      Zweitplanet 83 ist sofort kolonisierbar; Fremdsystem-Ziel Planet 13 (System 1). `ChooseGoalColonyTarget`
      wählt Planet 13, nicht Planet 83. Fallback (neutrale Planeten außerhalb System 8 gesperrt): die Regel
      liefert 0, die KI kolonisiert Planet 83. Live: `AdvanceTicks(50)` → Arche in Transit
      (`TransitTicks > 0`, `DestinationSystemId` = System 1), Planet 83 bleibt neutral.
  14. `RivalGoalTempo`: Basisforschungsrate des Rivalen 3200 / 4000 / 4800 je Stufe; Frei-Reich 4000 in
      allen Stufen, Rate des Spieler-Reichs unabhängig von der Stufe. Einkommen (Energie + Legierungen +
      Einfluss) nach 600 Ticks: Rivale 23 / 29 / 33, Spieler 31 / 31 / 31; geprüft sind 75–85 % bzw.
      110–125 % der Offizier-Werte.
- `PaxExpandedResearchTest` (13/13): veraltete Erwartungen an das Kampfgleichgewicht und die
  Forschungs-Warteschlange angepasst — `BalancedBomber->Damage` 34 und `BalancedFighter->Damage` 18
  (45 %-Skalierung des Kampfgleichgewichts auf `FPaxCombatBalance`-Werte 76 bzw. 40),
  `ResearchGoalVersion` 2 und Format `ResearchQueueFormatVersion` (statt 1 / `ResearchGoalFormatVersion`).
- `PaxRangeTacticsTest`: `WaypointAndHoldObeyTheirPositions` an das verifizierte Halten-Verhalten
  angepasst — der manuelle Wegpunkt (X, 900) wird zuerst exakt erreicht; danach setzt „Halten“ bei einem
  Ziel außer Reichweite einen Feuerpunkt bei 90 % der Reichweite (UE-Test
  `Pax.Campaign.Combat.HoldReacquiresFirePoint`), hält ihn bei Reichweite und sucht einen neuen, wenn das
  Ziel die Reichweite verlässt.
- `PaxCampaignAbilityTest` (7/7): `HumanDiplomacy` an die Regel „Angebote nur stufenweise“ angepasst
  (8011 auf Krieg wird abgelehnt; 8009 → 8010 → 8011 mit jeweiliger Annahme 8013, danach 8014).
- `PaxAiOpeningTest` (Exit 0), `PaxCombatConsumerTest` 19/19, `PaxCombatFeedbackTest` 19/19 sowie
  `PaxSimTest`, `PaxMapPresentationTest`, `PaxJumpPreviewTest`, `PaxFleetRouteTest`, `PaxFreeTravelTest`,
  `PaxResearchConsumerTest`, `PaxResearchReachabilityTest`, `PaxRaceBasisTest`, `PaxPhysicalWorldTest`,
  `PaxSalvageTest`: grün.

### UE (`Run-Test-Direct.ps1`, Build `Rang3j`)

Filter `Rang3-Core9` (16 Tests, 16/16 erfolgreich, 0 Fehler, 0 Warnungen):

- `Pax.Campaign.Rules.CampaignGoal`
- `Pax.Campaign.Rules.Diplomacy`
- `Pax.Campaign.Rules.DiplomacyCodec`
- `Pax.Campaign.Rules.EconomyAndSupremacyGoal`
- `Pax.Campaign.Rules.RivalAiDiplomacy`: Forschung, Rekrut (80 % Tempo, Geschenk-Intervall 1200); der
  Rivale bietet Kontakt und danach Handel innerhalb von 9000 Ticks an, Geschenke heben die Beziehung,
  0 Kriegserklärungen.
- `Pax.Campaign.Rules.RivalGoalDifficulty` (neu: Hilfswerte, Kadenz, Tempo/Einkommen, Kolonie-Ziel mit
  Fallback und Live-Navigation wie im Nativtest)
- `Pax.Campaign.Rules.RivalGoalPlay`
- `Pax.Campaign.Session.AiProfiles`
- `Pax.Campaign.Crew.CampaignGoal`
- `Pax.Campaign.UI.CampaignGoalRules`
- `Pax.Campaign.UI.CampaignOutcome`
- `Pax.Campaign.UI.CompactMenuContract`
- `Pax.Campaign.UI.DiplomacyCard`
- `Pax.Campaign.UI.LayoutMatrix`
- `Pax.Campaign.UI.PolishInteraction`
- `Pax.Campaign.UI.RivalGoalPresentation`

### Matrix

- 20 Seeds, 12 Zeilen, 240 Partien, 260,8 s, `failed=no`, 0 Abweichungen beim Seed-1-Wiederholungslauf.
- Alle Ziel-Zeilen: Rivale nutzt Diplomatie (jede Partie); `Frei`: 60/60 offen, 0 Aktionen.

## Sichtprüfung

- UE-Editor ist auf dieser Maschine nicht startbar (Hardware/Rechte); die UI wird über die
  Automatisierungstests (`Pax.Campaign.UI.*`) und Karten-Renderpfade geprüft.
- Die Hinweistexte wurden per Test auf Deutsch (alle Stufen) und Englisch (Rekrut, Offizier) geprüft,
  nicht per Screenshot. Bitte im Neues-Spiel-Menü stichprobenartig ansehen (ein Hinweistext je Stufe).

## Grenzen und offene Punkte

- Die Matrix spielt beide Reiche als KI (Mess-Bot). Menschliche Spieler verhalten sich anders; die
  Stufentrennung ist relativ zueinander und über 20 Seeds belegt, nicht als absolute Gewinnquote gegen
  Menschen.
- Vorherrschaft auf Offizier und Admiral gewinnt gegen den Mess-Bot 20/20; die Trennung liegt dort in der
  Siegzeit (53,5 → 38,1 min), nicht in der Gewinnquote. Gegen einen Menschen ist die Gewinnquote auf
  Offizier/Admiral offen.
- Das Forschungstempo wirkt auch auf die Ziel-Forschungslinie; die Diplomatie-Häufigkeit sinkt auf höheren
  Stufen nicht, weil frühere Verträge weniger Geschenke nötig machen. Die Geschenk-Kadenz ist ein kleiner
  Zusatzhebel, die Haupttrennung läuft über das Tempo.
- Sichtprüfung im laufenden Spiel (Maus/Tastatur im Editor) steht aus; die Tests decken Regeln, Karte,
  Hinweise und Layouts ab.

## Audit und Nachbesserungen (2026-12-21, nach der Umsetzung)

Nach der Umsetzung lief ein unabhängiger Audit. Er maß Code, Tests, Matrix und Bericht nach
(`PaxCampaignTest` 26/26, `PaxAiOpeningTest` Exit 0, `Rang3-Core8` 11/11, Seed-1-Wiederholung 12/12,
`Frei` 60/60 offen und 0 Aktionen, alle 180 Ziel-Partien mit Diplomatie). Die Kernforderung war erfüllt;
die folgenden Punkte wurden nachgebessert und erneut geprüft:

1. **Hinweistexte (Vorherrschaft):** Die Texte sagten „Bei aktivem Partieziel: … Gebäude nur alle 90 s“,
   obwohl die Kadenz 900/600/450 nur für Forschungs- und Wirtschaftsziel gilt und Vorherrschaft auf allen
   Stufen alle 60 s baut. Behoben in `PaxAppShellWidget.cpp` und `PaxUiTheme.cpp` (DE/EN): Die
   Gebäude-Kadenz ist jetzt ausdrücklich an Forschungs- oder Wirtschaftsziel gebunden und nennt 60 s bei
   Vorherrschaft. `RivalGoalPresentation` prüft die neue Formulierung (DE alle Stufen, EN Rekrut und
   Offizier); UE-Build `Rang3j`, `Rang3-Core9` 16/16 grün.
2. **Falsche Berichtsfakten:** Seed-1-`Frei`-Hashes, Diplomatie-Schwellen und -Deltas (20/35/55/75;
   +8/+12/+15/+18), Vorherrschaftsziel (`Systems/2 + 1` Systeme mit bewohntem Planeten),
   Wirtschaftsziel (4000 gespeicherte Ressourcen), „alle Ziel-Zeilen 100 % Zielstand“ (Rekrut-Wirtschaft
   16/20, Mittel 3981/4000), Feldname `State.Setup.AiDifficulty`, Wirkung der Kadenz bei Vorherrschaft
   (gilt dort nicht) und EN-Prüfumfang sind korrigiert.
3. **Doc-Kommentar `ChooseGoalColonyTarget`:** versprach fälschlich „Zweitplanet im eigenen System nur,
   wenn kein neues System erreichbar“; jetzt beschreibt er das tatsächliche Verhalten (neues System,
   dann anderes eigenes System, sonst 0 und Fallback auf `CanColonize`).
4. **„Alle bestehenden Tests grün“ belegt:** Alle nativen Test-Exes wurden gebaut und per `ctest` gefahren.
   Dabei fielen vier veraltete Nativtests auf, die noch Erwartungen vor früheren, bereits verifizierten
   Änderungen enthielten: `PaxExpandedResearchTest` (Kampfgleichgewichts-Skalierung 45 %,
   Forschungs-Warteschlange Version 2), `PaxRangeTacticsTest` (Halten sucht einen neuen Feuerpunkt, wenn
   das Ziel außer Reichweite ist), `PaxCampaignAbilityTest` (Angebote nur stufenweise). Sie wurden an das
   aktuelle Verhalten angepasst (nicht abgeschwächt); danach ist `ctest` 17/17 grün. Zusätzlich laufen
   die UE-Tests `Diplomacy`, `DiplomacyCodec`, `AiProfiles`, `Crew.CampaignGoal` und `PolishInteraction`
   grün (zusammen mit den 11 bisherigen: 16/16).
5. **Nicht geändert:** Die Schlüssel-Prädikate für Arche und Ziel-Gebäude stehen weiter in Simulation und
   Tests getrennt (Projektkonvention Nativ- und UE-Port); `--cell` und die Trace-Felder `pRate/rRate/rBld`
   bleiben als Diagnosehilfen. Der Bericht wurde gestrafft (Stufenwerte nur einmal in der Tabelle, die
   Schwierigkeitsprüfpunkte verweisen darauf).
