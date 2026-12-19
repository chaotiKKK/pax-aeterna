# Mission 2026-12-19: Auto-Erkundung, Lagebericht/Chronik, adaptiver Bedrohungs-Sound, Abschlussbilanz

Bezug: Release 1.0.9, Arbeitsbranch `codex/pax-ui-flight-updates`. Die Änderungen sind Teil dieses Releases.

## Umgesetzt

- **Auto-Erkundung**: `UPaxCampaignSubsystem` hält eine lokale Laufzeit-Markierung je eigenem Schiff, wählt das nächste unbekannte System deterministisch nach Entfernung, nutzt den bestehenden Befehl `Navigate` und schaltet sich ab, wenn nichts mehr zu erforschen ist. Zwei Schiffe beanspruchen nie dasselbe Ziel. Schalter im Schiffsinspektor der Galaxie (`AutoExploreGalaxy`) und im Flottenkommando (`AutoExploreFleet`).
- **Lagebericht und Chronik**: Reine Lesemodelle in `PaxCampaignBriefing.h/.cpp`. Der Reich-Bildschirm zeigt bis zu vier priorisierte Lagen mit direkter Aktion sowie eine Chronik mit Filtern (Alle, Militär, Forschung, Reich) und Gefechtsbericht-Verknüpfung.
- **Adaptive Bedrohungsmusik**: `UPaxGameAudioSubsystem::EvaluateThreatLevel` bewertet aktive eigene Gefechte, feindliche Schiffe an eigenen Kolonien sowie Frontier- und Hafen-Fristen. `GetBedPlan(Scene, Out, Threat)` gewichtet nur vorhandene Musikschleifen um; die statische Zwei-/Drei-Schichten-Mischung bleibt bei Bedrohung 0 identisch. Die Laufzeitübergabe erfolgt in `RefreshAtmosphere`.
- **Abschlussbilanz**: Die Kampagnen-Abschlussanzeige nennt zusätzlich Forschung, gegründete Kolonien, gewonnene/verlorene Gefechte und Schiffverluste.
- **Dokumentation**: `CHANGELOG.md` um den Abschnitt `[1.0.9]` ergänzt.

## Prüfung

- Editor-Build `Resume-20261216/Build-Editor.ps1 -Report Next-Features`: `Result: Succeeded`.
- Abschlusslauf `Next-Features-Final` (20 Tests, 0 Fehler): AdaptiveThreatMix, AutoExplore.StandingOrder, AutoExplore.TwoShips, AutoExploreControls, BriefingAndChronicle, CommandBriefing, CampaignChronicle, CampaignOutcome, BedLayers, MusicBus, MusicDuck, SettingsBounds, TitleCombatAssets, Feedback.Audio.Families, OptionsRetainToggles, ResearchGoalAndBanner, ResearchGoalChainAutomation, ResearchGoalQueue, ResearchGoalQueueSaveResume, ScopeReport – alle `Success`.
- Kein neuer `EPaxCampaignCommandKind`; `Pax.Spec.TP01.ScopeReport` bleibt grün (28 Kinds).

## Nicht geprüft

- Die geänderte Oberfläche wurde nicht im laufenden Spiel visuell angesehen und nicht mit Maus/Touch/Gamepad bedient. Die UMG-Automationstests prüfen Widget-Aufbau, Labels und Aktionspfade, nicht Layout, Überlauf oder Lesbarkeit.
- Der adaptive Musikmix wurde nicht mit Audioausgabe angehört; geprüft sind nur die reinen Mischgewichte und die Zustandsauswertung.
- Kein ElevenLabs-Lauf: `ELEVENLABS_API_KEY` war nicht gesetzt. Es wurden keine neuen Audiodateien oder Cues erzeugt; der adaptive Mix nutzt vorhandene Schleifen.
- Keine Prüfung auf Android oder einem zweiten Gerät.
- Die Auto-Erkundung ist eine Host-lokale Laufzeit-Markierung. Sie überlebt weder Laden noch neue Kampagne und wird nicht an LAN-Clients übertragen; der Befehl selbst bleibt Teil des normalen Zustands.

## Offen

- Eine visuelle und akustische Abnahme im Spiel steht aus.
