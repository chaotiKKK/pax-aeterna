# Forschungskatalog für ein Pax-Imperia-Remake

Datengetriebener Katalog für Forschung, Gebäude und Schiffsklassen eines 4X-Remakes im Stil von
*Pax Imperia*. Umfang: **270 Forschungsprojekte** in 43 Linien, **147 Gebäude** auf drei Ebenen,
**57 Schiffsklassen** und **16 Module**.

Drei Rassen teilen sich das Fundament, nicht die Waffen: Jede besitzt drei eigene Waffenlinien, einen
eigenen Forschungsweg und drei eigene Gebäude. Terranisch schießt mit Kinetik, Torpedos und Bombern,
Organisch mit Plasma, Ion und Schwärmen, Kristallin mit Laser, Maser und Graviton. Was die eine
erforscht, kann die andere nicht erforschen.

## Loslegen

```
node tools/generate-docs.mjs            # validiert data/*.json und erzeugt design/01–07
node tools/generate-docs.mjs --check    # prüft nur, ob design/ aktuell ist (Exit 1, wenn nicht)
```

Es werden keine Abhängigkeiten benötigt, nur Node ≥ 18.

## Inhalt

| Datei | Inhalt |
|---|---|
| `design/00_ueberblick.md` | System, Kostenformeln, Konterlogik, Einbau ins Spielprojekt |
| `design/01_forschungsbaum.md` | alle 270 Projekte nach Bereich und Linie, Waffenlinien mit Rasse |
| `design/02_gebaeude.md` | planetare, orbitale und Systemgebäude, Rassengebäude markiert |
| `design/03_schiffe.md` | Schiffsklassen mit Slots, Kosten und Tech-Voraussetzung |
| `design/04_budget.md` | Kampfbudget: Schadensleiter, Familienfaktoren, Verteidigungsformel |
| `design/05_module.md` | Modulkatalog, Preisregel, Masse und Geschwindigkeit, Rassen-TTK |
| `design/06_wirtschaft.md` | Unterhalt gegen Baukosten, Summe der Gebäudewirkungen |
| `design/07_rassen.md` | die drei Bauweisen im Vergleich: Waffen, Weg, Gebäude, Balance |

## Daten

| Datei | Inhalt |
|---|---|
| `data/research.json` | Forschungsdaten (Quelle der Wahrheit) |
| `data/buildings.json` | Gebäudedaten |
| `data/ships.json` | Schiffsdaten, je Klasse mit `race` |
| `data/races.json` | Rassenprofile mit `profil`, `zweig`, `stats` und gewollter Balance-Abweichung (`balance`) |
| `data/modules.json` | Module: Slots, Kosten und Masse je Waffe, Schild und Modul |
| `data/budget.json` | Kampfbudget als Zielwerte für die Engine, inklusive Rassen-TTK, Balance-Bändern (`rassenBalance`) und Prüfschwellen (`pruefungen`) |
| `data/balance.json` | Kostenkurven, Bereichsfaktoren, Preis- und Masseregel |
| `data/meta.json` | Bereiche, Linien (mit `race` bei Rassenlinien), Schiffsrollen |
| `data/stats.json` | Vokabular der Wirkungs-Schlüssel (Label, Art: `abs`/`pct`/`flag`, `ueberLinien`: `summe`/`maximum`) |
| `data/ids.lock.json` | eingefrorene IDs – Umbenennungen brechen den Lauf ab |
| `tools/generate-docs.mjs` | Validierung und Markdown-Generator |

Die Markdown-Dateien `01`–`07` sind generiert. Änderungen gehören in `data/`, danach neu generieren.
Die Modulpreise stehen nicht frei im Datensatz: `balance.json` hält mit `modulRegel` und
`masseGewicht` die beiden Formeln, gegen die der Generator jedes Waffenmodul und jede Traglast prüft.
Die Rassentrennung prüft er ebenfalls: fremde Technik in einem Schiff, eine fehlende Rolle oder ein
vierter Waffenweg brechen den Lauf ab.

Die Balance-Bänder der Rassen sind nicht im Code festgeschrieben, sondern stehen in
`budget.json → rassenBalance` (`luft`, `wege`, `ttkToleranz`). Die gewollte Abweichung jeder Rasse
steht als Zahl samt Begründung in `races.json → balance`; `luft` ist der Abstand, den die Messung
dazu haben darf – in beide Richtungen, ohne zweite Grenze. Der Lauf gibt beides aus:
`Rassenbalance  TER +2 % (dok. +2 %) · … · Toleranz ±8 Punkte`.
