# Controller und lokaler Koop Implementation Plan

> **For agentic workers:** Use the current supervised subagents for input/UI, local-coop runtime and camera/readability. Work task-by-task and keep one Unreal validation process at a time.

**Goal:** Mindestens zwei unabhängige Controller bedienen sämtliche Menüs und die Kampagne sowie zwei eigene Schiffe im lokalen Survival-Koop.

**Architecture:** Eine Geräteebene vor Slate unterscheidet `FInputDeviceId` und bindet zwei logische Sitze. Zwei echte lokale Survival-Controller behalten die bestehende Authority-Prüfung; ein gemeinsames HUD trennt UI-Fokus und persönlichen Shop-Besitzer. Die Kamera verwendet den tatsächlichen LocalPlayer-Projektionspfad und umfasst beide lokalen Schiffe.

**Tech Stack:** UE5.8.3, C++, Slate/UMG, EnhancedInput/Plattform-Gamepad-Ereignisse, Windows und Android.

**Spec:** `Docs/superpowers/specs/2026-11-25-controller-local-coop-design.md`

## Global Constraints

- Kanonisches Projekt `C:/PaxAeterna`, Build- und Testausgaben `C:/PaxBuilds`; keine aktive Abhängigkeit von F.
- Mindestens zwei gleichzeitige Geräte, auch bei gemeinsamem Plattformnutzer.
- Sector Survival: zwei eigene Schiffe, eine gemeinsame Arena, eigene Käufe und Bereitschaft.
- Kampagne: gemeinsames Imperium, bestehende Auswahl-/Befehlsregeln.
- Kein OS-Pairing, kein globales Device-Remapping, keine Treiberinstallation.
- Native und Paketprüfungen unterscheiden simulierte Ereignisse von echter Hardware; Hardware vorerst zurückgestellt.
- Sichtbare Tests nur rechts; bei dem derzeit einzigen Display gilt die autorisierte Ausnahme 960×540 rechts auf dem Hauptbildschirm.
- Bestehende Saves und Profile schützen, Gast nicht doppelt in das primäre Profil buchen.

## Task 1: Gerätezuordnung und Eingaberoute

**Owner:** jump_preview

**Files:** neue `PaxGamepadSubsystem.h/.cpp`, neuer nativer Routingtest, bestehende Kampagnen-Inputadapter.

**Interfaces:** `UPaxGamepadSubsystem::RouteAnalogEvent`, `RouteButtonEvent`, `PublishSurvivalInput`, `GetSeatInput`, `GetActiveMenuSeat`, `GetAssignedSeatCount`, `GetConnectedSeatCount`. Sitze sind 1-basiert.

- [ ] Tests für zwei IDs desselben Nutzers, gegensinnige Sticks, Release/Disconnect und Wiederverbinden zuerst schreiben und ausführen.
- [ ] Registrierten `IInputProcessor`, Deadzones und Geräte-/Sitzzuordnung implementieren.
- [ ] Die normale Tastatur-/Maus-/Touch-Bedienung beibehalten.

## Task 2: Vollständige UI- und Kampagnenbedienung

**Owner:** jump_preview

**Files:** AppShell, Forschungsgraph, Kampagnen-Controller/Input, neue Controller-Texteingabe und Hinweise.

- [ ] Reale Fokusnavigation, A/Bestätigen, B/Zurück mit vorhandener Popup-/Modal-Reihenfolge testen.
- [ ] Auswahl und Kontextbefehle auf Karten durch bestehende erlaubte Pfade auslösen.
- [ ] Forschungsknoten tatsächlich wählen, Graph verschieben/zoomen und gesperrte Zustände korrekt anzeigen.
- [ ] Seed, Suche, Schiffsnamen und LAN-Adresse über Controller-Texteingabe bearbeiten.
- [ ] Beide Controller mit einheitlichen, aktuellen Bedienhinweisen prüfen.

## Task 3: Zwei lokale Survival-Spieler

**Owner:** salvage_domain

**Files:** neuer `UPaxLocalCoopSubsystem`, Survival-GameMode/Controller/Menu/Widget und neue Local-Coop-Tests.

**Interfaces:** `UPaxLocalCoopSubsystem::{EnterArena,GetSeatController,GetActiveMenuSeat,SetActiveMenuSeat,SetSharedMenuOpen,EndSession}`. Controller: `SetControllerDeviceInput`, `ReleaseControllerDeviceInput`, `HandleControllerMenuButton`.

- [ ] Echte zwei LocalPlayers und Controller im Fixture erzeugen; unabhängige Eingaben zuerst als fehlend nachweisen.
- [ ] Expliziten `SurvivalCouchPlayers=2`-Start mit Gast-Archetyp, zwei Registrierungen und einem HUD ergänzen.
- [ ] Gemeinsamen Fokus von persönlichem Shop-Besitzer trennen; Käufe/Ready mit echten IDs prüfen.
- [ ] Pausegate für beide lokalen Controller gemeinsam öffnen/schließen; Disconnect ausschließlich pro Gerät neutralisieren.
- [ ] Gastwahl temporär halten, primäre Profilbuchung genau einmal, Rückkehr und LocalPlayer-Abbau prüfen.

## Task 4: Kamera und Lesbarkeit

**Owner:** battle_legibility_test_owner

**Files:** Survival-Pawn/Visuals, Szenendiagnostik und echte LocalPlayer-Projektionsregressionen.

- [ ] Bestehenden schwarzen Rand im echten Ortho-Projektionspfad als RED nachweisen.
- [ ] Manuelle Ortho-Planes und sichtbare eigene/gegnerische Kennzeichnung implementieren.
- [ ] Gemeinsame Kamera um beide lokalen Schiffe erweitern; Arena-Rand und Seitenverhältnisse mit tatsächlicher Projektion prüfen.
- [ ] Bestehende kanonische Schiffe, Reaktoren und Waffen beibehalten; keine Ersatz-Geometrie zur Fehlerkaschierung.

## Task 5: Abnahme und Lieferung

**Owner:** root

- [ ] Gesamten nativen Regressionenumfang mit den neuen Controller-/Koop-Fällen ausführen.
- [ ] Reale Source-Aufnahmen aller drei Schiffsstile, beider Menüdesigns, Pausenmenü und lokalem Koop prüfen.
- [ ] Frischen öffentlichen Windows-/Android-Kandidaten bauen und in beiden Paketen die Eingabe- und Multiplayerpfade prüfen.
- [ ] Vollständigen 24-Wellen-Shipping-Lauf, Performance und Archivintegrität nachweisen.
- [ ] GitHub-Paar veröffentlichen; APK danach wie autorisiert im eigenen WhatsApp-Chat liefern.
- [ ] Nicht durchgeführte physische Controller-/Android-/WLAN-Prüfungen ausdrücklich getrennt dokumentieren.
