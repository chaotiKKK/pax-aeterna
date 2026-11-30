# Chromatische Sternenkonsole — einheitliche Oberfläche

## Auftrag und Architektur

Der Nutzer beauftragt den vollständigen Umbau aller vorhandenen Spielseiten auf ein durchgängiges farbiges, leicht pixeliges, animiertes und flüssiges Design. Die Referenz liegt unter `C:/Users/HP/.codex/attachments/b62ea263-fec9-4ba2-8284-530057e993d4/image-1.png`. Dies ist eine gemeinsame Designsystem-Änderung mit Migration der bestehenden Seiten, keine neue unabhängige Oberfläche. Die ausdrückliche Umsetzung und fortlaufende Zielverfolgung sind autorisiert; Routine-Designentscheidungen werden anhand dieses Briefs getroffen.

Die vorhandene UMG-/Slate-Architektur bleibt: `FPaxUiTheme` liefert Tokens und Control-Stile, `UPaxHullPanel`/`UPaxShellActionButton` zeichnen ursprüngliche geometrische Rahmen, Seiten behalten ihren Zustand und Besitzregeln. Die alte Demo-Stilbibliothek delegiert an dieselbe Basis. Keine Änderungen am Kampagnen-Saveformat oder am Simulationsprotokoll für rein visuelle Wünsche.

## Visuelles System

- Basisfarben: Weltraumblau `#0B1022`, Instrumentviolett `#1B2140`, Eistext `#ECF4FF`, Cyan `#39D5FF`, Violett `#B58BFF`, Gold `#FFD166`. Semantische Ergänzung: Mint für Erfolg/Bereitschaft, Korall für Gefahr/Unruhe. Ressourcen und Weltarten erhalten unterscheidbare feste Farben, zugleich Icon/Label/Wert.
- Zwei gespeicherte Paletten verwenden dieselben Proportionen, Pixelkanten, Controls und Zustände. Keine Seite behält den alten losgelösten Stil.
- Präzise abgestufte Ecken, kleine ursprüngliche Pixelzeichen, klarer innerer Rand, sparsame Metall-/Rasterstruktur. Keine Vollbild-Scanline, kein Flimmern und keine permanent blinkenden Beschriftungen.
- Display: vorhandene kräftige schmale Schrift mit bewusster Laufweite; Fließtext: lesbare Engine-Schrift; Zahlen: Mono. Pixelcharakter entsteht vor allem durch Rahmen, Symbole und segmentierte Anzeigen. Deutsche Zeichen bleiben vollständig lesbar.
- Dunkle Hintergründe sichern den Kontrast zu den kräftigen Akzenten. Disabled ist sichtbar unterscheidbar; Auswahl, Fokus und Hover funktionieren auch ohne alleinige Farberkennung.
- 4-Pixel-Raster; übliche Controls mindestens32px auf Desktop und44px in berührungsorientierten Layouts. Titel-, Ressourcen-, Navigations- und Kontextleisten sollen möglichst viel nutzbare Kartenfläche lassen.

## Bewegung und flüssige Zustände

- Hover/Fokus120–180ms, Seiten-/Overlay-Einblendung etwa160ms, Fortschrittswertausgleich etwa180–240ms. Nur Farbe/Opacity und eng begrenzte dekorative Elemente animieren; Schaltflächen-Hitboxen bewegen sich nicht.
- `GetReducedMenuMotion` schaltet dekorative Übergänge unmittelbar auf den Endzustand. Keine neue unabhängige Einstellung.
- Nur tatsächlich veränderte Werte aktualisieren. Widget-Identität, Fokus, Scrollposition, aktiver Pilot, Auswahl und offene Dropdowns über Zeit-/Netzwerkupdates erhalten.
- Keine aktiven Timer für ruhende Panels und keine dauerhaft volatile gesamte Oberfläche. Neue Geometrie bleibt begrenzt, keine per-frame Asset-Ladevorgänge.

## Vollständiger Umfang

Alle Seiten und Zustände aus `findings.md` gehören zur Migration: Intro/Titel, neues Spiel mit drei Rassen/Eigenkreation, Speicherplätze, LAN/Multiplayer, Optionen, Galaxie/System/Planeten, Forschung, planetare Werft/Designer/Refit, Flotte/Gruppen/Orbitverteidigung, Kampf/Geleitschutz/Bericht/Ergebnis, Reich/Diplomatie/Fähigkeiten, Bergung/Startziele, sämtliche Bestätigungen/Dropdowns/Controller-Tastatur sowie Survival-Einstieg, Solo/LAN/Couch, HUD, Shop/Build, Pause und Ergebnis. Mitgelieferte ältere Demo-Bedienelemente verwenden ebenfalls dieselbe Basis.

## Technische Abnahme

Tatsächlicher frischer C-Build; Native-Regression zu Bedienung, Fokus, Retention, Layout, semantischen Zuständen, reduziertem Motion-Modus und stabiler Geometrie. Reale Renderaufnahmen beider Paletten bei1920×1080,1280×720 und kompaktem960×540. Android-Ansicht zusätzlich gegen dieselbe signierte Release-APK prüfen. Screenshot-Erzeugung allein genügt nicht: jedes erfasste Bild wird visuell geprüft.

Windows-GameInput mit dem nun angeschlossenen Gerät gesondert abnehmen. PnP-Erkennung ist kein Beleg für echte Stick-/Buttonereignisse. Zweite lokale Geräte-ID, reale zwei LocalPlayers, Besitz-/Kauf-/Ready-/Pause-Prüfungen und Kameratiefen werden weiterhin in der Engine geprüft; simulierte und physische Nachweise klar unterscheiden.

Bestehende Benchmark-/Soak-Szenarien für Planet, Karten und Survival vor/nach den relevanten Änderungen verwenden. Keine Erfolgsaussage aufgrund bloß geringerem Quellcodeaufwand. Abschließend dieselben fertigen Windows-/Android-Pakete für Crossplay, vollständigen Lauf, Archive und vereinbarte Veröffentlichung verwenden. Schutz vorhandener Spielstände/Profile und Android-App-ID nachweisen.
