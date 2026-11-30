# Pax Imperia Remake – Forschungs- & Baukatalog

Dieses Dokument beschreibt das System hinter dem Katalog. Die eigentlichen Inhalte stehen in
`01_forschungsbaum.md`, `02_gebaeude.md` und `03_schiffe.md` und werden aus den JSON-Dateien in
`data/` generiert.

## 1. Aufbau

```
data/balance.json    Kostenkurven, Stufenleiter, Bereichsfaktoren
data/meta.json       Reihenfolge und Titel der Bereiche und Linien
data/research.json   alle Forschungsprojekte
data/buildings.json  planetare, orbitale und Systemgebäude
data/ships.json      Schiffsklassen
data/stats.json      Vokabular der Wirkungs-Schlüssel (Label, Art)
data/budget.json     Kampfbudget: Schadensleiter, Familienfaktoren, Formelkonstanten
data/races.json      Rassenprofile: terranisch, organisch gewachsen, kristallin
data/modules.json    Module mit Slots, Kosten und Masse
data/ids.lock.json   eingefrorene IDs für Spielstand-Kompatibilität
tools/generate-docs.mjs  Validierung + Markdown-Generierung
```

`data/*.json` ist die einzige Quelle der Wahrheit. Wer Werte ändert, ändert sie dort und lässt die
Dokumentation neu erzeugen:

```
node tools/generate-docs.mjs
```

Das Skript bricht mit Exit-Code 1 ab, wenn IDs doppelt sind, ein Bereich oder eine Linie fehlt,
ein Pflichtfeld leer ist, eine Stufe außerhalb des erlaubten Bereichs liegt, eine Voraussetzung
nicht existiert, sich ein Zyklus bildet oder ein Schadens-, Schild-, Hüllen- oder Ertragswert
innerhalb einer Linie mit steigender Stufe fällt. Verdächtiges, aber nicht Ungültiges – etwa eine
Voraussetzung mit höherer Stufe als das Projekt – erscheint als Hinweis, ohne abzubrechen.

## 2. Forschungslogik

Jedes Projekt hat eine **Stufe (1–10)** und gehört zu einer **Linie**. Voraussetzung ist immer das
vorherige Projekt derselben Linie – nicht zwingend Stufe − 1, damit Linien mit Stufenlücken
(3/5/7/9) trotzdem eine geschlossene Kette bilden. Zusätzliche Abhängigkeiten stehen im Feld `req`. Dadurch
entsteht ein DAG, in dem jede Linie für sich hochläuft, aber Querverbindungen den Fortschritt
bremsen:

- Laser der Stufe 4 braucht Schildtechnik 3 (Frequenzmodulation) – Waffen und Schutz entwickeln sich
  gemeinsam.
- Überlichtantrieb 2 braucht Reaktor 2 – Raumfahrt ist eine Energiefrage.
- Sprungtore (Antrieb 6) brauchen Schlachtschiffhülle und Supraleiter.
- Foldspace (Antrieb 8) braucht bewusste KI und Reaktor 7 – Energie, nicht Waffenkunde.
- Planetenzerstörer (Stufe 9) braucht Foldspace und Hülle 9 – die Waffe braucht einen Rumpf, der sie trägt.
- Punktverteidigung 2 braucht Sensoren 2, Punktverteidigung 6 braucht Feuerleitung 5 – Abwehr ist
  Zielerfassung, keine Waffenkunde.
- Bombardement 3 braucht Module 2 – die Aufhängung ist die halbe Waffe.

Querkanten führen nie in eine Rassenlinie, sondern immer in gemeinsame Technik. Was nur eine
Bauweise erforschen kann, taugt nicht als gemeinsame Voraussetzung – der Baum wäre für die anderen
zwei Rassen zu. Der Generator prüft das für jedes Projekt.

Diese Querkanten sind der eigentliche Innovationsdruck: Wer nur eine Linie erforscht, bleibt an
Stufe 4–6 hängen.

## 3. Kosten und Fortschritt

<!-- generiert:kosten -->
```
Kosten(Stufe, Bereich) = 40 × 2,1^(Stufe-1) × Bereichsfaktor   (gerundet auf 5)
```

| Stufe | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| Faktor | 1 | 2,1 | 4,4 | 9,3 | 19,4 | 40,8 | 85,8 | 180 | 378 | 794 |
| Kosten (Faktor 1,0) | 40 | 85 | 175 | 370 | 780 | 1.635 | 3.430 | 7.205 | 15.130 | 31.770 |

`forschung` der Gebäude ist in **FP pro Minute** angegeben (`forschungEinheit` in `data/balance.json`).

Bereichsfaktoren: Waffen 1,00 · Schilde 1,05 · Konstruktion 1,10 · Antrieb 1,15 · Energie 0,90 · Elektronik 0,95 · Industrie 0,95 · Biologie 0,90 · Sozial 0,85 · Rassenwege 1,00.

> Automatisch erzeugt aus `data/balance.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

<!-- /generiert:kosten -->

Forschungspunkte kommen aus Laboren; wie viel ein Labor liefert, steht als `forschung` im
Gebäudedatensatz. Die Punkte werden auf **ein Projekt** konzentriert.
Wer breit forscht, verliert gegen jemanden, der eine Linie durchzieht.

<!-- generiert:zeit -->
**Zeitgefühl:** Das Spiel läuft in Echtzeit, Zeiten stehen deshalb in Minuten und Stunden. Alle Zahlen hier sind **kumuliert**: die Summe der Projekte von Stufe 1 bis zur genannten Stufe, nicht der Preis des teuersten Einzelprojekts. Eine Waffenlinie bis Stufe 8 kostet so 13.720 FP – mit einem Startlabor (10 FP/min) 22,9 Stunden, mit zehn Laboren (100 FP/min) 2,3 Stunden, mit zehn Forschungszentren (250 FP/min) 55 Minuten.

Eine Linie taugt deshalb nicht als Maßstab für das Endgame: Der ganze Waffenzweig – alle Linien der Waffentechnik bis Stufe 8 – kostet kumuliert **127.195 FP**, also 21,2 Stunden bei 100 FP/min und 8,5 Stunden bei 250 FP/min. Wer oben ankommen will, forscht quer durch die Bereiche; der komplette Baum kostet 478.900 FP.

Die Spanne ist so groß, weil die Kosten je Stufe um 2,1 wachsen, die Laborproduktion aber nur linear: Wer seine Labore aufrüstet, verkürzt die Forschungszeit im selben Verhältnis.

> Automatisch erzeugt aus `data/balance.json, data/research.json und data/buildings.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

<!-- /generiert:zeit -->

## 4. Die zehn Bereiche

| Bereich | Linien | Rolle im Spiel |
|---|---|---|
| Energie | Reaktoren, Energieverteilung | Gatekeeper für fast alles |
| Antrieb | Unterlicht, Überlicht, Manöver | Karte, Reichweite, Initiative |
| Konstruktion | Hüllen, Panzerung, Module | Schiffsgröße und Standvermögen |
| Waffen | 9 Linien, je drei pro Rasse | Der eigentliche Wettrüstungskern; keine Linie gehört zwei Rassen |
| Schilde | Deflektor, planetar, Tarnung, PD | Kontert Waffen, ermöglicht Überleben |
| Elektronik | Sensor, Feuerleitung, ECM, Spionage, KI, Funk | Multiplikatoren statt Rohwerte |
| Industrie | Bergbau, Fertigung, Material, Logistik | Wirtschaftliche Basis |
| Biologie | Bevölkerung, Terraforming, Medizin, Psyche | Expansion und Stabilität |
| Sozial | Verwaltung, Wirtschaft, Diplomatie, Militär | Reichsgröße und Politik |

Die Aufteilung folgt dem Original (Pax Imperia trennte Waffen, Schilde, Antrieb und Konstruktion),
verdoppelt aber jede Linie auf 6–10 Stufen und ergänzt die Bereiche, die im Original nur über
Gebäude abgebildet waren.

## 5. Waffen-Rock-Paper-Scissors

Damit neun Waffenlinien nicht beliebig werden, gilt eine feste Konterstruktur:

- **Laser / Maser** – hohe Reichweite, schwach gegen Schilde mit Frequenzmodulation.
- **Kinetik** – ignoriert einen Teil der Schilde, schwach gegen Ausweichen.
- **Torpedos** – höchster Schaden, werden von Punktverteidigung abgefangen.
- **Plasma** – Nachschaden über Runden, schwach gegen Ablative Panzerung.
- **Ionen/EMP** – wenig Rohschaden, deaktiviert Systeme, stark gegen Schildlastige Flotten.
- **Gravitation** – ignoriert Panzerung vollständig, erst ab Stufe 5 verfügbar.
- **Jäger/Drohnen** – umgehen Reichweiten, abhängig vom Träger.
- **Bombardement** – greift Planeten an, nicht Schiffe.
- **Maser** – Mittelweg aus Reichweite und Feuerrate, Konter gegen Jäger.

Jede Flotte sollte daher mindestens zwei Waffenlinien führen; eine Monokultur ist im Lategame
schlagbar.

Die Zahlen hinter diesen Kontern stehen in `04_budget.md`: eine gemeinsame Schadensleiter von 40
(Stufe 1) bis 221 (Stufe 10) SP pro Runde und Modul, Familienfaktoren zwischen 0,35 und 1,5 sowie
die Formel, mit der Schild, Panzerung und Hülle zusammenwirken.

## 6. Gebäude

Drei Ebenen, wie im Original:

- **Planetar** (`pb_*`): Wirtschaft, Wohnraum, Forschung, Truppen, planetare Verteidigung.
- **Orbital** (`ob_*`): Werften, Docks, Plattformen, Sensoren, Handel, Habitate.
- **System** (`sb_*`): systemweite Boni – Verteidigungsnetz, Dyson-Ring, Sprungtore, Logistik.

Baukosten folgen einem gemeinsamen Preisraster `[100, 250, 600, 1400, 3200, 7500, 18000]`,
Unterhalt `[1, 3, 6, 12, 25, 55, 120]`. Die Stufe eines Gebäudes ist reiner Preisfaktor; sie sagt
nichts über die Stufe der benötigten Forschung aus. Großbauten stehen auf der obersten Stufe:
Sprungtor und Mobilwerft 7.500, Tor-Netzwerk und Dyson-Ring 18.000.

Jedes Gebäude hängt an genau einem Forschungsprojekt. Damit ist der Ausbau immer eine Folge der
Forschung – kein Gebäude ist von Runde 1 an verfügbar.

## 7. Schiffsklassen

`data/ships.json` enthält die Rümpfe aller drei Bauweisen, von der Sonde bis zum Urkristall. Die
Klassen sind keine festen Einheiten, sondern **Rümpfe**: `slots` gibt an, wie viele Module (Waffe,
Schild, Panzerung, Antrieb, Spezial) der Spieler einbaut. Die Forschung liefert die Module, der Rumpf
nur die Größe.

Größenleiter: S (2) → M (4) → L (6) → XL (9) → XXL (12) → XXXL (16) → 4X (20) → 5X (26) → 6X (32) →
7X (40).

### 7.1 Die drei Bauweisen

<!-- generiert:rassen -->
Jede Schiffsklasse gehört einer von drei Bauweisen. Die Listen sind Alternativen, keine Addition: Ein Reich spielt eine Rasse, und jede deckt dieselben Rollen ab (Aufklärung, Jäger, Eskorte, Linie, Träger, Kapital, Zivil, Support, Spezial).

| Bauweise | Klassen | Waffenlinien | Rassenwerte |
|---|---:|---|---|
| **Terranisch** (TER) | 26 | kinetik, torpedo, bomber | — die Basis |
| **Organisch gewachsen** (ORG) | 16 | plasma, ion, jaeger | Hüllenstärke +10 % · Schildstärke -40 % · Panzerungsbonus -60 % · Heilung (Runden) 1 |
| **Kristallin** (KRI) | 15 | laser, maser, graviton | Hüllenstärke +10 % · Schildstärke +20 % · Panzerungsbonus +30 % · Schildregeneration +10 % · Geschwindigkeit -1 |

> Automatisch erzeugt aus `data/races.json und data/ships.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

<!-- /generiert:rassen -->

Die organische Linie baut ihre Rümpfe aus Biologie (`bio_bevoelkerung`, `bio_medizin`), die
kristalline bleibt bei Konstruktion (`kon_huelle`).

Gemeinsam ist allen drei Rassen nur das **Fundament**: Hülle, Panzerung, Schilde, Antrieb, Energie,
Elektronik, Industrie, Biologie, Soziales. Getrennt ist alles, was schießt – je drei Waffenlinien
gehören genau einer Bauweise, dazu kommt ein eigener Forschungsweg (`serie`, `brut`, `resonanz`)
und drei eigene Gebäude. Ein terranisches Schiff verlangt deshalb nie eine kristalline Technik; der
Generator prüft diese Regel für jedes Schiff und jedes Gebäude. Der Vergleich der drei Profile steht
in `design/07_rassen.md`.

## 8. Einbau ins Spielprojekt

Die JSON-Dateien sind bewusst schema-neutral gehalten. Ein Lader genügt:

```ts
type Stats = Record<string, number>;

type Research = {
  id: string;
  cat: 'energie' | 'antrieb' | 'konstruktion' | 'waffen' | 'schilde'
     | 'elektronik' | 'industrie' | 'biologie' | 'sozial' | 'rassen';
  line: string;
  tier: number;
  name: string;
  stats: Stats;
  desc?: string;
  req?: string[];
};
```

`stats` ist die Wahrheit, die Anzeige wird daraus gerendert. Drei Arten von Werten, deklariert in
`data/stats.json`:

| Art | Beispiel | Bedeutung |
|---|---|---|
| `abs` | `"laserSchaden": 35` | absoluter Wert auf dieser Stufe, nichts aufzusummieren |
| `pct` | `"bergbau": 70` | Prozentänderung; innerhalb einer Linie gilt der höchste Wert, siehe 8.1 |
| `flag` | `"sprungtor": 1` | Fähigkeit gibt es erst ab dieser Stufe (`0` = nicht) |

Wichtig: **Waffen-, Schild- und Hüllenwerte sind absolut, nicht kumulativ.** Wer Laser Stufe 8
erforscht hat, liest `laserSchaden = 35` direkt ab, statt acht Prozentboni zu addieren. Dasselbe gilt
für Reichweiten, Sprungweiten und Truppenstärken.

Empfohlene Schritte:

1. `data/*.json` in den Content-Ordner des Spiels kopieren.
2. Beim Laden prüfen: IDs eindeutig, `req` auflösbar, jeder `stats`-Schlüssel in `data/stats.json`
   vorhanden (die Prüfung aus `generate-docs.mjs` lässt sich unverändert übernehmen).
3. Vorstufe derselben Linie **im Code** als Voraussetzung ergänzen – sie steht absichtlich nicht in
   den Daten, damit sie nicht 270-mal gepflegt werden muss.
4. Kosten zur Laufzeit aus `balance.json` berechnen, nicht in die Daten schreiben.
5. Effektivwert = Basiswert × (1 + Prozentanteil / 100). Absolute Werte werden dabei **nicht**
   aufsummiert, sondern ausgewählt; wie der Prozentanteil gebildet wird, steht in 8.1.

### 8.1 Wie Prozentwerte zusammengerechnet werden

`pct`-Werte sind keine Rohwerte, sondern Änderungen am Basiswert. Damit sie nicht mehrdeutig sind,
gilt fest:

1. **Innerhalb einer Linie ersetzt die höhere Stufe die niedrigere.** Pro Schlüssel und Linie zählt
   der Wert des höchsten erforschten Projekts, **das diesen Schlüssel überhaupt setzt**. Bergbau
   bis Stufe 7 ergibt `bergbau = 130`, nicht 10 + 20 + 35 + 50 + 70 + 95 + 130 = 410.
2. **Zwischen Linien addieren sich Prozentwerte.** `wachstum` kommt aus zwei Linien: 75 % aus
   Bevölkerung, 50 % aus Medizin, zusammen 125 %.
3. **`abs` wird nie summiert.** Der höchste Wert einer Linie steht für sich; eine Waffe hat einen
   Schadenswert, nicht die Summe aller erforschten. Über Linien hinweg gilt ebenfalls der höchste
   Wert – außer bei Schlüsseln, die in `data/stats.json` auf `"ueberLinien": "summe"` stehen.
   `systemSlots` ist der einzige solche `abs`-Schlüssel (Bordnetz + Modulbauweise), und er ist damit
   ein normaler Datensatz statt einer Sonderregel im Code.
4. **`flag` ist aktiv, sobald ein erforschtes Projekt der Linie es setzt** – auch wenn eine höhere
   Stufe es nicht wiederholt. „Gedankenkontrolle“ bleibt also aktiv, obwohl Stufe 9 nur diesen einen
   Schlüssel setzt und Stufe 7 daneben andere Flags führt.
5. **Gebäude sind keine Linien.** Jedes gebaute Gebäude trägt seine Werte einmal bei; verschiedene
   Gebäude addieren sich, und Forschung addiert sich dazu. Ob eine höhere Stufe den Vorgänger
   ersetzt oder zusätzlich gebaut werden darf, legt das Slot-Modell des Spiels fest – im
   Datenmodell ist es nicht enthalten.
6. **Anteile und Wahrscheinlichkeiten werden bei 100 % gekappt**, negative Werte bei −100 %.

Punkt 1 ist der entscheidende Schnitt: Ohne ihn ergäbe die Addition aller Stufen derselben Linie
für `bergbau` 410 %, für `schildDurchdringung` 255 % und für `trefferchance` 165 % – Werte, die
keine Engine sinnvoll verrechnen kann.

Für Schlüssel, die in mehreren Linien vorkommen, ergibt sich nach der Regel:

| Schlüssel | Linien (höchster Wert je Linie) | Summe | gekappt auf |
|---|---|---:|---:|
| `wachstum` | Bevölkerung 75 + Medizin 50 | 125 % | – |
| `unruhe` | Psyche −50 + Verwaltung −10 | −60 % | – |
| `energieEffizienz` | Reaktoren 20 + Verteilung 25 + Materialien 25 | 70 % | – |
| `moral` | Psyche 25 − Bevölkerung 10 − Militär 30 | −15 % | – |
| `trefferchance` | Feuerleitung 120 + Sensoren 20 + Plasma 15 + Maser 10 | 165 % | 100 % |
| `panzerDurchdringung` | Graviton 100 + Kinetik 50 + Laser 15 | 165 % | 100 % |
| `schildDurchdringung` | Torpedo 100 + Laser 50 + Ion 30 + Plasma 25 + Deflektor 20 + Kinetik 20 + Maser 10 | 255 % | 100 % |

**Die Regel steht auch in den Daten.** Jeder Schlüssel in `data/stats.json` trägt `ueberLinien` mit
`summe` oder `maximum`; innerhalb einer Linie zählt immer der höchste Wert. `pct` steht auf `summe`,
`abs` und `flag` auf `maximum`, `systemSlots` als einziger `abs`-Schlüssel auf `summe`. Eine Engine
liest das Feld und braucht keine Ausnahmeliste und keinen Prosatext. `generate-docs.mjs` prüft, dass
das Feld gesetzt ist, dass Flags nicht auf `summe` stehen und warnt, wenn ein `pct`-Schlüssel vom
Maximum abweicht.

Die drei gekappten Schlüssel sind ein Balance-Befund, kein Regelfehler: Sobald 100 % erreicht sind,
verschenken die obersten Stufen von Feuerleitung, Torpedo und Laser Wirkung. Ob Kappung, Werte oder
Verteilung geändert werden, ist eine eigene Entscheidung.

## 9. Umfang im Vergleich zum Original

Pax Imperia: Eminent Domain hatte rund 60–70 Forschungsprojekte in einem guten Dutzend Linien und
etwa 40 Gebäudetypen. Dieser Katalog umfasst:

- 270 Forschungsprojekte in 43 Linien und 10 Bereichen (≈ 4×)
- 147 Gebäude auf drei Ebenen (86 planetar, 36 orbital, 25 systemweit; ≈ 3,6×)
- 57 Schiffsklassen mit Modulbauweise, verteilt auf drei Rassen mit je drei eigenen Waffenlinien

Damit ist jede Original-Strategie weiterhin spielbar (Laser-Monokultur, Torpedoträger, Trägerflotten,
Wirtschaftsboom), es gibt aber für jede davon mindestens zwei Konter.
