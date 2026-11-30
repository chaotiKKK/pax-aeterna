# Sector Survival Implementation Plan

**Goal:** Einen eigenständigen, kooperativen Arena-Modus über das Pax-Hauptmenü spielbar machen und als geprüftes Windows-/Android-Paar veröffentlichen.

**Architecture:** Eine deterministische PaxSim-Domäne besitzt den Lauf. Ein eigenständiger Unreal-GameMode und replizierter GameState verbinden Eingabe, HUD und Präsentation. Das GameInstance-Profil koppelt Freischaltungen an Kampagnenforschung.

**Tech Stack:** Unreal 5.8.3, C++20, UMG/Slate, Niagara, Blender, PCM-Audio, Windows Shipping, signierte Android-APK.

**Spec:** `Docs/superpowers/specs/2026-11-25-sector-survival-design.md`

## Constraints

- Bereits versiegelte 0.6.8-Pakete unabhängig fertig prüfen und veröffentlichen.
- Keine fremden Prozesse beenden und keine fremden Änderungen überschreiben.
- Keine sichtbaren Tests außerhalb des rechten Monitors.
- Eigene Assets und dokumentierte zulässige Quellen verwenden.
- 24 Wellen, 30 Archetypen, 15 Waffen, 210 Ausrüstungsdefinitionen, sechs Waffenplätze.
- Listen-Server-Koop, getrennte persönliche Shops, synchrone Bereitschaft.

## 1. Simulationskern

- [ ] `Source/PaxSim/FPaxSectorSurvival.h/.cpp` und Katalog sowie separate Tests in `Tools/cmake/PaxSectorSurvivalTest` erstellen.
- [ ] Vor Implementierung Tests für reale Welle-Shop-Welle, ungültige Käufe, getrennte Spieler und feste Laufgrenzen schreiben.
- [ ] Mit eigenem CMake-Build prüfen, anschließend vollständige Läufe mit mehreren Builds und Seeds messen.
- [ ] Katalog und technische Obergrenzen gegen Spezifikation prüfen.

## 2. Unreal-Koop

- [ ] Neue `PaxSectorSurvivalTypes`, GameState, GameMode, PlayerController und Visuals erstellen.
- [ ] Tests `Pax.Survival.Runtime.InputOwnershipAndSequence` und `LobbyAndFixedClock` ausführen.
- [ ] Controller liest `UPaxPlayerProfileSubsystem`, registriert Archetyp und übermittelt begrenzte Sequenzen.
- [ ] GameState repliziert Domänenzustand, HUD liest `GetSurvivalState`, Aktionen gehen über `SubmitAction`.
- [ ] Paket-Testdriver für zwei Teilnehmer mit vollständiger erster Welle, persönlichen Käufen und nächstem Wellenstart ausführen.

## 3. Profil und UI

- [ ] `PaxPlayerProfileSubsystem` mit begrenztem, prüfsummengeschütztem Dateiformat und atomarem Schreiben erstellen.
- [ ] Profiltests für Initialwerte, Persistenz, ungültige Daten und Freischaltungen ohne Stat-Boni ausführen.
- [ ] `PaxSectorSurvivalWidget` mit stabilem HUD, persönlichen Angeboten und sechs Waffenplätzen erstellen.
- [ ] Titelmenü um Modusauswahl, Rassenauswahl, Solo, LAN-Host und LAN-Beitritt ergänzen.
- [ ] Navigation, Tastatur, Touch und erneuter Lauf tatsächlich prüfen.

## 4. Eigene Präsentation

- [ ] Blender-Generator, Unreal-Importer, Manifest und Assetresolver erstellen.
- [ ] Drei Rigs mit Animationen, sieben Gegner, fünfzehn Waffen und sechs Requisiten importieren.
- [ ] Dreißig eigene Feuer-/Trefferklänge und echte Niagara-Effekte mit begrenzten Pools prüfen.
- [ ] Arena-Map mit eigenem Licht, Bühne und GameMode speichern, lokale Testbilder und Laufzeitmessung auswerten.

## 5. Integration und Veröffentlichung

- [ ] Module, Cooking, Public-Asset-Admission und Version erst nach Abschluss 0.6.8 aktualisieren.
- [ ] Frischen Editorbuild und vollständige native/portable Regressionen ausführen.
- [ ] Windows-/Android-Paar bauen, Archive, Signaturen und Inhalte prüfen.
- [ ] Tatsächliche Pakete im Einzelspieler und Zwei-Spieler-Koop prüfen, Game-Feel-Beobachtungen dokumentieren.
- [ ] GitHub-Release mit beiden Spieldateien und überprüften offiziellen Digests veröffentlichen.
