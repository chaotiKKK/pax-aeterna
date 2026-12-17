# Spezifikationsabgleich und Abnahmetests — 17.12.2026

Bezug: `Docs/Pax-Aeterna-Spezifikation.md`. Umgesetzt und geprüft wurden die Pakete, die ohne neue Spielmechanik, ohne Android-Gerät und ohne manuelle Sichtprüfung automatisiert belegbar sind. Nicht umgesetzte oder nicht automatisierbare Spezifikationsziele stehen unten ausdrücklich als offen.

## Umgesetzt

### Kamera und Eingabe: Edge-Scrolling

- `APaxGalaxyPlayerController` berechnet die Randzone deterministisch: 8 px, 500 px/s, auf PC aktiv, auf Android über `PLATFORM_ANDROID` abgeschaltet. UI, Touch, gehaltene Mausdrag-Gesten und inaktive App sperren das Edge-Scrolling.
- Die Galaxiekarte bewegt das Ziel entlang der tatsächlichen Kamera-Rechts- und -Vorwärtsrichtung; die Neigung wird mit `sin(|Pitch|)` verrechnet, damit die Bildschirmbewegung bei 1080p unabhängig von der Bildrate 500 px/s entspricht.
- Die taktische Ansicht nutzt denselben Pixelvertrag über `APaxCampaignVisualsActor::BattlePanWorldFromPixels` und `PanBattlePixels`.
- Ein Schalter „Kanten-Scrollen“ in den Optionen schaltet das Edge-Scrolling auf dem PC ein und aus; der PC-Standard ist aktiv, Android bleibt fest aus. Die Einstellung wird in den GameUserSettings gespeichert. Die reine Plattformregel `APaxGalaxyPlayerController::ResolveEdgeScrollEnabled(bAndroid, bPreference)` hält Android unabhängig von der gespeicherten Einstellung fest aus.

### Simulation: 10-Hz-Tick

- `FPaxCampaign::TickSeconds` ist `0,10 s` (`TickRateHz = 10`); alle expliziten Echtzeit- und Minutenkonstanten wurden auf 10 Hz skaliert, ohne ihre simulierte Dauer zu ändern: Planetenlandung und Wirtschaftsperiode 50 Ticks (5 s), FreePort-Kontakt 800 Ticks (80 s), Angebots-/Vertragsdauern 4000/6000 Ticks, Liefer-/Volumenperioden 600/200 Ticks, Raid-Verzögerung/Frist 1200/450 Ticks, Frontier-Öffnung/Dauer 1500/4500 Ticks, Bergungsforschung 1800 Ticks (180 s), AI-Pfade 1500/12000 Ticks, Fähigkeitsperiode 50 Ticks, Orbit-Feuerschutz/Bombardement 30/40 Ticks.
- Wirtschaft und Forschung bleiben zeitlich konsistent: Deposits nutzen Divisor 60000 (Minute = 600 Ticks), Bevölkerungswachstum 600000, Verlust-/Alterungsperioden 6000/360000 Ticks, Nachschub bleibt bei einem Sekundentakt (`Tick % 10`) mit unveränderten Raten; Forschung rechnet mit dem 4-Hz-zu-10-Hz-Faktor `2/5` pro Tick (gleiche Arbeit pro Minute). Codec-Grenzen für Arbeitsreste wurden auf 60000/600000 angepasst.
- Physikalische Welt: astronomische Epoche nutzt `Tick / 10` und `Tick % 10`; Eskort-Raten normieren auf `/10`. Individualisierte Gefechtsrunden bleiben tick-basiert (Balance/Tests); die Obergrenze ist neu `MaxBattleDurationTicks = 3000` (300 s) mit dem expliziten Endgrund `Timeout`.

### Kamera: Zoom, Fokus und Drag/Pinch-Normierung

- `UPaxOrbitCameraComponent`: Zoomfaktor-Modell mit Basisabstand, Start 1,0×, absolute Klemmung exakt 0,5×–4× für `ZoomByRatio`, `SmoothZoom` und Pinch; `Zoom(Delta)` bleibt für Bestands-Kalibrierung unverändert. Battle-Kamera (`APaxCampaignVisualsActor`) hat dasselbe 0,5×–4×-Modell über `GetBattleZoomScale`, `ZoomBattle`, `ZoomBattleByRatio` und setzt die Basis bei `SetBattleView`, Rahmen, Kameraflug-Ende und Test-Setter neu.
- Fokus-Übergänge (`TransitionTo`, `FocusSelectedSystem`, `FocusCampaignPlanet`, Holo-Presets) dauern 0,25 s mit quadratischem Ease-Out `A = 1 − (1 − T)²`; das Ziel ist nach 0,25 s mittig, die Geschwindigkeit fällt monoton. Der Galaxie-Überblick bleibt sofort.
- Drag/Pan: `ApplyPanPixels`/`ApplyDragPanPixels` rechnen Bildschirm-Pixel bei 1080p 1:1 in Kamerabewegung um (Grab-Semantik), `GetMouseAxisPixels` entfernt die UPlayerInput-Sensitivität (0,07). Ein 1-s-Drag mit 600 px/s bewegt die Karte 600 px; MMB-Pan und Battle-Pan nutzen denselben Vertrag. Touch-Drag startet bei 12 px (`FPaxTouchCommandGesture`; `FPaxContextGesture` bleibt für den Hologramm-Vertrag bei 6 px).
- Pinch ist 1:1: `ZoomByRatio(Distance / LastTwoFingerDistance)` verdoppelt bei verdoppeltem Fingerabstand den Zoomfaktor (Galaxie und Battle).

### Automatische Gefechtsauflösung

- Neuer Befehl `EPaxCampaignCommandKind::AutoResolve` (`BattleId`, Wire-Adapter mit eigener Validierung) und APIs `CanAutoResolveBattle`/`AutoResolveBattle`: Eine Kopie der Kampagne simuliert das Zielgefecht mit denselben Formeln/Seed bis zum Ende oder höchstens 3000 Ticks. Nur Teilnehmer-Schiffszustände, Gefechtsstatus/Sieger und der Bericht werden in den realen Zustand übertragen; der reale Tick bleibt unverändert (Auflösung innerhalb eines Ticks). Schussjournal bleibt real, Bericht wird über `FinishCombatFeedback` abgeschlossen; Events (`BattleEnded`, `ShipDestroyed`, `FlagshipLost`) werden zeitlich korrekt am aktuellen Tick erzeugt.
- Automatischer Timeout beendet hängende Gefechte in `AdvanceExpandedBattles` und im Legacy-Pfad nach 3000 Ticks (300 s) mit deterministischem Sieger nach Reststärke und Endgrund `Timeout`; `FinishCombatFeedback` überschreibt diesen Grund nicht. `AutoResolve` löst auch einen Stalemate-Fall innerhalb desselben Realticks mit demselben Timeout-Ergebnis auf. Die Auflösung ist ein reiner Domain-Befehl und öffnet keinen taktischen Ansichtsmodus.
- Spielerbedienung: Der laufende Gefechtsbildschirm zeigt „Auto-Auflösung“ neben „Zur Galaxie“; die Flottenansicht bietet „Gefecht automatisch auflösen“ direkt bei einem beteiligten Schiff. Beide Wege fragen über den Bestätigungsdialog nach, senden den autoritativen `AutoResolve`-Befehl, schließen innerhalb eines Ticks ab, nennen Sieg/Niederlage/Unentschieden in der Statuszeile und kehren zur Galaxiekarte zurück, ohne in den taktischen Modus zu wechseln. Der Bericht erscheint als Ereignis mit „Bericht öffnen“; die Ereigniskarte öffnet die eingefrorene Gefechtsberichtsansicht.

### Speicherstände

- Neuer Test `Pax.Spec.Save.EnvelopeAcceptance`: 100 zufällige Zustände (Seed, Systemzahl 8/16/32, Tempo 1/2/4, Spielzeit, Pause) werden gespeichert, unabhängig geladen und über Hash, Tempo, Pause und Sub-Tick-Zeit verglichen.
- Zusätzlich geprüft: identische Bytes aus einem zweiten Verzeichnis (plattformneutraler Container ohne absolute Pfade), abgeschnittener Stand, reiner 40-Byte-Kopf, beschädigte Prüfsumme und fremdes Format. Jede Ablehnung lässt den laufenden Zustand unverändert und setzt eine lesbare Fehlermeldung.

### Pause und Gefecht

- Neuer Test `Pax.Spec.Battle.PauseAndDuration`: 5 s Pause frieren Tick und vollständigen Gefechtszustand ein. Nach Fortsetzen erreicht der Lauf denselben Zustand wie eine nicht pausierte Kontrolle mit gleichem Seed. Das reale Gefecht endet mit Bericht nach 28 Ticks = 2,8 s und damit innerhalb der 300-s-Grenze. Sieger, End-Tick und Nachkampagnen-Hash stimmen zwischen Pause- und Kontrolllauf überein.

### Monetarisierung

- Neuer Audit-Test `Pax.Spec.Monetization.BaseContentNoDlcCoupling` durchsucht 51 JSON-Dateien, 6 INI-Dateien und 292 Quell-/Header-Dateien aus `PaxSim`, `PaxGame` und `PaxNet` nach DLC-, Lootbox-, Pay-to-Win-, Microtransaction- und Entitlement-Kennungen: 0 Treffer. Die Basiskataloge für Technologien, Gebäude und Rümpfe sind vorhanden.
- Die Kauf-Tests M1, M2, M4 und M7 bleiben offen, weil das Spiel kein DLC-/Store-System mit Kaufprofilen besitzt. Der Audit sichert die Daten- und Code-Abgrenzung (M3/M5/M6/M8) gegen spätere Kopplung ab.

## Prüfungen am 17.12.2026

- Release-Build `PaxAeterna Win64 Shipping`: **Succeeded** (`Project/Binaries/Win64/PaxAeterna-Win64-Shipping.exe`, 170.381.824 Bytes, 17.12.2026 09:07, Exit 0).
- Editor-Build `PaxAeternaEditor Win64 Development`: **Succeeded**.
- `Pax.Spec`: **11/11 Success, 0 Fehler, 0 NotRun** (alle Pakete inklusive neuer Belege):
  - Tick-Rate: 10 Hz, `TickSeconds 0,10 s`; 1,0 s = 10 Ticks, 0,3 s = 3 Ticks; max. Gefechtsdauer 3000 Ticks = 300,0 s.
  - Kamera-Zoom: Orbit Start 1,00×, Pinch ×2 → 2,00× / 30000 cm, Klemmung [0,50×, 4,00×] = 120000..15000 cm; Battle Start 1,00×, Klemmung [0,50×, 4,00×].
  - Fokus-Ease-Out: Dauer 0,25 s; X nach 0,05 s 1440,0 / 4000,0 (36 %); nach 0,25 s zentriert; Geschwindigkeit monoton fallend.
  - Eingabe-Norm: Touch-Drag-Schwelle 12,0 px; 1 s Drag mit 600 px/s → 600,00 px Kartenbewegung; Pixel-Pan 600 px → 600,00 px; Pinch-Abstand ×2 → Zoom 2,00× / 30000 cm.
  - Auto-Resolve: 0 reale Ticks; skriptgesteuerter Lauf 28 Ticks = 2,8 s; Sieger 1 vs. 1; Hüllenschaden 190 vs. 190 (0 % Abweichung); Timeout 3000 Ticks = 300,0 s mit Grund `Timeout`, Auto-Resolve und Normallauf wählen denselben Sieger.
  - Edge-Scroll-Option (`Pax.Spec.UI.EdgeScrollOption`): echter Optionsknopf schaltet die gespeicherte Einstellung um, PC folgt an/aus, der Schalter speichert und zeigt „an“/„aus“; die Plattformregel hält Android auch bei aktiver Einstellung fest aus.
  - Auto-Resolve-Oberfläche (`Pax.Spec.UI.AutoResolve`): echte Knöpfe in Gefechtsbildschirm und Flottenansicht, Bestätigung erforderlich, kein Abschluss vor der Bestätigung, Bericht nach Bestätigung, gleicher Tick, Rückkehr zur Galaxiekarte, Ereigniskarte „Bericht öffnen“ öffnet die Gefechtsberichtsansicht.
  - Gefechtsdauer Pause/Kontrolle: **28 Ticks = 2,8 s**.
  - Speichern p95: **5,19 ms**, Maximum **7,82 ms** (Grenze 2000 ms).
  - Monetarisierungs-Audit: **0 verbotene Kennungen** (51 JSON, 6 INI, 292 Quell-/Header-Dateien).
- `Pax.Campaign.Session` (Session/Speichern): **8/8 Success**.
- `Pax.Campaign.UI.CompactBattleOrders`: **1/1 Success**; `Pax.Campaign.UI.OptionsRetainToggles`: **1/1 Success** (nach der UI-Erweiterung erneut grün).
- `Pax.Interaction.Navigation`: **4/4 Success**.
- `Pax.Campaign.Input` (Eingabe): **23/23 Success**.
- `Pax.Campaign.Hologram` (inkl. `CameraFlight`): **8/8 Success**.
- Zusätzlich: `Pax.Camera.Orbit` **1/1**, `Pax.Campaign.Network.ExpandedCommandWire` **1/1**, `Pax.Campaign.Visual.CollisionStability` **1/1** Success.

Die Tests liefen auf Windows (Editor, offscreen). Der Release-Build kompiliert als Shipping-Binary; die Spielgefühl-Parameter und die UI-Abläufe werden über denselben Quellstand im Editor mit echten Widgets, Kamerakomponenten und projizierten Kamerawerten bei 1920 × 1080 geprüft. Ein manueller Klick im laufenden Shipping-Spiel, eine manuelle Sichtprüfung der Kamera und ein Android-Build fanden nicht statt.

### TP-01-Baseline

- Siehe [2026-12-17-tp01-baseline.md](2026-12-17-tp01-baseline.md) für Suite-Inventur, Scope-Liste, Messpunkte und Messwerte.
- Native Automation `Pax` gesamt: **427/427 Success, 0 Fail, 0 NotRun** (inklusive 6 neuer `Pax.Spec.TP01.*`-Tests und 100-Speicherstände-Nachweis).
- Gemessene Windows-Werte: Eingabe p95 1,41 ms, UI-Auswahl/Order p95 4,46 ms, Frame-Arbeitslast p95 0,018 ms, Speichern p95 3,15 ms / max 6,23 ms; 1.000 Ticks hashgleich. Android-Werte sind Plattformvertrag, kein Gerätenachweis.

## Offene Spezifikationslücken

- **Lokalisierung und Barrierefreiheit:** Oberflächentexte sind überwiegend fest deutsch; englische Sprachdateien, Schlüsselprüfung und Textskalierung 100/125/150 % fehlen. Bestehende Komfort-Schalter für Shake und Hitstop sind vorhanden und getestet.
- **Monetarisierung:** M1/M2/M4/M7 setzen ein DLC-/Kaufprofil voraus, das es nicht gibt.
- **Plattformnachweise:** Android-APK, physisches Android-Gerät, 60-Minuten-Dauerlauf, Speicherleckmessung sowie Performance-p95 auf beiden Plattformen wurden nicht durchgeführt. Die Android-SDK-Prüfung meldet auf diesem Host weiterhin `INVALID r27c`.
- **Manuelle Abnahme:** Sichtprüfung der Kamera-/Eingabe-Normwerte und der automatischen Gefechtsauflösung im laufenden Shipping-Spiel wurde nicht durchgeführt. Die Bedienabläufe (Auto-Auflösung aus Gefecht und Flotte inklusive Bestätigung, Bericht und Rückkehr, Options-Schalter) sind über native Widget-Tests mit den echten Ansichten und Knöpfen geprüft, nicht per Hand geklickt. Android ist nicht gebaut oder auf einem Gerät geprüft; die feste Abschaltung ist über die Plattformregel getestet.
