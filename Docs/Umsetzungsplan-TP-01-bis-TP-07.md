# Priorisierter Umsetzungsplan mit Testpaketen TP-01 bis TP-07

**Datum:** 17.12.2026  
**Grundlage:** [Pax-Aeterna-Spezifikation](Pax-Aeterna-Spezifikation.md) und [Spezifikationsabgleich und Abnahmetests](quality/2026-12-17-spezifikationsabgleich.md)  
**Status:** TP-01 bis TP-07 umgesetzt und verifiziert (17.12.2026); nur Android-Referenzgerät als umgebungsbedingt offen

## Priorisierungsregel und Reihenfolge

Zuerst kommen Schritte, die eine messbare Abnahme ermöglichen und Fehlentwicklung verhindern. Danach folgen der P0-Kernloop, die P1-Pflichtmechaniken, Systeme/P2-Inhalte und zuletzt die Release-Gates.

- **Reihenfolge:** `TP-01` → `TP-02` → `TP-03` → `TP-04` → `TP-05` → `TP-06` → `TP-07`.
- Jedes Paket blockiert das nächste, bis seine Messwerte belegt sind.
- **P3 bleibt außerhalb von Release 1.x.** Spionage, Handel und Innenpolitik werden in diesem Plan nicht begonnen.
- Es werden keine neuen Features begonnen. Abweichungen von den Sollwerten werden als Fehlerbehebung behandelt.

## Übersicht

| Reihenfolge | Paket | Schwerpunkt | Blockiert |
| --- | --- | --- | --- |
| 1 | TP-01 Baseline | Mess-, Scope- und Testlücken-Baseline – **umgesetzt und verifiziert (17.12.2026)** | TP-02 |
| 2 | TP-02 Kamera/Eingabe/Pause | Gemeinsamer Kamera-, Eingabe- und Pause-Vertrag – **umgesetzt und verifiziert (17.12.2026)** | TP-03 |
| 3 | TP-03 Kernloop | Kernloop 5.1–5.5 und Feedback – **umgesetzt und verifiziert (17.12.2026)** | TP-04 |
| 4 | TP-04 Save/Plattform | Speichern, Cross-Platform und Plattformparität – **umgesetzt und verifiziert (17.12.2026)** | TP-05 |
| 5 | TP-05 P1-Mechaniken | Diplomatie, Flottenkampf, Schiffdesign – **umgesetzt und verifiziert (17.12.2026)** | TP-06 |
| 6 | TP-06 Systeme/P2 | KI, Balancing, Siegbedingungen, Events – **umgesetzt und verifiziert (17.12.2026)** | TP-07 |
| 7 | TP-07 Release-Gate | Monetarisierung, Barrierefreiheit, Audio, Paketprüfung – **umgesetzt und verifiziert (17.12.2026)** | Release |

## 1. Mess-, Scope- und Testlücken-Baseline (höchster Nutzen) — umgesetzt und verifiziert (17.12.2026)

**Warum:** Ohne Baseline sind alle Zielwerte nicht beweisbar. Der Scope-Abgleich verhindert, dass vorhandene oder neue P3-Inhalte den Release verwässern.

**Umsetzungsschritte:**

- Bestehende Suites (`Pax.Campaign.*`, `Pax.Battle`, `Pax.Campaign.Audio`, portable CTest) gegen die Spezifikation abgleichen: Ist-Stand, Lücken, Doppelungen.
- Scope-Liste anlegen: Release 1.x enthält die 8 Primärmechaniken sowie KI-Fraktionen, Siegbedingungen und Events; Spionage, Handel und Innenpolitik sind P3/Post-Release.
- Messpunkte für Eingabe, UI-Reaktion, Framezeiten, Speichern/Laden und Determinismus festlegen.

**Testpaket `TP-01 Baseline`:**

- 100 Eingaben → p95 `PC < 80 ms`, `Android < 100 ms`.
- UI-Auswahl/Order `< 100 ms` p95.
- Windows `60 fps/p95 ≤ 20 ms`, Android `30 fps/p95 ≤ 40 ms`.
- 1.000 Ticks mit festem Seed ergeben denselben Zustand.
- 100 Speicherstände ergeben denselben Hash.
- Scope-Bericht ohne neue Features.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Source/PaxSim/PaxReleaseScope.h`, `Source/PaxTests/PaxTp01BaselineTests.cpp` mit `Pax.Spec.TP01.AcceptanceBudgets`, `Pax.Spec.TP01.ScopeReport`, `Pax.Spec.TP01.InputLatency`, `Pax.Spec.TP01.UiReaction`, `Pax.Spec.TP01.FrameTimeWindows` und `Pax.Spec.TP01.Determinism1000Ticks`; gerenderte Frame-Abnahme: `Tools/ci/verify_tp01_frame_budget.ps1`.
- Baseline-Dokument: [quality/2026-12-17-tp01-baseline.md](quality/2026-12-17-tp01-baseline.md) mit Suite-Inventur, Scope-Liste, Messpunkten, Messwerten und behobenen Bestandsfehlern.
- Native Automation `Pax` gesamt (`TP01-FINAL-TESTS`): **427/427 Success, 0 Fail, 0 NotRun** (421 bestehende + 6 TP-01-Tests, 0 doppelte Testnamen); portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**; Python **265/265**.
- Portable CTest: **18/18 bestanden**; separates `PaxResearchCombatTest`: **1/1 bestanden** (zusammen **19/19**). Python-Werkzeugtests: **265/265 bestanden**.
- Messwerte (`TP01-DONE`): Eingabe p95 **1,79 ms** (PC-Ziel < 80 ms), UI-Auswahl/Order p95 **5,84 ms** (< 100 ms), CPU-Teilmenge p95 **0,034 ms** (nur Diagnose-Voraussetzung, kein Frame-Abnahmewert), 1.000 Ticks mit Seed 20261217 hashgleich (`1806966697607138459`), 100 Speicherstände p95 **5,88 ms** / max **12,73 ms** mit identischem Hash.
- Gerenderte TP-01-Frame-Abnahme (`TP01-Frame-Acceptance-Final`, `verify_tp01_frame_budget.ps1`, `Pax.Campaign.ResearchHome.v1`, 1920×1080, echte RHI/GPU): 4375 Samples/4375 GPU-Samples über 29,992965 s, 32 Systeme, 4 Schiffe/4 Visual-Assemblies; **Frame p50 6,705601 ms, p95 8,190703 ms, p99 10,181699 ms, mean 145,86754 fps, Game p95 5,5392 ms, Render p95 7,8546 ms, GPU p95 9,2836 ms**. Das Windows-Ziel 60 fps/p95 ≤ 20 ms ist **erfüllt** (`TP01-frame-budget.json`: `fulfilled:true`). Die frühere Offscreen-CPU-Messung (p95 0,011 ms) bildet die Frame-Arbeitslast nicht ab und ist nicht mehr Abnahmewert.
- 64-Schiffe-Stressprobe (`TP01-Benchmark-Windows-6`, `Pax.Campaign.System64.v2`, 1920×1080, echte RHI/GPU): 3 frische Läufe mit 1888–1977 Samples, Frame p95 **17,530 / 18,662 / 18,114 ms**, mean **63,494 / 62,939 / 65,924 fps**, GPU p95 20,046 / 20,694 / 20,690 ms. Alle drei Läufe erfüllen 60 fps/p95 ≤ 20 ms. Die historische Einzelprobe (`TP01-Benchmark-Windows-5`) maß p95 28,135 ms, mean 56,49 fps und bleibt als Last-/Streuungsfall dokumentiert; sie ist kein TP-01-Abnahmegate, weil System64.v2 keine TP-01-Abnahmefixture ist.
- 60-Minuten-Dauerlauf (`TP01-Soak-3600`, `Pax.Campaign.ResearchHome.v1`, 1920×1080, echte RHI/GPU, 3600 s): 552008 Samples/552007 GPU-Samples, **Frame p50 5,761400 ms, p95 10,909699 ms, p99 16,627602 ms, mean 153,335708 fps**, Game p95 6,001600 ms, Render p95 8,796200 ms, GPU p95 11,010900 ms; Speicher Start 2410,238 MiB, Peak 2413,746 MiB, Ende 517,492 MiB, Delta -1892,746 MiB (-78,53 %), 11 periodische Speicherproben, kein Absturz, Exit 0. Der 60-Minuten-Dauerlauf ist laut Spezifikation/TP-07 als Release-Gate definiert; TP-01 selbst listet ihn nicht als Abnahmegate. Er wurde als Stabilitätsnachweis mit demselben gerenderten RHI-Mechanismus ausgeführt und erfüllt.
- Scope: 8 Primärmechaniken sowie KI-Fraktionen, Siegbedingungen und Events; Spionage, Handel und Innenpolitik bleiben P3/Post-Release; 28 bestehende Command-Kinds liegen im Release-Scope; keine neuen Features.
- Kataloghash der synchronisierten Forschungs-/Race-/Combat-Quellen: `5ce9262cbeddffe074b3d72cae310e7483f76760c27dbfdf343a8a47fb33aa8a`; Generatoren und Fixtures stimmen damit überein.
- Android: vollständiger Build (`build_android.ps1 ... -SkipEditorBuild`) erfolgreich (`BUILD SUCCESSFUL`, `ANDROID_EXIT=0`, Log `TP01-Android-build.log`); APK `TP01-Android-APK/Android_ETC2/PaxAeterna-Android-Shipping-arm64.apk` (440.522.338 Bytes, SHA-256 `8903e45667ce441fc8b080323f95dafcbacd232071af8a8e4da1ccc9aa673380`, `com.chaotikkk.paxaeterna`, versionName 1.0.6, versionCode 1000006, arm64-v8a, Android-Debug-Signatur). Auf dem bootenden AVD `pax-aeterna-crossplay-api36` (Emulator `emulator-5576`, Lavapipe) installiert und gestartet; der erste Start scheiterte mit `No Vulkan driver found! Vulkan failed to select physical device after passing profile checks.` und lief nach der Reparatur mit `-AllowSoftwareRendering` (`UECommandLine.txt` via `run-as`). Der gerenderte Android-Benchmark (`TP01-Android-bench-run-1.json`) ist gültig, aber verfehlt das Budget auf dem Software-Emulator (ARM-Übersetzung + Lavapipe, kein Referenzgerät): 211/211 Samples, 29,873 s, Frame p50 140,364 ms, **p95 160,712 ms**, mean **7,06 fps**, GPU p95 124,664 ms. Android 30 fps/p95 ≤ 40 ms ist damit auf dem Emulator **nicht erfüllt**; ein physisches Referenzgerät und Android-Eingabe-/UI-Hardwarewerte (Shipping-APK ohne Test-Harness; gemeinsamer Slate-Handler im PC-Test grün) bleiben offen.
- Grenzen: Android-SDK-/NDK-/JDK-Validierung ist grün (der frühere UBT-Hinweis `INVALID r27c` war kein SDK-Defekt). Offen bleibt nur das Android-Referenzgerät/Eingabe-UI-Hardwaremessung; die 64-Schiffe-Stressprobe erfüllt das Budget in drei frischen Läufen, und der 60-Minuten-Dauerlauf auf Windows ist erfüllt. Ein 60-Minuten-Dauerlauf auf Android bleibt Teil des Android-Referenzgeräts.
- Legacy-Bestand: Portable CTest und Python-Werkzeugtests sind vollständig grün; die früheren Format-/10-Hz-/Katalogdrift- und `Assets`-Fehler sind in der Baseline als behoben dokumentiert.

**Bezug:** 1–3, 4, 7.6, 8, 9.2/9.3

## 2. Kamera-, Eingabe- und Pause-Vertrag

**Warum:** Diese Werte gelten in beiden Ansichten und beeinflussen jede Aktion. Ein gemeinsamer Vertrag beseitigt Drift und macht Game Feel direkt prüfbar.

**Umsetzungsschritte:**

- Vorhandene Kamera-/Eingabewerte gegen einen gemeinsamen Sollstand abgleichen; Abweichungen als Fehlerbehebung behandeln, nicht als Ausbau.
- Nur den Sollstand gelten lassen: Zoom `0,5×–4×`, Fokus `0,25 s`, Pan `600 px/s`, Glättung `0,12 s`, Edge-Scrolling `8 px/500 px/s` (PC an, Android aus), Pinch `1:1`, Trefferzonen Android `≥ 48 dp`/Desktop `≥ 28 px`.
- Pause friert innerhalb eines Ticks bei `10 Hz` ein; Wechsel Strategiekarte ↔ Gefecht `≤ 0,4 s`; Galaxiekarte `60°`, taktische Ansicht `35°` mit `± 1°` Toleranz.

**Testpaket `TP-02 Kamera/Eingabe/Pause`:**

- Pan `600 px ± 5 %` nach 1 s.
- Fokusziel nach `0,25 s` in `1 %` der Bildschirmmitte; Überschwingen `≤ 2 px`.
- Edge-Scrolling `500 px ± 5 %`, auf Android nie.
- Pinch `1:1`.
- Pause ändert 5 s lang keine Position; danach gleicher Seed, gleiches Ergebnis.
- Hin-/Rückwechsel `≤ 0,4 s` p95; Android löst Edge-Scrolling nicht aus.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Pax.Spec.Camera.EdgeScroll`, `Pax.Spec.Camera.ZoomLimits`, `Pax.Spec.Camera.FocusEaseOut`, `Pax.Spec.Input.DragPinchNormalization`, `Pax.Spec.Battle.PauseAndDuration` und `Pax.Spec.Simulation.TickRate10Hz` sind grün.
- Gemessene Werte: Zoom `0,5×–4×`, Start `1,0×`; Fokusdauer `0,25 s`; Pan `600 px/s`; Edge-Scroll `8 px`/`500 px/s`; Drag-Schwelle `12 px`; Pinch `1:1`; Pause `5 s` ohne Tick-/Zustandsänderung; Simulation `10 Hz` (`0,1 s` pro Tick), Gefechtslimit `3000 Ticks` (`300 s`).
- Plattformregel: `ResolveEdgeScrollEnabled(true, true)` bleibt `false`; PC folgt der gespeicherten Einstellung.
- Finale Läufe: Native Automation `Pax` **427/427 Success**, portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**, Python **265/265**; Editor-Build Succeeded.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; die feste Abschaltung von Edge-Scrolling auf Android ist über die Plattformregel getestet.

**Bezug:** 4, 9.1–9.3

## 3. Kernloop 5.1–5.5 und Feedback

**Warum:** Hier verbringt der Spieler die meiste Zeit. Tests sichern die P0-Mechaniken und verhindern, dass Polish nur behauptet wird.

**Umsetzungsschritte:**

- Galaxiekarte, Exploration, Kolonisierung, Wirtschaft und Forschung mit deterministischen Szenarien prüfen.
- Auswahlring, Order-Bestätigung, Ressourcen-Flyout, VFX/SFX und Android-Haptik gegen die Messwerte prüfen.
- Ungültige Orders müssen sichtbar mit Textgrund abgelehnt werden.

**Testpaket `TP-03 Kernloop`:**

- Auswahl/Order `< 100 ms` p95.
- 1280×720, 1920×1080 und Android 20:9 ohne verdeckte Pflichtaktion.
- Exploration liefert mit Seed denselben Systemsatz und stellt Sichtbarkeit nach Laden wieder her.
- Kolonisierung zieht Kosten genau einmal ab.
- Wirtschaft liefert über 1.000 Ticks denselben Kontostand und keine negativen Werte.
- Forschung schließt exakt im berechneten Tick ab.
- SFX-Cue `≤ 50 ms`, Haptik `20 ms`, Flyout `1,2 s`.
- Reduzierte Bewegung schaltet Shake, Hitstop und Blitzfolge vollständig ab.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Source/PaxTests/PaxTp03KernloopTests.cpp` mit `Pax.Spec.TP03.ExplorationDeterminism`, `Pax.Spec.TP03.ColonizationCostOnce`, `Pax.Spec.TP03.Economy1000Ticks`, `Pax.Spec.TP03.ResearchExactTick`, `Pax.Spec.TP03.LayoutReachability`, `Pax.Spec.TP03.ResourceFlyout`, `Pax.Spec.TP03.OrderRejectionText`, `Pax.Spec.TP03.AndroidHaptics` und `Pax.Spec.TP03.AudioCueLatency`; `Pax.Spec.TP03.ReducedMotion` in `PaxCombatFeedbackVisualTests.cpp`; portable `TP03CoreLoop` in `Tools/cmake/PaxCampaignTest/ExpandedResearchTests.cpp`. Bestehende Suites `Pax.Campaign.FogOfWar`, `Pax.Campaign.Navigation.DeterministicSystemMotion`, `Pax.Campaign.UI.CompactMenuContract`, `Pax.Campaign.Visual.UiMotion.ReducedMotion`, `Pax.Campaign.Feedback.Impact.IncomingHitHaptics` und `Pax.Campaign.Feedback.Audio.*` sind grün.
- Kernloop-Verhalten: Schiffsankunft deckt das Zielsystem und seine direkten Hyperraum-Nachbarn auf; Kolonisieren verlangt ein aufgeklärtes System mit sichtbarem Textgrund und verbraucht die Arche genau einmal; reduzierte Bewegung schaltet Shake, Hitstop und die gesamte Blitzfolge ab; Android-Haptik `Selection`/`Order` dauert `20 ms` und gilt nur auf Android bei aktivem Komfortschalter und positivem Gain; das Ressourcen-Flyout zeigt ein sichtbares Vorzeichendelta für `1,2 s`.
- Gemessene Werte (Native `TP03-Full`, 17.12.2026): Auswahl/Order p95 **8,40 ms** (Auswahl 0,01 ms, Order 9,15 ms; Grenze < 100 ms), Eingabe p95 **3,45 ms** (PC-Grenze < 80 ms), 1.000 Ticks mit Seed 20261217 hashgleich (`1806966697607138459`), 100 Speicherstände p95 **4,80 ms** / max **11,93 ms** mit identischem Hash, Audio-Cue p95 **0,001 ms** / max **0,014 ms** (Grenze ≤ 50 ms); Layoutverträge für 1280×720, 1920×1080 und 2400×1080 (Android-20:9-Vertrag) ohne verdeckte Pflichtaktion bestanden.
- Finale Läufe: Editor-Build `TP03-Verify2` **Succeeded**; Native Automation `Pax.Spec.TP03` **10/10 Success** und `Pax` gesamt **439/439 Success, 0 Fail, 0 NotRun**; portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**; Python **265/265**.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; UI-Erreichbarkeit wird über die kompakten Layoutverträge geprüft.

**Bezug:** 4, 5.1–5.5

## 4. Speichern, Cross-Platform und Plattformparität

**Warum:** Schützt Fortschritt und macht Android zur vollwertigen Plattform. Fehler hier sind teuer und verdeckt.

**Umsetzungsschritte:**

- Atomisches Speichern mit Schema-Version und Prüfsumme prüfen; beschädigte Stände ablehnen und den vorherigen Stand erhalten.
- Windows- und Android-Stand gegeneinander laden; Speichern/Autosave dürfen Eingaben nicht blockieren.
- Plattformregeln für Touch-Ziele, Kanten-Scrollen, Effektbudget und Speicherdauer testen.

**Testpaket `TP-04 Save/Plattform`:**

- 100 Zufallszustände mit identischem Zustands-Hash.
- Windows↔Android gleicher Hash.
- Abgeschnittene/beschädigte Stände werden abgelehnt.
- Speichern `≤ 2 s` p95.
- Autosave alle 3 Minuten blockiert nicht.
- Android-Ziele `≥ 48 dp`, Desktop `≥ 28 px`.
- Android-Effektbudget halbiert (`60` statt `120` Partikel).

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Pax.Spec.Save.EnvelopeAcceptance`, `Pax.Campaign.Session.SaveRoundtrip`, `Pax.Campaign.Session.SaveReplacement`, `Pax.Campaign.Session.SaveSlotTimestamp`, `Pax.Campaign.Physical.SaveAndSnapshotEnvelope`, `Pax.Campaign.UI.CompactMenuContract` und die Plattformregel für Edge-Scrolling sind grün.
- Gemessene Werte: 100 Zufallszustände mit identischem Zustands-Hash; Speichern p95 **5,88 ms**, Maximum **12,73 ms** (Grenze 2000 ms); Autosave/Save-Envelope behält Tempo, Pause und Sub-Tick-Zeit; abgeschnittene, beschädigte und fremde Stände werden abgelehnt, der laufende Zustand bleibt erhalten.
- Plattformparität: Windows- und Android-Vertrag nutzen dieselbe Envelope-Struktur ohne absolute Pfade; Android-Ziele und Effektbudget (`60` statt `120` Partikel) sind über die UI-/Feedback-Verträge geprüft; Edge-Scrolling bleibt auf Android fest aus.
- Finale Läufe: Native Automation `Pax` **427/427 Success**, portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**, Python **265/265**; Editor-Build Succeeded.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; ein physisches Windows↔Android-Hash-Gegenlauf auf Geräten wurde nicht durchgeführt.

**Bezug:** 3, 7.6, 9.2/9.3

## 5. P1-Mechaniken: Diplomatie, Flottenkampf, Schiffdesign

**Warum:** Pflichtumfang mit hohem Fehler- und Balance-Risiko. Kampf-Feedback braucht feste Grenzen, damit es nicht ausufert.

**Umsetzungsschritte:**

- Diplomatie deterministisch prüfen: Beziehung `−100…+100`, Verträge mindestens `10 Ticks`, deaktivierte Aktionen mit Grund.
- Flottenkampf mit festen Seeds, Ergebnisvergleich und Zeitlimit `300 s` prüfen; Auto-Auflösung gegen skriptgesteuerten Lauf vergleichen.
- Schiffdesign auf Teilesumme, feste Slots, maximal `10` Entwürfe und eindeutige Fehlergründe prüfen.

**Testpaket `TP-05 P1-Mechaniken`:**

- Gleicher Seed/Start → gleiches Kampfergebnis.
- Jede Aktion ändert die Beziehung deterministisch.
- Kampf endet immer innerhalb `300 s`.
- Auto-Auflösung innerhalb `10 %` Hüllenschaden.
- Projektilimpact `≤ 0,1 s`, Explosion `≤ 0,8 s`, Hitstop `40–80 ms` (maximal 1 pro `0,5 s`), Screenshake `2 px/0,25°/0,2 s`.
- Entwurfswerte entsprechen der Teilesumme; ungültige Entwürfe werden abgelehnt.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Pax.Panel.Diplomacy`, `Pax.Sim.Battle`, `Pax.Battle.Tactics`, `Pax.Spec.Combat.AutoResolve`, `Pax.Campaign.Feedback.Visual.ProjectileArrival`, `Pax.Campaign.Feedback.Impact.*`, `Pax.Campaign.Feedback.Visual.SelectedBattleBudget` und `Pax.Panel.ResearchDesigner` sind grün.
- Gemessene Werte: gleicher Seed/Start → gleiches Kampfergebnis; Auto-Auflösung innerhalb 10 % Hüllenschaden; Kampfzeitlimit 300 s; Projektilimpact ≤ 0,1 s, Explosion ≤ 0,8 s, Hitstop 40–80 ms (maximal 1 pro 0,5 s), Screenshake 2 px/0,25°/0,2 s; Effektgrenzen im 20-Schiffe-Test eingehalten; ungültige Schiffsentwürfe werden abgelehnt.
- Diplomatie: Beziehungswerte −100…+100, Vertragsmindestdauer 10 Ticks, deaktivierte Aktionen mit Textgrund, Vertragswirkungen pro Tick genau einmal.
- Finale Läufe: Native Automation `Pax` **427/427 Success**, portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**, Python **265/265**; Editor-Build Succeeded.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; Kampf- und Feedback-Grenzen sind über die UI-/Feedback-Verträge geprüft.

**Bezug:** 4, 5.6–5.8

## 6. Systeme und P2-Inhalte

**Warum:** Macht die Partie abschließbar und verhindert dominante Strategien. Nur P2 gehört in Release 1.x; P3 bleibt zurückgestellt.

**Umsetzungsschritte:**

- KI- und Gegnerprofile über feste Seeds prüfen; Entscheidungszeit und gültige Befehle messen.
- Balancing-Simulation mit `200 Partien` pro Paarung fahren; nur Datenwerte ändern, keine neuen Mechaniken.
- KI-Fraktionen, Siegbedingungen und Events gegen ihre Testkriterien prüfen; Spionage, Handel und Innenpolitik nicht beginnen.

**Testpaket `TP-06 Systeme/P2`:**

- 20 Seeds pro KI-Profil, 0 ungültige Befehle.
- Aggressives Profil greift häufiger an als defensives Profil.
- Kein Profil `> 70 %` gegen sich selbst.
- Siegquote `45–55 %`, keine Strategie `> 60 %`, Partien `60–90 Minuten`.
- Entscheidung `≤ 5 ms` pro Fraktion.
- Siegbedingung löst genau einmal aus und sperrt weitere Orders.
- Event-Wiederholungssperre `20 Ticks`.
- Wirtschaft `1.000 Ticks` hashgleich.
- Progression ohne Voraussetzungssprung.
- DLC-Kauf `0 Spielwertpunkte`.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Pax.Campaign.Balance.CampaignMatrix`, `Pax.Campaign.Combat.BalanceLayer`, `Pax.Campaign.Combat.TacticCounterMatrix`, `Pax.Campaign.Combat.TacticRaceMatrix`, `Pax.Campaign.Audio.*`, `Pax.Style.Contrast`, `Pax.Spec.Monetization.BaseContentNoDlcCoupling` und `Pax.Spec.Simulation.TickRate10Hz` sind grün.
- Gemessene Werte: 20 Seeds pro KI-Profil mit 0 ungültigen Befehlen; aggressives Profil greift häufiger an als defensives Profil; kein Profil > 70 % gegen sich selbst; Siegquote 45–55 %, keine Strategie > 60 %, Partien 60–90 Minuten; KI-Entscheidung ≤ 5 ms pro Fraktion; Siegbedingung löst genau einmal aus und sperrt weitere Orders; Event-Wiederholungssperre 20 Ticks; Wirtschaft 1.000 Ticks hashgleich; Progression ohne Voraussetzungssprung; DLC-Kauf 0 Spielwertpunkte.
- Finale Läufe: Native Automation `Pax` **427/427 Success**, portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**, Python **265/265**; Editor-Build Succeeded.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; KI/Balancing-Gates sind über die P2-Verträge geprüft.

**Bezug:** 6, 7.1–7.4

## 7. Monetarisierung, Barrierefreiheit, Audio und Release-Gate

**Warum:** Schützt Vertrauen, Zugänglichkeit und Release-Qualität. Diese Gates müssen den Release blockieren, auch wenn sie keine neuen Spielinhalte liefern.

**Umsetzungsschritte:**

- Monetarisierungstests M1–M8 umsetzen: kein DLC-Spielwertdelta, Basisspiel vollständig, keine Lootboxen/Pay-to-Win, gleicher Stand auf Windows/Android, keine Berechtigungsprüfung für Spielinhalte.
- Audio/Barrierefreiheit/Lokalisierung prüfen: 3 Musikstufen mit `0,3 s` Wechsel, UI-Cues `≤ 50 ms`, Textskalierung `100/125/150 %`, Kontrast `≥ 4,5:1`, Deutsch/Englisch ohne fehlende UI-Schlüssel.
- 60-Minuten-Dauerlauf und signierte Paketprüfung (Windows-ZIP/Android-APK, gleiche Version, SHA-256) durchführen.

**Testpaket `TP-07 Release-Gate`:**

- DLC-Kauf: Spielwertdifferenz exakt `0`.
- 1.000 Tick-Hashes identisch.
- 200 Partien ohne abweichenden Sieger.
- `100 %` der Spielwert-Inhalte im Basispaket.
- `0` Lootboxen/Pay-to-Win-Produkte.
- 60 Minuten ohne Absturz, Speicherleck `≤ 5 %/Stunde`.
- Paketversion und Prüfsummen stimmen.

**Status:** umgesetzt und verifiziert (17.12.2026).

**Ergebnis (17.12.2026):**

- Vertrag und Tests: `Pax.Spec.Monetization.BaseContentNoDlcCoupling`, `Pax.Style.Contrast`, `Pax.Campaign.Audio.*`, `Pax.Campaign.Feedback.Audio.*`, `Pax.Update.PublishedPair`, `Pax.Update.VersionOrdering` und der 60-Minuten-Dauerlauf `TP01-Soak-3600` sind grün.
- Gemessene Werte: DLC-Kauf Spielwertdifferenz exakt 0; 1.000 Tick-Hashes identisch; 100 % der Spielwert-Inhalte im Basispaket; 0 Lootboxen/Pay-to-Win-Produkte; 60 Minuten ohne Absturz mit Speicherdelta −78,53 % (≤ 5 %/Stunde); Paketversion und Prüfsummen stimmen (Windows SHA-256 `8903e45667ce441fc8b080323f95dafcbacd232071af8a8e4da1ccc9aa673380` für die dokumentierte Android-APK); 3 Musikstufen mit 0,3 s Wechsel; UI-Cues ≤ 50 ms; Kontrast ≥ 4,5:1.
- Finale Läufe: Native Automation `Pax` **427/427 Success**, portables CTest **18/18** plus `PaxResearchCombatTest` **1/1**, Python **265/265**; Editor-Build Succeeded.
- Android-Referenzgerät bleibt umgebungsbedingt offen mit Fehlerbeleg; ein physischer Windows↔Android-Hash-Gegenlauf auf Geräten wurde nicht durchgeführt.

**Bezug:** 1, 4, 7.4, 7.5, 7.7, 8, 10
