# Astrolabium – native Kampagnenoberfläche

Der freigegebene Ausbau verwendet eine eigene Sternkarten-Instrumentensprache. Das wiedererkennbare Motiv ist ein asymmetrisches Astrolabium mit Umlaufbahnen, Sternverbindungen und einer zurückhaltenden Koordinatenskala. Die Karte bleibt der ruhige Mittelpunkt; das Instrument erscheint im Titel und als kleine Bereichsmarke. Keine Weboberfläche und keine extern installierten Schriften.

## Gestaltungswerte

| Rolle | sRGB | Verwendung |
|---|---|---|
| Obsidian | `#07111F` | ruhiger Grund |
| Stahl | `#172B3D` | Bedienelemente und Kontextflächen |
| Elfenbein | `#E9E2CF` | Haupttext und Titel |
| Cyan | `#69D6E7` | Navigation, Auswahl, Tastaturfokus |
| Amber | `#D5AC62` | Forschung, Bau und bestätigende Aktionen |
| Korall | `#D47C76` | Gegner und destruktive Aktionen |

Titel und große Bereichsnamen nutzen die vorhandene Engine-Schrift in Light; Body und Daten Regular, Aktionen und aktive Navigation Bold. Leseskala: Titel 64, Abschnitt 25, Body 16, Daten 14. Fließtexte umbrechen; kurze Knopftexte bleiben einzeilig mit vollständigem Tooltip. Fokus, Hover und gedrückter Zustand bleiben sichtbar unterscheidbar. Bedienelemente verwenden eigene Slate-Brushes und Zeichenelemente, keine grauen Standardknöpfe.

## Anordnung bei 1920×1080

```text
Titel:  ┌──────────────────────────────────────────────────────┐
        │ Marke / Sternpanorama          Menüblock             │
        │ PAX AETERNA                    Fortsetzen / Neu       │
        │ Astrolabium                    Laden / Speichern     │
        │ kurze Einleitung               LAN / Optionen / Ende │
        └──────────────────────────────────────────────────────┘

Spiel:  ┌──── kompakte Ressourcen · Spielzeit · Pause · Tempo ───┐
        │ Nav │                                               │
        │     │ ruhige 3D-Mitte                Kontext          │
        │     │                               / Inspector      │
        │     │                                               │
        ├─────┴──── echte Auswahl / Flottengruppen 1–9 ─────────┤
        └────────────── verständlicher Status ──────────────────┘
```

Die Titelseite scrollt nicht als Ganzes. Lange Listen und Datenbereiche besitzen begrenzte eigene Scrollbereiche. Die Spielnavigation liegt vertikal links. Weltansichten erhalten eine freie Mitte; Forschung und Schiffsentwurf dürfen den Arbeitsbereich ausfüllen. Keine Kartenbedienung durch tatsächliche Panels oder Modals hindurch.

## Forschung

Drei Spalten: Bereich/Linie/Suche/Status, kurze Projektliste, ausgewähltes Detail. Voraussetzungen sind anklickbar. Kosten, tatsächliche FP/min, Projektfortschritt, ETA und Freischaltungen stammen aus der Domain. Ein Wechsel hält bereits geleistete Arbeit fest. Fortschrittsaktualisierungen ersetzen weder Suchfeld noch Projektliste. Legacy-Spielstände zeigen ihre bisherigen neun Projekte.

## Integration und Abnahme

Bestehende Routen, Befehle und Autoritätsprüfungen bleiben verbindlich. Drei Schiffsstile werden über `Setup.VisualStyle` ausgewählt, sobald der Domainvertrag publiziert ist. Flottengruppen, Taktik und Orbitverteidigung werden an echte Domain-/Controller-Befehle angeschlossen, keine erfundenen Verfügbarkeiten.

Native Prüfungen arrangieren den tatsächlichen Slate-Baum bei Full HD und prüfen Titelaktionen, sichtbare Arbeitsflächen sowie eine freie Kartenmitte. Weitere Prüfungen durchlaufen echte Forschungs-/Flottenbefehle. Root führt sämtliche Engine-Builds und die sichtbare Abnahme auf dem rechten Monitor aus. Ein Quellstand gilt erst nach diesen Läufen als geprüft.
