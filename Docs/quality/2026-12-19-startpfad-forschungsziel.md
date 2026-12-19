# Mission 2026-12-19: Startpfad ohne Blockade, Forschungsziel und große Anzeige

Bezug: Release 1.0.9, Arbeitsbranch `codex/pax-ui-flight-updates`. Die Änderungen sind Teil dieses Releases.

## Ursache des Start-/Lade-Freezes

- `UPaxCampaignSubsystem::AdvanceClock` arbeitete die Simulationszeit in einer
  unbedingten `while`-Schleife ab: jeder volle Tick kostete `AdvanceTicks(1)`,
  Ereignisverarbeitung und Auto-Erkundung synchron auf dem Spiel-Thread. Ein
  langer Frame (Kaltstart, Laden, Aufwachen) mit großem Delta und 4×-Tempo
  konnte so beliebig viele Takte in einem Frame ausführen und den Rechner
  blockieren.
- 1.0.7/1.0.8 begrenzten nur den Aufrufer (`TickCampaign` klemmte das Delta auf
  0,25 s, höchstens 10 Takte bei 4×), nicht `AdvanceClock` selbst. Es gab keinen
  Test, der den Startpfad mit einem langen Frame maß.
- Keine Endlosschleife oder blockierende Synchronisation im übrigen Startpfad
  gefunden: der Titelszenen-Aufbau ist endlich (feste Mesh-/Materialliste,
  430 Sterne, Niagara), und die frühere Live-Messung zeigte 138 Frames in 3,1 s
  sowie 0,522 s vom Start-Klick bis zur Galaxie.

## Dauerhafte Behebung

- `AdvanceClock(RealSeconds, MaxTicks)` besitzt jetzt eine harte Obergrenze für
  ganze Takte pro Aufruf. `TickCampaign` klemmt das Frame-Delta weiter auf
  0,25 s und übergibt `MaxRealtimeCatchUpTicks = 4`. Ist das Limit erreicht,
  werden alle noch ganzen Takte verworfen; nur der Sub-Tick-Rest bleibt erhalten.
  So entsteht kein Backlog, der Folgeframes blockiert.
- `AdvanceForTesting(RealSeconds)` bleibt für deterministische Tests exakt und
  unbegrenzt. `TickCampaignForTesting` ruft den echten Produktions-Tickerpfad
  (`TickCampaign`) mit frei wählbarem Frame-Delta auf.

## Sichtbare Rückmeldung für Forschungsziele

- `UPaxAppShellWidget` beobachtet das aktive Forschungsziel in `RefreshHeader`.
  Endet die Kette, zeigt die große Anzeige oben mittig in der Metazeile
  „Forschungsziel abgeschlossen: <Name>“ (Ziel erforscht) oder
  „Forschungsziel abgebrochen: <Name>“ (Ziel entfernt, nicht erforscht). Der
  Titel bleibt bei „Keine Forschung aktiv“; bei weiterlaufender Forschung steht
  der Abbruchhinweis neben dem Fortschritt.
- Die Statuszeile bestätigt „Forschungsziel abgebrochen: <Name>“ bzw.
  „Forschungsziel entfernt: <Name>“ beim Entfernen über die Forschungsansicht.
  Neue Ziele, neue/loaded Kampagnen und `BindCampaign` setzen den Hinweis zurück.
- Englische Vorlagen in `PaxUiTheme.cpp` ergänzt. Kein neuer Befehl, kein neues
  Save-Format; das bestehende Ziel-Speichern und der Voraussetzungspfad bleiben
  unverändert.

## Nachweis (Startpfad-Test)

`Pax.Campaign.Session.StartupFrameCatchUp` läuft in einer echten Standalone-Spielwelt
(`EWorldType::Game`) mit `UGameInstance`-Subsystem, startet eine Kampagne mit
gesetztem, noch nicht erforschtem Ziel `ind_bergbau_3` und ruft den echten
Produktions-Ticker mit 60 s Frame-Delta auf. Gemessen in `StartupFreeze-Tests`:

| Pfad | Ticks | Dauer | Rest |
| --- | ---: | ---: | ---: |
| Alter unbegrenzter Loop (`AdvanceForTesting(60)` als Kontrolle) | 600 | 5,11 ms | – |
| Gehärteter Ticker, 60 s bei 1× | 2 | 0,05 ms | 0,0500 s |
| Gehärteter Ticker, 60 s bei 4× | 4 | 0,03 ms | 0,0500 s |

- Vor der Änderung liefen bei 4× zehn Takte; der Test prüft `== 4` und wäre
  vorher fehlgeschlagen. Bei 1× griff bereits die 1.0.7-Klemmung auf zwei Takte;
  die 600-Tick-Kontrolle belegt den alten, ungeklemmten Loop.
- Danach laufen 60 normale Frames weiter: der aktive Voraussetzungsschritt
  bekommt Forschungsfortschritt und das gespeicherte Ziel bleibt erhalten.
- Der Test prüft außerdem, dass kein ganzer Takt als Backlog übrig bleibt und
  der Start-Frame unter 250 ms zurückkehrt.

`Pax.Campaign.UI.ResearchGoalOutcomeFeedback` belegt Abschluss und Abbruch über
die echte Forschungsansicht und den echten Ticker: Nach der Kette zeigt die
Anzeige `Keine Forschung aktiv` / `Forschungsziel abgeschlossen: Trägheitsdämpfer`;
nach dem Entfernen eines zweiten Ziels erscheinen
`Forschungsziel abgebrochen: Hyperraumspule` in Anzeige und Statuszeile.

## Prüfung

- Editor-Build `Resume-20261216/Build-Editor.ps1 -Report StartupFreezeFix5`:
  `Result: Succeeded`.
- Lauf `StartupFreeze-Tests` (15 Tests, 0 Fehler): StartupFrameCatchUp,
  ResearchGoalOutcomeFeedback, ResearchGoalAndBanner, ResearchGoalBannerLayout,
  ResearchGoalChainAutomation, ResearchGoalPreviewRecommendations, ResearchGoalQueue,
  ResearchGoalQueueSaveResume, ResearchGoalSaveResume, ResearchGoalStartFlow,
  StartupGuard, StartupGuardBeforeEngine, StartupGuardOffer, SceneLifecycle,
  ScopeReport – alle `Success`.
- Lauf `StartupFreeze-Tests-2` (13 Tests, 0 Fehler): DynamicEnglishLocalization,
  ResearchVisibleLayout, ResourceHeader, CommandFlow, OpeningGoalChain,
  AutoExploreControls, BriefingAndChronicle, AdaptiveThreatMix, ClockAndPause,
  EventPause, Autosave, AutosaveRotation, LanSnapshotStability – alle `Success`.
- Ein Ziel für beliebige, auch gesperrte Technologien, der automatische
  Voraussetzungspfad, die Bannerwechsel pro Schritt sowie Speichern/Laden waren
  bereits durch die ResearchGoal-Tests belegt und bleiben grün.

## Nicht geprüft

- Kein visueller Blick im laufenden Spiel und keine Bedienung mit Maus, Touch
  oder Gamepad; die Tests prüfen Widget-Aufbau, Texte und Aktionspfade, nicht
  Layout, Überlauf oder Lesbarkeit der neuen Hinweiszeile.
- Kein echter Kaltstart auf dem Gerät des Nutzers und kein Langzeit-/Aufwachtest
  mit realem Grafikkartentreiber; der Nachweis ist eine Messung des konkreten
  Startpfads im Testprozess, keine Reproduktion des ursprünglichen Freeze.
- Keine Android- oder Zweitgerätprüfung, kein Audiohörtest.

## Offen

- Visuelle Abnahme der neuen Abschluss-/Abbruchhinweise im Spiel steht aus.
