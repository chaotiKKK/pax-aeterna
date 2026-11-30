# Forschungskatalog für ein Pax-Imperia-Remake

Datengetriebener Katalog für Forschung, Gebäude und Schiffsklassen eines 4X-Remakes im Stil von
*Pax Imperia*. Umfang: **238 Forschungsprojekte** in 39 Linien, **138 Gebäude** auf drei Ebenen und
**26 Schiffsklassen** – rund das Dreifache des Originals.

## Loslegen

```
node tools/generate-docs.mjs    # validiert data/*.json und erzeugt design/01–03
```

Es werden keine Abhängigkeiten benötigt, nur Node ≥ 18.

## Inhalt

| Datei | Inhalt |
|---|---|
| `design/00_ueberblick.md` | System, Kostenformeln, Konterlogik, Einbau ins Spielprojekt |
| `design/01_forschungsbaum.md` | alle 238 Projekte nach Bereich und Linie |
| `design/02_gebaeude.md` | planetare, orbitale und Systemgebäude |
| `design/03_schiffe.md` | Schiffsklassen mit Slots, Kosten und Tech-Voraussetzung |
| `design/04_budget.md` | Kampfbudget: Schadensleiter, Familienfaktoren, Verteidigungsformel |
| `data/balance.json` | Kostenkurven und Bereichsfaktoren |
| `data/meta.json` | Titel und Reihenfolge der Bereiche und Linien |
| `data/research.json` | Forschungsdaten (Quelle der Wahrheit) |
| `data/buildings.json` | Gebäudedaten |
| `data/ships.json` | Schiffsdaten |
| `data/stats.json` | Vokabular der Wirkungs-Schlüssel (Label, Art: `abs`/`pct`/`flag`, `ueberLinien`: `summe`/`maximum`) |
| `data/budget.json` | Kampfbudget als Zielwerte für die Engine |
| `tools/generate-docs.mjs` | Validierung und Markdown-Generator |

Die Markdown-Dateien `01`–`03` sind generiert. Änderungen gehören in `data/`, danach neu generieren.
