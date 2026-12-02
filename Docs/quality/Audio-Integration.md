# Audiointegration: Cues, Betten und Audit

Diese Integration ergänzt lokale Bedienungs-, Befehls-, Gefechts- und Kampagnenhinweise. Sie verändert keine Simulationsregeln, Spielstände, Rassenwerte oder Netzwerkberechtigungen. Der Audiozustand ist lokale Präsentation und wird nicht in die Kampagne serialisiert.

## Umfang

- 66 Cues in `EPaxAudioCue`.
- 14 Cues für Combat-Telemetrie und After-Action-Report: Schild-Recharge, DoT-Tick, leeres Magazin, Crew-Verlust, Moral-Umschwung, Gefechtssieg/-niederlage, Verfehlen, Schildadaption, niedrige Munition sowie Report öffnen, Seite wechseln, Abschnitt aufklappen und schließen.
- 15 frühere Cues für Bestätigen/Abbrechen/Fehler/Warnung, Rassenwahl, Rundenstart, die vier Taktik-Clash-Ergebnisse, zwei Musikschichten sowie die drei eingehenden Spielertreffer (Schild, Hülle, Critical).
- Ein gemeinsames Cue-Sink für Logik, Unreal-Loader und echte Geräteprobe.
- Drei Szenen-Bettpläne: Titel, Galaxis, Gefecht.
- Zwei gleichzeitig laufende Musikschichten im Gefecht.
- Automatischer Quell-/Waveform-Audit plus separater Unreal-Loader-Audit.
- Absichtlich herbeigeführter Fehlfall mit Exit-Code 1, Nennung des fehlenden Cues und byte-identischer Wiederherstellung.

## Cue-Roster

Alle Cues liegen als `/Game/Pax/Audio/Studio/S_<Cue>.S_<Cue>` vor. Ein-Shots sind mono; Betten und Musik sind stereo. Die Längen stammen aus derselben Tabelle wie die Laufzeit-Lease und aus `Assets/Audio/Studio/manifest.json`.

| Cue | Bus | Länge | Loop |
|---|---|---:|---|
| `Hover` | UI | 0.055 s | nein |
| `Click` | UI | 0.097 s | nein |
| `Selection` | UI | 0.380 s | nein |
| `OrderAccepted` | SFX | 0.290 s | nein |
| `OrderRejected` | SFX | 0.104 s | nein |
| `Focus` | UI | 0.045 s | nein |
| `Close` | UI | 0.090 s | nein |
| `Research` | Notifications | 0.850 s | nein |
| `Building` | Notifications | 0.680 s | nein |
| `Ship` | Notifications | 0.920 s | nein |
| `Refit` | Notifications | 0.660 s | nein |
| `Colony` | Notifications | 1.180 s | nein |
| `BattleStart` | Notifications | 0.840 s | nein |
| `BattleEnd` | Notifications | 1.050 s | nein |
| `FireKinetic` | SFX | 0.284 s | nein |
| `FireEnergy` | SFX | 0.380 s | nein |
| `FirePlasma` | SFX | 0.568 s | nein |
| `FireTorpedo` | SFX | 0.660 s | nein |
| `ShieldImpact` | SFX | 0.462 s | nein |
| `ShieldBreak` | SFX | 0.560 s | nein |
| `HullImpact` | SFX | 0.428 s | nein |
| `ShipExplosion` | SFX | 1.840 s | nein |
| `EnginePulse` | SFX | 0.630 s | nein |
| `JumpTransit` | SFX | 1.400 s | nein |
| `QuietSpace` | SFX | 20.000 s | ja |
| `CombatSpace` | SFX | 20.000 s | ja |
| `TitleSpace` | Music | 12.215 s | ja |
| `TitleDefenseLaser` | SFX | 0.440 s | nein |
| `TitleRaiderLaser` | SFX | 0.320 s | nein |
| `TitleHullRupture` | SFX | 1.680 s | nein |
| `TacticHold` | UI | 0.420 s | nein |
| `TacticBreakthrough` | UI | 0.520 s | nein |
| `TacticShield` | UI | 0.500 s | nein |
| `TacticKeepRange` | UI | 0.480 s | nein |
| `Ability` | Notifications | 0.720 s | nein |
| `Victory` | Notifications | 1.250 s | nein |
| `Defeat` | Notifications | 1.200 s | nein |
| `Confirm` | UI | 0.220 s | nein |
| `Cancel` | UI | 0.180 s | nein |
| `Error` | UI | 0.340 s | nein |
| `Warning` | UI | 0.280 s | nein |
| `RaceSelect` | UI | 0.580 s | nein |
| `RoundStart` | Notifications | 0.540 s | nein |
| `TacticClashCounter` | SFX | 0.640 s | nein |
| `TacticClashBreakthrough` | SFX | 0.620 s | nein |
| `TacticClashStalemate` | SFX | 0.660 s | nein |
| `TacticClashDistance` | SFX | 0.600 s | nein |
| `MusicGalaxy` | Music | 20.000 s | ja |
| `MusicTension` | Music | 20.000 s | ja |
| `IncomingShield` | SFX | 0.340 s | nein |
| `IncomingHull` | SFX | 0.620 s | nein |
| `IncomingCritical` | SFX | 0.950 s | nein |
| `ShieldRecharge` | SFX | 0.720 s | nein |
| `DotTick` | SFX | 0.260 s | nein |
| `EmptyMagazine` | SFX | 0.340 s | nein |
| `CrewLoss` | SFX | 0.580 s | nein |
| `MoraleShift` | SFX | 0.480 s | nein |
| `BattleVictory` | SFX | 1.400 s | nein |
| `BattleDefeat` | SFX | 1.350 s | nein |
| `ReportOpen` | Report | 0.520 s | nein |
| `ReportPage` | Report | 0.220 s | nein |
| `ReportReveal` | Report | 0.310 s | nein |
| `ReportClose` | Report | 0.260 s | nein |
| `Miss` | SFX | 0.240 s | nein |
| `ShieldAdaptation` | SFX | 0.620 s | nein |
| `AmmoLow` | SFX | 0.360 s | nein |

Die vier Taktik-Signale sind eigenständige, kurze Bestätigungs-Cues und keine umgemappten Treffer. Sie werden in `Tools/assets_replace_tactic_audio.py` aus tonalen Motiven ohne Strike-Transienten synthetisiert; `TacticShield` öffnet mit einem langsamen Durakkord und erreicht seinen halben Pegel erst nach 46 ms (`ShieldImpact`: 4 ms). Der Import erlaubt einen Quellhash-Wechsel ausschließlich für diese vier Cues (`REPLACEABLE_CUES`), alle übrigen Studio-Pakete bleiben hash-strikt. `test_audio_cue_table` prüft Rolle, Dateihashes, Attack-Zeiten und die Abgrenzung zu Schild-/Hüllentreffern.

Der Manifeststand umfasst **66 Clips / 21.184.680 Bytes**. Die elf älteren Combat-/Report-Cues werden von `Tools/assets_add_combat_audio.py` erzeugt; die drei fehlenden In-Gefechts-Antworten `Miss`, `ShieldAdaptation` und `AmmoLow` kommen append-only aus `Tools/assets_add_combat_feedback_audio.py`. Beide Skripte prüfen bestehende Hashes und unterstützen `--verify-only`, ohne gelieferte Dateien zu überschreiben. Die zwölf früheren Interaktions-/Musik-Clips stammen aus `Tools/assets_add_interaction_music.py`, die drei eingehenden Trefferclips aus `Tools/assets_generate_studio_audio.py`. Der Studio-Import prüft alle Quellhashes und legt für jeden Cue ein eigenes Paket ab. `ShieldBreak` ist ein eigener, prozedural erzeugter Kampf-Cue für den sichtbaren Schildbruch; `ShieldRecharge` ist davon getrennt und markiert die Rückkehr der Barriere.

## Interaktionen und Verdrahtung

| Ereignis | Cue | Ort |
|---|---|---|
| Zeiger betritt eine Aktion | `Hover` | `PaxShellActionButton`, mit Cursorpositions- und 180-ms-Regel |
| Tastatur-/Gamepad-Fokus | `Focus` | `PaxShellActionButton::NotifyFocus` und Shell-Fokuspfad |
| Aktivierte Shell-Aktion | `Click` | `PaxShellActionButton::OnClicked`; kontextuelle Aktionen mit eigenem Cue werden ausgelassen |
| Bestätigung | `Confirm` | neue Kampagne, Speichern, Laden, LAN-Beitritt, Beenden |
| Abbrechen | `Cancel` | `CloseModal`, `WorkspaceBack`; der Abbrechen-Knopf im Bestätigungsdialog |
| Fehler | `Error` | `NotifyResult(false)` für Speichern/Laden/Beitritt und sonstige Shell-Ergebnisse |
| Warnung | `Warning` | ungültiger Seed oder ungültige Rasse im Setup |
| Rassenwahl | `RaceSelect` | Preset-Rasse oder benutzerdefinierte Basisrasse |
| Taktik ausgewählt | `TacticHold`/`TacticBreakthrough`/`TacticShield`/`TacticKeepRange` | nach angenommenem `FleetTactic`-Befehl und nach `Tactic` im Kampagnen-Gefecht, wenn kein lebendes feindliches Ziel im Gefecht ist |
| Runde beginnt | `RoundStart` | jede normal abgespielte Runde in `PaxBattleSequence::Advance` |
| Taktik-Clash aufgelöst | `TacticClash*` | echte Auflösung in `PaxGalaxyGameMode` sowie bei Taktikwechsel im Kampagnen-Gefecht gegen ein lebendes feindliches Ziel |
| Kampagnenausgang | `Victory`/`Defeat` | Wechsel des Kampagnenausgangs |
| Forschung, Gebäude, Schiff, Refit, Kolonie | jeweiliger Cue | eigene Kampagnenereignisse, nach lokalem Reich gefiltert |
| Gefecht beginnt/endet | `BattleStart`/`BattleEnd` | beteiligte eigene Schiffe |
| Eigener Schiffstreffer (Spieler) | `IncomingShield`/`IncomingHull`/`IncomingCritical` | `PresentRecordedImpact`, Material bzw. Critical; fremde Treffer bleiben `ShieldImpact`/`HullImpact` |
| Waffe verfehlt | `Miss` | `ObserveFeedbackEffects` bei `!bHit && !bIntercepted`; ein abgefangener Schuss nutzt denselben Cue statt eines falschen Hüllentreffers |
| Schild lernt | `ShieldAdaptation` | erster Schritt sowie 25%- und 50%-Meilenstein von `ShieldAdaptationPercent` |
| Schild kommt zurück | `ShieldRecharge` | `ObserveFeedbackEffects`, autoritativer Übergang `ShieldOfflineUntilTick` von offline zu online |
| DoT-Schaden tickt | `DotTick` | Anstieg von `FPaxCampaignShip::DotDamage` im selben Observer |
| Magazin leer | `EmptyMagazine` | `Ammo` von >0 auf 0 |
| Munition niedrig | `AmmoLow` | `Ammo` fällt erstmals auf oder unter 25 und ist noch nicht leer |
| Crew-Verlust | `CrewLoss` | `Crew` sinkt |
| Moral-Schwelle | `MoraleShift` | `Morale` ändert sich um mindestens 5 Punkte oder überschreitet 50/25/10 |
| Gefecht gewonnen/verloren | `BattleVictory`/`BattleDefeat` | `BattleEnded` mit Spielerteilnahme und eindeutigem Sieger; Remis behält `BattleEnd` |
| Report öffnen | `ReportOpen` | erster Aufbau eines abgeschlossenen Berichts |
| Report-Seite wechseln | `ReportPage` | `Übersicht` ↔ `Teilnehmer` |
| Report-Abschnitt aufklappen | `ReportReveal` | Detailwerte der Teilnehmer ein-/ausblenden |
| Report schließen | `ReportClose` | Verlassen des Berichts oder `Bericht schließen` |
| Ankunft im selben System / Systemwechsel | `EnginePulse`/`JumpTransit` | `Arrived`-Ereignis und vorheriges System |
| Fähigkeit | `Ability` | `AbilityExecuted` |
| Titelgefecht | `TitleDefenseLaser`/`TitleRaiderLaser`/`TitleHullRupture` | Titelkampf-Szene |

Die zentrale Zuordnung steht als `EPaxCombatAudioEvent` und `UPaxGameAudioSubsystem::CueForCombatEvent` in `PaxGameAudioSubsystem.h/.cpp`. Die Präsentation fragt das Ereignis ab, nicht einen frei gewählten Cue-Namen. `Pax.Campaign.Feedback.Audio.EventCueTable` prüft alle 24 Zeilen inklusive Paketexistenz; `Pax.Campaign.Feedback.Audio.ConductorDedupe` belegt, dass identische Cue/Action/Schiff-Anfragen im selben Batch genau einmal geplant werden, während unterschiedliche Schiffe eigene Anfragen behalten.

Ein abgewiesener Befehl spielt `OrderRejected`; die Shell kann zusätzlich `Error` als Menü-/Ergebnisquittung spielen. `Submit` spielt den Stance-Cue nur bei angenommenem Befehl. `NotifyClick` überspringt `CloseModal`, `WorkspaceBack`, `FleetGroup`, `SelectShip`, `SelectFleet`, `AudioVolume`, `Quit`, `StartNow`, `SaveNow`, `LoadNow` und `HostNow`, damit diese Aktionen keinen doppelten Klick neben ihrem eigenen Cue erhalten.

## Taktik-Clash: alle 16 Paarungen

`ClassifyTacticClash` ist die einzige Quelle für Laufzeit und Tests. Die vier Ergebnisse besitzen vier verschiedene, hörbare Dateien; das Ergebnis wird nicht aus Zufall oder Darstellung abgeleitet.

| Spieler \ Gegner | Hold | Breakthrough | Shield | KeepRange |
|---|---|---|---|---|
| **Hold** | Patt | Durchbruch | Gegenschlag | Distanzspiel |
| **Breakthrough** | Durchbruch | Patt | Gegenschlag | Distanzspiel |
| **Shield** | Gegenschlag | Gegenschlag | Patt | Distanzspiel |
| **KeepRange** | Distanzspiel | Distanzspiel | Distanzspiel | Patt |

Die Zuordnung ist vollständig: 4 × Patt, 4 × Gegenschlag, 2 × Durchbruch und 6 × Distanzspiel. `Pax.Campaign.Audio.InteractionCoverage` spielt alle 16 Paarungen über den echten Cue-Pfad, prüft den Klassifikator, den SFX-Bus und vier unterschiedliche Assetpfade.

Im Kampagnen-Gefecht verwendet die Taktik-Karte denselben Klassifikator für das sichtbare `TAKTIKDUELL`-Readout. Der Audio-Cue wird nur beim angenommenen Taktikwechsel ausgelöst, nicht beim periodischen HUD-Refresh; die Anzeige aktualisiert sich dagegen bei Ziel- oder Taktikänderung. Ohne lebendes feindliches Ziel bleibt der Cue beim generischen Stance-Sound und die Karte zeigt `Ziel wählen`. Ein explizit erfasstes Ziel hat Vorrang; sonst wird das erste lebende feindliche Schiff derselben Schlacht verwendet.

## Kampagnen-Impact-Layer (P1)

Der echte Kampagnen-Trefferpfad (`UPaxCampaignSubsystem` → `FPaxCampaignShotRecord` → `APaxCampaignVisualsActor::PresentRecordedImpact`) löst genau einmal pro aufgezeichnetem Treffer den gemeinsamen Impact-Moment aus. Maßgeblich ist der tatsächlich dargestellte Treffer, nicht der alte Duellpfad.

- **Schwer:** `bCritical` oder Gesamtschaden `>= 30`. Ein schwerer Treffer startet einen gedämpften Kamera-Shake (ca. 0,14–0,28 s, Amplitude und Winkel skalieren mit der Trefferschwere) und einen Präsentations-Hitstop von ca. 0,045–0,08 s. Beide laufen ausschließlich im Visuals-Actor.
- **Leicht:** kein neuer Shake, kein Hitstop, kein Pad-Puls. Der vorhandene minimale FOV-Breath und die normale Trefferpräsentation bleiben unverändert.
- **Simulation:** Der Hitstop hält nur `Tick`-Präsentation (Effekte, Readouts, Kamera-Reise, Debris). Das Kampagnen-Subsystem tickt weiter; es gibt keine Zeitdilatation, keine Änderung der Tick-Reihenfolge und keinen Eingriff in den StateHash.
- **Haptik:** `PaxHaptics::EKind::Impact` wird mit der Trefferschwere angefordert. Ohne Gamepad ist `UPaxGamepadSubsystem::PlayHaptic` ein No-op.
- **Audio und Zahlen:** Beide werden unabhängig von den Komfortschaltern ausgelöst. Der vorhandene Pool bleibt bei `CombatReadoutCapacity = 16`; Schild, Hülle, kritisch und abgefangen behalten ihre Farben und zusätzlichen Textmerkmale (`!`, `ABSCHUSS`, `ABGEFANGEN`).
- **Eigene Treffer-Audio:** `IncomingImpactCue(bShieldOnly, bCritical)` wählt für den Spieler `IncomingShield`, `IncomingHull` oder bei Critical `IncomingCritical`; fremde beobachtete Treffer behalten `ShieldImpact`/`HullImpact`. Die Auswahl liegt außerhalb des Haptikpfads, sodass weder ein deaktivierter Komfortschalter noch eine fehlende Haptik die Audioschicht unterdrückt.

### Komfortschalter

Drei persistierte Werte in `UPaxGameUserSettings` (Standard jeweils an):

| Schalter | Wirkung |
|---|---|
| `CombatImpact` | Master für Shake, Hitstop und Pad-Puls. Audio und Readouts bleiben. |
| `CombatShake` | entfernt nur den Kamera-Shake; Hitstop, Haptik, Audio und Zahlen bleiben. |
| `CombatHitstop` | entfernt nur den Präsentations-Hitstop; Shake, Haptik, Audio und Zahlen bleiben. |

Die Schalter liegen im Optionsbereich **Gefechtsfeedback** und speichern sofort. Eine Änderung wirkt im nächsten `Tick` auch auf einen laufenden Shake/Hitstop; sie bleibt nach erneutem Öffnen der Optionen erhalten.

### Nachweise

`Pax.Campaign.Feedback.Impact` prüft schwer vs. leicht, die drei Schalter, den 16er-Pool mit Selbstfreigabe, die unveränderte Autorität und das Weiterlaufen der Simulation während eines gehaltenen Präsentationsframes. Die bestehenden `Pax.Campaign.Feedback.Visual`-Tests bleiben der Guard für Farbe, Lebensdauer, Safe-Area und Determinismus.

## Busse, Pegel und Persistenz

`EPaxAudioBus` bildet `Master × {UI, SFX, Notifications, Music, Report}`. Jeder Cue deklariert seinen Bus in derselben `FDefinition`-Tabelle wie Name, Trim, Dauer, Pitch-Spanne, Entprellung, Priorität und Duck-Werte. `Gain(Bus)` multipliziert Master- und Gruppenverstärkung; jede Stufe wird separat von dB in lineare Amplitude umgerechnet. Die vier Report-Cues liegen auf dem eigenen `Report`-Bus.

**Einzige Tuning-Stelle:** Alle Lautstärken, Duck-Ziele/-Fenster, Pitch-Spannen, Repeat-/Family-Delays und Prioritäten stehen ausschließlich in `Definitions[]` in `Source/PaxGame/Private/PaxGameAudioSubsystem.cpp`. Diese Dokumentation und die Tests spiegeln die Werte nur; es gibt keine zweite Mix-Tabelle in UI, Report oder Visuals.

- Sechs persistierte `UPaxGameUserSettings`-Werte: Master, UI, SFX, Notifications, Music, Report.
- Bereich −60 bis 0 dB; nicht endliche Werte werden auf die Stummgrenze gesetzt.
- −60 dB ist je Regler exakte Stille (`0.0` linear), nicht “sehr leise”.
- Default: Master −6 dB, alle fünf Gruppen −12 dB.
- Die Optionsseite bietet für jeden Bus eine echte `AudioVolume`-Aktion; jede Änderung speichert ausdrücklich nur die lokale Benutzerpräferenz.
- Zusätzlich zur Benutzerpräferenz gilt die kalibrierte Trim-Tabelle aus `GetBusCalibration` (UI/SFX/Notifications +1 dB, Music +5 dB, Report 0 dB). Sie ist die einzige Bus-Kalibrierungsquelle und wird im Capture-Report mit exportiert.
- `RefreshVolumes` aktualisiert laufende Ein-Shots und Betten. Der per Aufruf übergebene `VolumeScale` (Stance-Layer 0.45, Rundenstart 0.78) bleibt dabei erhalten.

Die Betten folgen dem Bus ihres Cues: `TitleSpace` liegt auf `Music`; `QuietSpace` und `CombatSpace` liegen auf `SFX`. Ein Musik-Mute lässt Umgebungs- und Kampf-SFX unberührt; ein SFX-Mute lässt die Musik stehen.

## Szenenbetten, zwei Musikschichten und Übergänge

`GetBedPlan` liefert den Plan in Slot-Reihenfolge:

| Szene | Slot 0 | Slot 1 | Slot 2 |
|---|---|---|---|
| Titel | `TitleSpace` × 1.0 | — | — |
| Galaxis | `QuietSpace` × 0.70 | `MusicGalaxy` × 1.0 | — |
| Gefecht | `CombatSpace` × 1.0 | `MusicGalaxy` × 0.45 | `MusicTension` × 1.0 |

Damit laufen im Gefecht **zwei Musikschichten gleichzeitig**: die ruhigere Galaxis-Schicht und die rhythmische Spannungsschicht, plus Kampf-Ambience. Der Wechsel Titel → Galaxis kreuzt Slot 0 von `TitleSpace` zu `QuietSpace` und blendet `MusicGalaxy` in Slot 1 ein. Galaxis → Gefecht kreuzt Slot 0 zu `CombatSpace`, senkt `MusicGalaxy` auf 0.45 und blendet `MusicTension` in Slot 2 ein. Der Rückweg blendet symmetrisch zurück. Jeder Slot besitzt eigene ein- und ausgehende Stimmen; `BedVoiceCapacity=6` erlaubt drei Ziele plus je eine ausgehende Stimme pro Slot, ohne die acht Ein-Shot-Stimmen zu stehlen.

Die Bett-Blendrate beträgt 0.8 pro Sekunde. Der Pegel eines Betts ist `Gain(Bus) × Duck × Blend × Weight × Trim`. Der Übergang ist ein echter Crossfade über dieselben vorbereiteten `UAudioComponent`s, kein harter Schnitt.

### Ducking

`DecideBedDuck` ist seiteneffektfrei und wird von Laufzeit und Test mit demselben Snapshot (`GetRunningDuckCues`) aufgerufen:

- Notifications: `DuckTo=0.42` für ihre eigene Cliplänge.
- `ShipExplosion`: `0.45` für 0.50 s.
- `JumpTransit`: `0.55` für 0.70 s.
- `TitleHullRupture`: `0.48` für 0.46 s.
- `IncomingCritical`: `0.40` für 0.42 s.
- `ShieldRecharge`: `0.70` für 0.35 s; `CrewLoss`: `0.62` für 0.36 s; `MoraleShift`: `0.68` für 0.30 s.
- `BattleVictory`: `0.35` für 0.70 s; `BattleDefeat`: `0.40` für 0.65 s.
- `ReportOpen`: `0.72` für 0.28 s; `ReportReveal`: `0.80` für 0.16 s; `ReportPage`/`ReportClose` ducken nicht.
- Bei Überlappung gewinnt der tiefste Wert; bei Gleichstand das längere Fenster.
- Attack 0.06 s, Release 0.32 s als echte Envelope-Kurve (`FPaxAudioDuckEnvelope::Step`); ohne offenes Fenster bleibt das Bett bei 1.0.

## Combat-Audio-Conductor

Gefechtsereignisse rufen nicht mehr einzeln `PlayCue` auf. `PaxCombatFeedbackVisuals.cpp` öffnet pro Present-Tick einen `FPaxCombatAudioBatchScope` und übergibt die Cues an `SubmitCombatCue`. Der Conductor sammelt sie, sortiert stabil nach

`Danger > OwnHit > WeaponFire > Telemetry > Cosmetic`,

garantiert den Kopf eines Batches und staffelt die übrigen Cues um 40, 60, 80, 100 bzw. 120 ms. Jede Entscheidung landet in `FPaxCombatAudioDecision` mit Anfrage-, Plan- und Spielzeit, Garantie, Grund, Gain und Pitch. `GetConductorDecisions` und `GetConductorMetrics` sind die Diagnose- und Capture-Schnittstelle.

- Dichte-Obergrenzen pro Sekunde: Cosmetic 3, Impact 6, WeaponFire 8, Telemetry 4, Report 4; global 14. Die Werte stehen in `FamilyDensityCaps` und werden vom Capture-Report exportiert.
- Kritische Cues sind alle `Danger`-Cues. Sie sind immer `bGuaranteed` und dürfen die reservierte vierte SFX-Stimme nutzen. Reicht auch die nicht, ersetzen sie eine nachvollziehbar benannte Stimme; `replacedCue` und `reason` stehen in der Entscheidung.
- Nicht-kritische Cues dürfen nur eine Stimme mit niedrigerer Priorität ersetzen. Telemetrie kann damit kein Waffenfeuer verdrängen.
- Der Kopf ist auch dann garantiert, wenn das Voice-Budget bereits voll ist. `CriticalDropouts` bleibt im Capture bei 0.
- Der Conductor verändert keine Simulationsregeln, keinen StateHash und keine Netzwerkautorität.

## Mix-Kalibrierung und DSP-Graph

`Data/AudioMix/mix-settings.json` ist die einzige autoritative Tabelle für Bus-Loudness-Fenster, Peak-Deckel, Trim, High-/Low-Pass, EQ, Kompressor, Master-Limiter, Duck-Attack/-Release und die Conductor-Ziele. `Tools/audio/build_mix_assets.py` erzeugt daraus idempotent die Assets unter `Content/Pax/Audio/Mix`:

| Asset | Aufgabe |
|---|---|
| `SM_PaxMaster` | Master-Submix mit `SMFX_PaxMasterLimiter` (Threshold −1.2 dB, Ratio 20, 5 ms Lookahead) |
| `SM_PaxUI`, `SM_PaxSFX`, `SM_PaxNotifications`, `SM_PaxMusic`, `SM_PaxReport` | logische Bus-Submixe mit eigenem EQ und Kompressor |

Der Master ist in `Config/DefaultEngine.ini` als `AudioSettings.MasterSubmix` eingetragen. Die Busse werden zur Laufzeit in `EnsureMixRouting` unter den Master gehängt, ohne die Assets neu zu speichern. Jede der 63 `SoundWave`-Assets wird vom Builder auf ihren Bus geroutet. Der Lauf ist idempotent und schreibt `Saved/QualityUpgrade/audio-mix/build-receipt.json`.

Die Bus-Kalibrierung ist bewusst konservativ: SFX-Peak-Deckel −3 dBFS, Report −6 dBFS, Musik −8 dBFS, Master −1 dBTP. Der Mastering-Pfad senkt die Summe auf −18 LUFS und begrenzt danach auf −1.2 dBFS Sample-Peak, damit auch der 4×-True-Peak unter −1 dBTP bleibt.

## 60-Sekunden-Capture und Messreport

`Pax.Campaign.Feedback.Audio.ConductorCapture` erzeugt eine deterministische, dichte 60-s-Schlacht: 240 Tick-Salven, 120 eingehende Treffer, mehrere Critical-/ShieldBreak-/Victory-Ereignisse, Telemetrie, UI/Notifications und den Report-Übergang. Der Test läuft durch `SubmitCombatCue`/`PumpCombatAudioQueue` und den echten `CueSink`; er schreibt `Saved/Automation/AudioConductorCapture/conductor-capture.json` mit allen Entscheidungen und Emissionen.

```text
UnrealEditor-Cmd PaxAeterna.uproject -ExecutePythonScript=...  (Test schreibt JSON)
python Tools/audio/render_battle_capture.py
```

`Tools/audio/render_battle_capture.py` rendert die Emissionen mit den echten Studio-WAVs, wendet Duck-Envelope, Bus-EQ, Bus-Kompressor und Master-Limiter an und schreibt

- `Docs/quality/audio-capture/pax-battle-capture-60s.wav` (lokale Validierungsdatei, nicht im Quell-Repository)
- `Docs/quality/audio-capture/capture-report.json`

Der Report ist die Regressionsevidenz. Aktueller Lauf:

| Messung | Wert |
|---|---:|
| Master-Loudness | −18.002 LUFS |
| Master-True-Peak (4×) | −1.179 dBTP |
| Duck-Tiefe | 9.119 dB |
| Kritische Cues | 8 angefordert, 8 gespielt, 0 Dropouts |
| Cue-Dichte global / WeaponFire | 8 / 5 pro Sekunde |
| Verdrängungen | 8, jeweils mit Cue und Grund benannt |
| Bus-Peaks | alle unter ihrem Deckel |
| Bus-Loudness | alle fünf Busse im jeweiligen Fenster |

Der Renderer ist eine **offline Rekonstruktion des autorisierten Mix-Graphen** aus denselben Entscheidungen, Gains, Duck-Fenstern und DSP-Parametern; er ist kein Mikrofon-/Loopback-Mitschnitt der Unreal-Ausgabe. Die Messwerte belegen Pegel, Dichte, Ducking und kritische Abdeckung, nicht den subjektiven Klang. `humanHearingVerified` bleibt daher `false`.

`Pax.Campaign.Audio.MusicDuck` prüft Einzelwirkung, Fensterablauf, Überlagerung, Notification-parallel-zu-Explosion und nicht duckende UI-/Feuer-/Impact-Cues.

## Stimmpool, Entprellung und Schutz vor Übersteuern

- Acht vorbereitete Ein-Shot-`UAudioComponent`s, unabhängig von einzelnen Cues.
- Höchstens drei UI-, drei SFX-, zwei Notification- und drei Report-Stimmen; insgesamt höchstens acht. Der Conductor ergänzt für garantierte Cues die reservierte Stimme.
- Bei vollem Bus wird eine Stimme mit niedrigerer Priorität ersetzt; der Conductor staffelt und drosselt zusätzlich pro Familie. Nicht-kritische Cues ohne ersetzbare Stimme werden mit Grund `density-cap` oder `unavailable-or-voice-budget` verworfen, nicht still geschluckt.
- `LastActionTimes` entprellt pro Aktion/ID, `LastCueTimes` pro Cue-Familie. Hover hat zusätzlich 180 ms und die Cursorpositionsregel; Fokus ist ein eigener, kürzerer Pfad und nicht vom Mauszeiger abhängig.
- Pitch-Variation wird deterministisch aus `EmissionSequence` abgeleitet, nie aus dem Simulations-RNG. Sie verändert keine Simulationsergebnisse.
- Sechs Bett-Stimmen sind von den acht Ein-Shot-Stimmen getrennt.
- Kein Cue wird als stummer Platzhalter angelegt: Jeder Enum-Eintrag hat einen Manifest-Clip, ein `.uasset` und einen nicht-stillen Waveform-Nachweis.

## Herkunft und Erzeugung

- Sieben Interface-Cues (`Hover`, `Click`, `Selection`, `OrderAccepted`, `OrderRejected`, `Focus`, `Close`) sind Kenney Interface Sounds, CC0 1.0, auf das jeweilige Cue-Level normalisiert.
- `TitleSpace` ist der vom Nutzer gelieferte Titel-Loop, auf 12.215 s seam-crossfaded.
- Die übrigen Clips sind originale, sample-freie prozedurale Synthese aus den Projektgeneratoren. Dazu gehören die taktischen Stance-Signaturen, Fähigkeit/Ausgang, Titelgefecht, die zwölf Interaktions-/Clash-/Musik-Cues, die drei eingehenden Treffer-Cues, die vierzehn Combat-/Report-Cues sowie `QuietSpace`, `CombatSpace`, `MusicGalaxy` und `MusicTension`.
- Bestehende Clips werden beim additiven Generator über SHA-256 geschützt und nicht neu geschrieben.

## Audits und Fehlfall

### Quell-/Waveform-Audit

`Tools/ci/audio_audit.py --json <neue-datei>.json` prüft unabhängig voneinander:

1. Enum-Reihenfolge, Laufzeit-Definitionstabelle und Manifest-Reihenfolge sind identisch und vollständig.
2. Jede im C++ referenzierte `EPaxAudioCue` ist bekannt; unbekannte Referenzen sind ein Fehler.
3. Für jeden Cue existiert ein Manifest-Clip, eine 48-kHz-PCM16-WAV und ein nicht-leeres `.uasset`.
4. Die WAV wird wirklich dekodiert: endliche Samples, Peak/RMS/aktiver Anteil über der Stille-Schwelle, kein Full-Scale-Clipping, kein DC-Offset, stille Ein-Shot-Ränder bzw. Loop-Nahtprüfung.
5. Peak und RMS stimmen innerhalb der Manifesttoleranz; Laufzeitdauer stimmt mit dem Manifest überein.

Der Lauf endet mit `AUDIO CUE AUDIT PASS cues=63 referenced=63 packages=63 nonSilent=63`. Das ist ein Existenz-, Ladbarkeits- und Wellenformnachweis, keine Hörprüfung.

### Unreal-Loader-Audit

`Tools/unreal/Audit/audit_studio_audio.py` lädt alle 63 Pakete mit `UnrealEditor-Cmd.exe` (`-NullRHI -NoSound`) und prüft pro Cue:

- Asset lässt sich als `SoundWave` laden.
- Dauer ist positiv und endlich; Loops werden als Engine-Loop erkannt.
- Ein oder zwei Kanäle.
- Plattform-Samplerate 48 kHz.

Der kombinierte Wrapper `Tools/ci/audit_audio.ps1 -Output <neuer-ordner>` führt beide Hälften aus, vergleicht die exakte Cue-Liste und schreibt `audio-source.json`, `audio-unreal-load.json`, `unreal.log` und `index.json`. Ein vorhandener Ausgabeordner wird abgelehnt; ein laufender Editor/Build/Blender-Prozess blockiert den Lauf.

### Absichtlicher Fehlfall

Am 30.11.2026 wurde `Content/Pax/Audio/Studio/S_RoundStart.uasset` nach `Saved/Automation/NegativeCase/` verschoben und der Wrapper erneut gestartet:

- Exit-Code: **1**
- Meldung: `AUDIT FAIL: MISSING CUE RoundStart: Unreal package Content\Pax\Audio\Studio\S_RoundStart.uasset is absent or empty`
- Kein `index.json` wurde geschrieben.
- Die Datei wurde zurückgelegt; SHA-256 vorher/nachher war `339409db730899617de4a8e72d800b15d14f8b58b9e0ad3e57b80b806bd24ab5`, also byte-identisch. Der temporäre Backup-Ordner ist entfernt.

### Reproduzierbarkeit

Zwei vollständige Auditläufe (`AudioAudit-20261130-b` und `-c`) lieferten byte-identische `audio-source.json` (SHA-256 `3b66f6fc8fe53272…`) und `audio-unreal-load.json` (SHA-256 `e73236514a910939…`), jeweils 48 Quell- und 48 Loader-Records. Der zweite Lauf war nicht von einem vorherigen Erfolg abhängig; jeder Lauf verwendete einen neuen Ausgabeordner. Nach der Wiederherstellung des Fehlfall-Assets lief `AudioAudit-20261130-e` erneut mit Exit 0 und denselben Hashes; die Manipulation hat den Normalzustand nicht verändert.

## Verifikationslauf vom 30.11.2026

| Prüfung | Ergebnis |
|---|---|
| Editor-Build (UBT, `PaxAeternaEditor Win64 Development`) | Exit 0, `Result: Succeeded` |
| `Tools/ci/build_windows.ps1` (Game-Target) | Exit 0, `Result: Succeeded` |
| `test_quality.ps1 -Filter Pax.Campaign.Audio` | 11/11 bestanden, 0 fehlgeschlagen |
| `test_quality.ps1 -Filter Pax.Campaign.Feedback.Audio` | 7/7 bestanden, 0 fehlgeschlagen |
| `test_quality.ps1 -Filter Pax.Campaign.Feedback.Impact` | 4/4 bestanden, 0 fehlgeschlagen (schwer/leicht, Komfort, Pool, Persistenz) |
| `test_quality.ps1 -Filter Pax.Campaign.Feedback.Visual` | 11/11 bestanden, 0 fehlgeschlagen |
| `test_quality.ps1 -Filter Pax.Campaign.Visual` | 60/60 bestanden, 0 fehlgeschlagen (inkl. Haptik-Enum-Familie) |
| `test_quality.ps1 -Filter Pax.Campaign.UI` | 61/61 bestanden, 0 fehlgeschlagen; davon `Pax.Campaign.UI.TacticClashCopy` 1/1 und `Pax.Campaign.UI.CombatImpactOptions` 1/1 |
| `test_quality.ps1 -Filter Pax.Battle` | 12/12 bestanden, 0 fehlgeschlagen |
| `audit_audio.ps1` | Exit 0, 48/48 existieren, laden, nicht stumm |
| Fehlfall `S_RoundStart.uasset` entfernt | Exit 1, Cue `RoundStart` genannt, danach byte-identisch zurückgelegt |
| Python `Tools.tests.test_audio_cue_table` | 14/14 OK |
| Python Stage-/Public-Cook-Suiten (Audio-, Meshy-, Title-VFX-Roster) | 56/56 OK, inkl. aktualisierter 45-/48-Cue-Roster |
| Generator `--verify-only` | 12/12 additive Cues OK |
| `run_tactic_balance.ps1` A und B | beide Exit 0; vier Artefakte byte-identisch; `pass=true`, `audit.pass=true`, Matrix-Fingerprint `11796223242539511027` |
| Echte Geräteprobe `test_audio_device.ps1` | Exit 0; **27/27** Cues mit aktivem, spielendem `UAudioComponent` nach Audio-Fence und zwei Frames; die elf neuen Combat-/Report-Cues zusätzlich auf ihrem deklarierten Bus (sieben SFX, vier Report); Gerät 1, AudioMixer, 48 kHz; acht vorbereitete Stimmen, Pool wiederverwendet |

Der Kampagnen-Clash-Bridge-Lauf verwendete denselben Editor-Build: `Pax.Campaign.UI` 60/60 und `Pax.Campaign.Audio` 11/11, jeweils Exit 0. Der nachfolgende P1-Impact-Lauf verwendete den finalen Editor-Build (Exit 0) und meldete `Pax.Campaign.Feedback.Impact` 4/4, `Pax.Campaign.Feedback.Visual` 11/11, `Pax.Campaign.UI` 61/61 und `Pax.Campaign.Audio` 11/11. Der Impact-Test prüft explizit, dass der StateHash durch die Präsentation unverändert bleibt und die Simulation während eines gehaltenen Präsentationsframes weiter tickt. Es wurden keine Balance-, Simulations- oder Determinismusdateien geändert. Die Balance-Matrix und ihre Audit-Flags wurden durch die Audioarbeit nicht verändert. Die beiden Balance-Läufe verwenden 3 Replikate × 200 Seeds × alle Profile/Rassenpaare; die vier Ausgabedateien sind zwischen A und B byte-identisch.

## Verifikationslauf vom 01.12.2026

| Prüfung | Ergebnis |
|---|---|
| Editor-Build (UBT, `PaxAeternaEditor Win64 Development`) | Exit 0, `Result: Succeeded` |
| Fokussierte Automation `Pax.Campaign.Feedback.Audio` | 13/13 Success, 0 Fehler, inkl. `Pax.Campaign.Feedback.Audio.CombatAndReportCoverage` (`Saved/Automation/CombatAudioFocus/index.json`) |
| Fokussierte Automation `Pax.Campaign.Visual.TelemetryAudioHooks` | 1/1 Success, 0 Fehler (`Saved/Automation/CombatAudioVisualHook/index.json`) |
| Fokussierte Automation `Pax.Campaign.Feedback.UI.ActualBattleReportRouting` | 1/1 Success, 0 Fehler; reale Report-UI löst Open/Page/Reveal/Close aus (`Saved/Automation/CombatAudioReportRouting/index.json`) |
| Volle Suite | 391 Success, 0 Warnungen, 0 Fehler, 0 nicht ausgeführt (`Saved/Automation/FullSuite-CombatAudio/index.json`) |
| Quell-/Waveform- und Unreal-Loader-Audit | 63/63 Cues, 63/63 Pakete, 63/63 nicht still; `AUDIO CUE AUDIT PASS` (`Saved/QualityUpgrade/combat-audio-audit-final.log`) |
| Studio-Import | 63 SoundWaves importiert und verifiziert (`Saved/QualityUpgrade/combat-audio-import/import-receipt.json`) |
| Python-Cue-Tabelle | 19/19 OK, inkl. Manifest-/Runtime-/Import-/Stage-Roster und elf Combat-/Report-Cues |
| `git diff --check` | Exit 0 |

## Verifikationslauf Conductor/Mix (01.12.2026)

| Prüfung | Ergebnis |
|---|---|
| Editor-Build (UBT, `PaxAeternaEditor Win64 Development`) | Exit 0, `Result: Succeeded` (`Saved/Logs/FinalBuild.log`) |
| Volle Automation-Suite | **396/396 Success**, 0 Warnungen, 0 Fehler, 0 nicht ausgeführt (`Saved/Automation/FullSuite-Final2/index.json`) |
| Conductor-Capture | 646 Entscheidungen, 364 Emissionen, 8/8 kritische Cues, **0 Critical Dropouts**, 8 benannte Verdrängungen (`Saved/Automation/AudioConductorCapture/conductor-capture.json`) |
| Gerenderter Capture | −18.002 LUFS, −1.179 dBTP, 9.119 dB Duck-Tiefe, Dichte 8 global / 5 WeaponFire, alle Bus-Peaks und -Loudness im Fenster (`Docs/quality/audio-capture/capture-report.json`) |
| Capture-WAV | 60.00 s, 48 kHz, stereo, 11 MB (lokale Validierungsdatei, nicht im Quell-Repository) |
| Mix-Assets | 63 Cues geroutet, Master + fünf Busse mit DSP (`Saved/QualityUpgrade/audio-mix/build-receipt.json`) |
| Quell-/Waveform-Audit | `AUDIO CUE AUDIT PASS cues=63 referenced=63 packages=63 nonSilent=63` (`Saved/Logs/AudioAuditFinal.log`) |
| Unreal-Loader-Audit | 63/63 Cues existieren, laden und sind nicht still (`Saved/QualityUpgrade/audio-audit-conductor/index.json`) |
| Python Audio-Tests | 26/26 OK (`Saved/Logs/AudioPythonTests.log`) |
| `git diff --check` | Exit 0 |

Der Capture-Test läuft im Editor mit `-NullRHI -NoSound` und schreibt den JSON-Stream; der Renderer rekonstruiert daraus die hörbare Summe mit denselben Bus-/DSP-Parametern. Das ist kein OS-Loopback-Mitschnitt. Die Messwerte belegen die Entscheidungen, Pegel, Dichte, Ducking und kritische Abdeckung; eine menschliche Hörprüfung bleibt ausdrücklich offen.

## In-Gefechts-Klang-Erweiterung (01.12.2026)

Drei zuvor stumme Ereignisse besitzen jetzt eigene, prozedurale Signaturen:
`Miss` (0.240 s), `ShieldAdaptation` (0.620 s) und `AmmoLow` (0.360 s). Der
Manifeststand wächst dadurch auf **66 Clips / 21.184.680 Bytes**. Die zentrale
Zuordnung `EPaxCombatAudioEvent` → `EPaxAudioCue` steht in
`PaxGameAudioSubsystem.h/.cpp`; der Conductor verwirft identische
Cue/Action/Schiff-Anfragen innerhalb eines Batches und zählt sie als
`Deduplicated`. Unterschiedliche Schiffe bleiben getrennte Anfragen und
unterliegen weiterhin den Familien- und Global-Dichte-Obergrenzen.

| Prüfung | Ergebnis |
|---|---|
| Editor-Build (UBT, `PaxAeternaEditor Win64 Development`) | Exit 0, `Result: Succeeded` |
| Studio-Import | 66/66 SoundWaves importiert und verifiziert (`Saved/Automation/StudioAudioImport-20261201/receipt.json`) |
| Finaler Quell-/Loader-Audit 1.0.2 | **66/66 Cues** vorhanden, geladen und nicht still (`Saved/Automation/AudioAudit-Release-1.0.2-66cues/index.json`) |
| Finaler Geräte-Audit 1.0.2 | **66/66 Runtime-Cues** einzeln auf dem echten Gerät nachgewiesen: 61 Ein-Schüsse mit aktiver Wiedergabe, 5 Loops mit 2,5 s Sustain; 66/66 SoundWaves geladen, 8 vorbereitete Stimmen, ein Component-Slot seriell wiederverwendet (`Saved/Automation/AudioDevice-Release-1.0.2-66cues.json`) |
| Python-Cue-Tabelle | 19/19 OK, inkl. Manifest-/Runtime-/Import-/Stage-Roster und vierzehn Combat-/Report-Cues |
| Fokussierte Automation `Pax.Campaign.Feedback.Audio` | 20/20 Success, 0 Fehler; inkl. `EventCueTable`, `ConductorDedupe` und `CombatAndReportCoverage` (`Saved/Automation/InCombatAudioSuite-20261201/index.json`) |
| Fokussierte Automation `Pax.Campaign.Visual.Telemetry` | 2/2 Success, 0 Fehler; inkl. `TelemetryThresholdHooks` (`Saved/Automation/InCombatTelemetry-20261201b/index.json`) |
| Fokussierte Automation `Pax.Campaign.Visual.MissAudio` | 1/1 Success, 0 Fehler (`Saved/Automation/InCombatMiss-20261201/index.json`) |
| `git diff --check` | Exit 0 |

Der finale Geräte-Audit für den 66-Cue-Stand wurde am 01.12.2026 ausgeführt.
Das Probe-Roster umfasst jetzt **alle 66 Runtime-Cues**: **61 Ein-Schüsse**
mit aktiver, spielender Komponente und authored Dauer sowie **fünf Loops**
(`QuietSpace`, `CombatSpace`, `TitleSpace`, `MusicGalaxy`, `MusicTension`), die
jeweils **2,5 Sekunden** auf dem echten Gerät aktiv blieben und als
`sustainedPlaybackVerified` ausgewiesen sind. Der Lauf meldet `valid=true`,
Gerät 1, 48 kHz, **66/66 abgeschlossene Cues**, **66/66 geladene SoundWaves**,
8 vorbereitete Stimmen und eine seriell wiederverwendete Component. Es gibt
keinen `10000`-s-Dauerwert; der Report führt für jeden Cue die authored Dauer
(0,045 s bis 20,0 s) und den Loop-Status. Der separate Quell-/Loader-Audit
bestätigt alle **66/66** Packages als vorhanden, ladbar und nicht still.
Während des Probe-Laufs werden reguläre Spiel-Cues unterdrückt, damit sie den
Sustain-Loop nicht aus dem gemeinsamen SFX-Budget verdrängen; dieser Pfad ist
nur mit `-PaxAudioDeviceAudit` aktiv. Der Geräte-Audit wurde mit dem
Editor-Runtime ausgeführt (`shipping=false`, `requiresCookedData=false`); ein
Shipping-/Cooked-Gerätebeweis ist damit nicht behauptet. Die menschliche
Hörprüfung bleibt offen (`humanHearingVerified=false`) und ist Teil des
Playtest-Bogens.

## Geräteprobe-Zwischenstand 27 Cues (01.12.2026)

Dieser Abschnitt dokumentiert den Zwischenstand vor der 66-Cue-Erweiterung.
Der damalige Harness führte die bisherigen 16 Cues unverändert weiter und
ergänzte elf Cues in dieser Reihenfolge:

`ShieldRecharge`, `DotTick`, `EmptyMagazine`, `CrewLoss`, `MoraleShift`,
`BattleVictory`, `BattleDefeat` (jeweils SFX) sowie `ReportOpen`,
`ReportPage`, `ReportReveal`, `ReportClose` (jeweils Report).

Jeder Cue-Eintrag trägt `cueName`, `expectedBus`, `busMatches` und pro Voice den
tatsächlichen `bus`. `test_audio_device.ps1` verlangte für die elf neuen Cues
genau eine aktive, spielende Stimme auf dem deklarierten Bus; die bestehenden
16 Cues und der `-TitleCombat`-Modus blieben unverändert. Der Lauf verwendete
aut acht wiederverwendete Stimmen und ein isoliertes `-UserDir`.

Historischer Verifikationslauf am 01.12.2026 (27-Cue-Roster): Editor-Build
`Succeeded`; echte Geräteprobe **27/27** mit Gerät 1 und 48 kHz; `ShieldRecharge`/`DotTick`/`EmptyMagazine`/
`CrewLoss`/`MoraleShift`/`BattleVictory`/`BattleDefeat` auf **SFX** und
`ReportOpen`/`ReportPage`/`ReportReveal`/`ReportClose` auf **Report**;
`-DisableAudio` meldet 27 angeforderte, 0 abgeschlossene Cues;
`-TitleCombat` bleibt bei 3/3. Fokussierte Automation:
`Pax.Campaign.Audio` 11/11, `Pax.Campaign.Feedback.Audio` 18/18.

## Grenzen

- Der Quell-/Loader-Audit beweist Existenz, Ladbarkeit und nicht-stille Wellenform, nicht dass ein Mensch den Klang als gut oder ausreichend laut empfindet.
- Die echte Geräteprobe deckt **alle 66 Runtime-Cues** ab: 61 Ein-Schüsse (einschließlich der drei Titelgefechts-Cues) und fünf Loops. Die fünf Loops werden nicht mehr nur über den Loader, sondern mit **2,5 Sekunden** anhaltender Gerätewiedergabe und `sustainedPlaybackVerified` belegt. `-TitleCombat` bleibt als separater 3-Cue-Subset-Modus erhalten und ist keine zusätzliche Abdeckung.
- Die Geräteprobe senkt nur Master/UI/SFX/Notifications ab; die Musikgruppe bleibt auf dem Benutzerwert. Die Report-Cues werden auf dem Report-Bus beobachtet, aber nicht zusätzlich abgesenkt. Das ist eine dokumentierte Grenze des Probeformats und keine Aussage über das Mischsystem.
- `humanHearingVerified` bleibt im Gerätebericht `false`. Es gab weder Mikrofon- noch OS-Loopback- noch menschliche Abnahme.
- `-nosound`-Tests und der Loader-Audit öffnen kein Audiogerät. Die echte Geräteprobe lief separat mit einem isolierten `-UserDir`.
- Der Build verwendet `Saved/UnrealBuildTool/BuildConfiguration.xml` mit `bUseUnityBuild=false`, weil bestehende, nicht geänderte Test-/Game-Dateien kollidierende anonyme Namespaces enthalten. Das ist eine lokale Build-Konfiguration, keine Gameplay- oder Audioänderung.
- Es wurde nichts committet oder gepusht.
