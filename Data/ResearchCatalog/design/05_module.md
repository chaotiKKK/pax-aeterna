# Module, Preise und Rassen-TTK

> Automatisch erzeugt aus `data/modules.json, data/balance.json und data/budget.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Module liegen zwischen Forschung und Rumpf: Die Forschung liefert den Stufenwert, das Modul kostet Slots, Credits und Masse. Der Modulpreis wächst mit der Stufe um 1,21. Masse zählt gegen die Traglast des Rumpfs (`masse` in `data/ships.json`, Richtwert 2,5 je Slot) – schwere Module kosten Platz, nicht nur Geld.

## Katalog

| Modul | Art | Rasse | Familie | Slots | Masse | Kosten (Stufe 1) | FP je Slot | Beschreibung |
|---|---|---|---|---:|---:|---:|---:|---|
| **Lasermodul** | waffe | KRI | laser | 1 | 1 | 145 | 145 | Reichweite 4, keine Durchdringung. |
| **Masermodul** | waffe | KRI | maser | 1 | 1 | 115 | 115 | Trefferchance und Systemausfall statt Härte. |
| **Kinetikmodul** | waffe | TER | kinetik | 1 | 3 | 145 | 145 | Schwere Munition, Reichweite 1. |
| **Plasmamodul** | waffe | ORG | plasma | 1 | 2 | 120 | 120 | Nachschaden über zwei Runden. |
| **Ionenmodul** | waffe | ORG | ion | 1 | 1 | 45 | 45 | Schwacher Schaden, Wirkung über Systeme. |
| **Gravitonwerfer** | waffe | KRI | graviton | 3 | 4 | 180 | 60 | Ignoriert Panzerung, erst ab Stufe 5. |
| **Torpedorampe** | waffe | TER | torpedo | 2 | 2 | 360 | 180 | Mehrere Treffer pro Runde, anfällig für Punktverteidigung. |
| **Jägerbucht** | waffe | ORG | jaeger | 2 | 1 | 105 | 53 | Trägt eine Staffel, startet und landet. |
| **Bomberbucht** | waffe | TER | bomber | 2 | 2 | 195 | 98 | Staffel gegen Großschiffe. |
| **Deflektoremitter** | schild | — | deflektor | 1 | 2 | 140 | 140 | Schildstärke nach erforschter Deflektorstufe. |
| **Planetarschild** | schild | — | planetar | 4 | 6 | 400 | 100 | Nur auf Planeten und Stationen sinnvoll. |
| **Panzerplatte** | modul | — | panzerung | 1 | 3 | 100 | 100 | Panzerungspunkte, schwer und billig. |
| **Antriebsring** | modul | — | antrieb | 1 | 2 | 130 | 130 | Geschwindigkeit je Runde. |
| **Reaktorkern** | modul | — | reaktor | 1 | 2 | 110 | 110 | Energie für Waffen und Schilde. |
| **Sensorphalanx** | modul | — | sensoren | 1 | 1 | 90 | 90 | Sichtweite und Trefferchance. |
| **Spezialbucht** | modul | — | spezial | 1 | 1 | 150 | 150 | Platz für Tarnung, Minen, Kommandotechnik. |

## Preisregel

Der Modulpreis ist gerechnet, nicht gewählt: `kosten = Schaden(Stufe 1) / 0,32 × (1 + 0,05 × (Reichweite − 1))`. Der Aufschlag bezahlt Reichweite, der Familienfaktor geht über den Schaden ein. Damit liegt jede Familie bei rund 320 Schaden je 1.000 FP, abzüglich des Reichweitenaufschlags – Laser zahlt für vier Bänder, Kinetik für eines. Der Generator prüft jedes Waffenmodul gegen diese Formel.

## Schaden je 1.000 FP

Schaden pro Runde geteilt durch Modulkosten der Stufe, ohne Salven und Nachschaden. Hohe Stufen sind je Credit teurer: Sie sparen Slots, nicht Geld.

| Familie | St. 1 | St. 2 | St. 3 | St. 4 | St. 5 | St. 6 | St. 7 | St. 8 | St. 9 | St. 10 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **laser** | 276 | 263 | 262 | 263 | 261 | 264 | 266 | 269 | 274 | 275 |
| **maser** | 296 | 279 | 275 | 278 | 281 | 281 | 286 | 289 | 292 | 294 |
| **kinetik** | 317 | 302 | 301 | 302 | 300 | 304 | 306 | 309 | 315 | 316 |
| **plasma** | 300 | 286 | 283 | 280 | 286 | 287 | 290 | 293 | 298 | 299 |
| **ion** | 311 | 293 | 296 | 293 | 298 | 301 | 302 | 305 | 311 | 309 |
| **graviton** | 278 | 261 | 259 | 262 | 263 | 266 | 268 | 270 | 276 | 276 |
| **torpedo** | 144 | 137 | 136 | 136 | 137 | 138 | 139 | 141 | 143 | 144 |
| **jaeger** | 305 | 294 | 284 | 290 | 288 | 293 | 293 | 296 | 303 | 302 |
| **bomber** | 308 | 294 | 289 | 291 | 289 | 294 | 298 | 300 | 305 | 306 |

## Preis je Slot der Rümpfe

| Rasse | billigster je Slot | teuerster je Slot |
|---|---:|---:|
| **Terranisch** | 75 | 2000 |
| **Organisch gewachsen** | 70 | 1750 |
| **Kristallin** | 100 | 2045 |

## Masse und Geschwindigkeit

Masse ist keine Deko: Die effektive Geschwindigkeit sinkt mit der Beladung, `speed_eff = speed × (1 − 0,4 × Masse / Traglast)`. Voll beladen bleiben also 60 % der Nenngeschwindigkeit, halb beladen 80 %. Schwere Module wie Kinetik (3) und Graviton (4) kosten damit Tempo, leichte wie Laser und Ion (1) nicht.

| Rumpf | Slots | Speed | Traglast | Speed voll | Speed halb |
|---|---:|---:|---:|---:|---:|
| **Urkristall** | 42 | 2 | 107 | 1,2 | 1,6 |
| **Mobile Festung** | 40 | 2 | 102 | 1,2 | 1,6 |
| **Dreadnought** | 32 | 3 | 82 | 1,8 | 2,4 |
| **Monolith** | 28 | 2 | 72 | 1,2 | 1,6 |
| **Leviathan** | 26 | 3 | 67 | 1,8 | 2,4 |
| **Weltkörper** | 26 | 3 | 67 | 1,8 | 2,4 |
| **Singularitätskristall** | 22 | 2 | 57 | 1,2 | 1,6 |
| **Titan** | 20 | 3 | 52 | 1,8 | 2,4 |
| **Superwaffe** | 20 | 3 | 52 | 1,8 | 2,4 |
| **Weltfresser** | 20 | 3 | 52 | 1,8 | 2,4 |
| **Kristallkathedrale** | 18 | 3 | 47 | 1,8 | 2,4 |
| **Schlachtschiff** | 16 | 4 | 42 | 2,4 | 3,2 |
| **Lebensraum** | 16 | 4 | 42 | 2,4 | 3,2 |
| **Schwerer Kreuzer** | 12 | 5 | 32 | 3,0 | 4,0 |
| **Träger** | 12 | 4 | 32 | 2,4 | 3,2 |
| **Herzschiff** | 12 | 4 | 32 | 2,4 | 3,2 |
| **Mutterschiff** | 12 | 4 | 32 | 2,4 | 3,2 |
| **Schwarmkuppel** | 12 | 3 | 32 | 1,8 | 2,4 |

## Rassen-TTK

Referenz: Stufe 8, 13 Waffenmodule, Trefferquote 75 %. Die Ziel-TTK steht in `data/budget.json` (`rassenZielTtk`); gerechnet wird mit Hülle, Panzerung und Schild der Referenzstufe und den Rassenwerten aus `data/races.json`. Die Schildregeneration ist nicht enthalten – echte Gefechte dauern bei Kristallin etwas länger.

| Rasse | Hülle | Schild | Panzerung reduziert | TTK | Ziel |
|---|---:|---:|---:|---:|---:|
| **Terranisch** | 4200 | 1600 | 37 % | 6 | 6 |
| **Organisch gewachsen** | 4620 | 960 | 19 % | 5 | 5 |
| **Kristallin** | 4620 | 1920 | 43 % | 7 | 7 |
