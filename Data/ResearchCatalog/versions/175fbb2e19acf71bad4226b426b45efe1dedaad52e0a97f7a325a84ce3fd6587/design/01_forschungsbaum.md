# Forschungsbaum

> Automatisch erzeugt aus `data/research.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

**270 Forschungsprojekte** in 10 Bereichen und 43 Linien, Stufen 1–10.

Kosten: `40 × 2,1^(Stufe−1) × Bereichsfaktor`, gerundet auf 5 FP. Jedes Projekt setzt das vorherige Projekt derselben Linie voraus. Wirkungen stehen als Zahlen in `stats`; die Spalte *Wirkung* ist daraus mit `data/stats.json` gerendert. Prozentwerte ersetzen sich innerhalb einer Linie (es gilt der höchste erforschte Wert je Schlüssel) und addieren sich zwischen Linien – Einzelheiten in `00_ueberblick.md`, Abschnitt 8.1.

## Energieversorgung (ENG) – 14 Projekte, 18.180 FP

### Reaktoren

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Fissionsspaltreaktor** | 35 | Energie 1 | — |
| 2 | **Druckwasserreaktor** | 75 | Energie 1 · Energieeffizienz +10 % | Reaktoren 1 |
| 3 | **Fusionsreaktor** | 160 | Energie 2 | Reaktoren 2 |
| 4 | **Trägheitsfusion** | 335 | Energie 2 · Energieeffizienz +20 % | Reaktoren 3 |
| 5 | **Antimaterie-Reaktor** | 700 | Energie 3 | Reaktoren 4 |
| 6 | **Antimaterie-Katalyse** | 1470 | Energie 3 · Spitzenlast +25 % | Reaktoren 5 |
| 7 | **Singularitätsreaktor** | 3090 | Energie 4 | Reaktoren 6 |
| 8 | **Nullpunktfeld-Generator** | 6485 | Energie 5 · kein Brennstoffbedarf | Reaktoren 7 |

### Energieverteilung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Reaktor-Overdrive** | 75 | Waffenschaden +15 % | — |
| 3 | **Gepufferte Kondensatoren** | 160 | Schildregeneration +20 % | Energieverteilung 2 |
| 4 | **Supraleitendes Bordnetz** | 335 | Energieeffizienz +15 % · Systemslots 1 | Energieverteilung 3 |
| 5 | **Notenergie-Kreislauf** | 700 | Kampffähigkeit bei Hüllenschaden +10 % | Energieverteilung 4 |
| 6 | **Fusionsinjektoren** | 1470 | Bewegungspunkte 1 | Energieverteilung 5 |
| 7 | **Quantenverteiler** | 3090 | Energieeffizienz +25 % | Energieverteilung 6 |

## Antrieb & Raumfahrt (ANT) – 18 Projekte, 36.550 FP

### Unterlichtantriebe

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Chemischer Antrieb** | 45 | Geschwindigkeit 2 | — |
| 2 | **Nuklearer Impulsantrieb** | 95 | Geschwindigkeit 3 · Treibstoffverbrauch -20 % | Unterlichtantriebe 1 |
| 3 | **Ionenantrieb** | 205 | Geschwindigkeit 4 · Treibstoffverbrauch -40 % | Unterlichtantriebe 2 |
| 4 | **Magnetoplasmadüse** | 425 | Geschwindigkeit 4 · Ladung +25 % | Unterlichtantriebe 3 |
| 5 | **Fusionsantrieb** | 895 | Geschwindigkeit 5 · Ladung +50 % | Unterlichtantriebe 4 |
| 6 | **Antimaterie-Antrieb** | 1880 | Geschwindigkeit 6 · Ladung +75 % | Unterlichtantriebe 5 |
| 7 | **Gravitationsantrieb** | 3945 | Geschwindigkeit 7 · ignoriert Trägheit | Unterlichtantriebe 6 |
| 8 | **Trägheitsloser Antrieb** | 8285 | Geschwindigkeit 8 · ignoriert Trägheit · Wendigkeit 2 | Unterlichtantriebe 7 |

### Überlichtantriebe

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Hyperraumspule** | 95 | Sprungweite 1 · Sprungladung +100 % | Reaktoren 2, Unterlichtantriebe 1 |
| 3 | **Hyperraum-Tuning** | 205 | Sprungweite 2 · Sprungladung +80 % | Überlichtantriebe 2 |
| 4 | **Warpfeld-Generator** | 425 | Sprungweite 3 · Sprungladung +80 % | Überlichtantriebe 3, Deflektorschilde 2 |
| 5 | **Transwarp-Knoten** | 895 | Sprungweite 4 · Sprungladung +80 % · Schiffe je Sprung 2 | Überlichtantriebe 4 |
| 6 | **Sprungtor-Technik** | 1880 | Sprungtore baubar | Überlichtantriebe 5, Schiffshüllen 6, Materialien 4 |
| 7 | **Wurmloch-Navigation** | 3945 | Sprungweite 5 | Überlichtantriebe 6, Sensoren 4 |
| 8 | **Foldspace-Antrieb** | 8285 | Sprungweite 7 · Sprunggenauigkeit +100 % | Überlichtantriebe 7, Künstliche Intelligenz 7, Reaktoren 7 |

### Manövriertechnik

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 3 | **Reaktionssteuerdüsen** | 205 | Wendigkeit 1 | — |
| 5 | **Trägheitsdämpfer** | 895 | Wendigkeit 2 · Ausweichen +10 % | Manövriertechnik 3 |
| 7 | **Vektor-Schubdüsen** | 3945 | Wendigkeit 3 · Ausweichen +25 % | Manövriertechnik 5 |

## Konstruktion & Hüllen (KON) – 22 Projekte, 91.975 FP

### Schiffshüllen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Korvettenrumpf** | 45 | Slots 2 · Hüllenpunkte 100 | — |
| 2 | **Fregattenrumpf** | 90 | Slots 4 · Hüllenpunkte 180 | Schiffshüllen 1 |
| 3 | **Zerstörerrumpf** | 195 | Slots 6 · Hüllenpunkte 320 | Schiffshüllen 2 |
| 4 | **Kreuzerrumpf** | 405 | Slots 9 · Hüllenpunkte 560 | Schiffshüllen 3 |
| 5 | **Schwerer Kreuzer** | 855 | Slots 12 · Hüllenpunkte 950 | Schiffshüllen 4 |
| 6 | **Schlachtschiffrumpf** | 1795 | Slots 16 · Hüllenpunkte 1600 | Schiffshüllen 5, Schiffssysteme & Module 2 |
| 7 | **Titanrumpf** | 3775 | Slots 20 · Hüllenpunkte 2600 | Schiffshüllen 6 |
| 8 | **Leviathanrumpf** | 7925 | Slots 26 · Hüllenpunkte 4200 | Schiffshüllen 7, Panzerung 5 |
| 9 | **Dreadnought-Rumpf** | 16640 | Slots 32 · Hüllenpunkte 6800 · Superwaffenslots 1 | Schiffshüllen 8 |
| 10 | **Mobile Festung** | 34950 | Slots 40 · Hüllenpunkte 11000 · kapernimmun | Schiffshüllen 9, Materialien 6, Schiffssysteme & Module 8 |

### Panzerung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Stahlhülle** | 45 | Panzerung 100 | — |
| 2 | **Keramikpanzerung** | 90 | Panzerung 140 | Panzerung 1, Materialien 2 |
| 3 | **Verbundpanzerung** | 195 | Panzerung 180 | Panzerung 2 |
| 4 | **Ablative Panzerung** | 405 | Panzerung 230 · ablative Schadensaufnahme | Panzerung 3, Materialien 3 |
| 5 | **Nanofaserpanzerung** | 855 | Panzerung 290 · Hüllengewicht -20 % | Panzerung 4 |
| 6 | **Neutroniumpanzerung** | 1795 | Panzerung 370 | Panzerung 5, Materialien 5 |
| 7 | **Metamaterialpanzerung** | 3775 | Panzerung 460 · Sensorsignatur -15 % | Panzerung 6 |
| 8 | **Monopolhülle** | 7925 | Panzerung 580 · Hüllenregeneration +2 % | Panzerung 7, Materialien 7 |

### Schiffssysteme & Module

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Modulbauweise** | 90 | Systemslots 1 | — |
| 4 | **Autonome Reparaturdrohnen** | 405 | Hüllenregeneration +3 % | Schiffssysteme & Module 2 |
| 6 | **Selbstheilende Hülle** | 1795 | Hüllenregeneration +8 % | Schiffssysteme & Module 4 |
| 8 | **Materie-Replikation** | 7925 | Systemslots 3 · Munitionsnachschub | Schiffssysteme & Module 6 |

## Waffentechnik (WAF) – 73 Projekte, 157.455 FP

### Laserwaffen – Kristallin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Kohärenzlaser** | 40 | Laserschaden 40 · Reichweite (Laser) 2 | — |
| 2 | **Gaslaser** | 85 | Laserschaden 46 · Reichweite (Laser) 2 | Laserwaffen 1 |
| 3 | **Freie-Elektronen-Laser** | 175 | Laserschaden 55 · Reichweite (Laser) 3 | Laserwaffen 2 |
| 4 | **Röntgenlaser** | 370 | Laserschaden 67 · Reichweite (Laser) 3 · Schilddurchdringung +2 % | Laserwaffen 3, Deflektorschilde 3 |
| 5 | **Gepulster Fusionslaser** | 780 | Laserschaden 81 · Reichweite (Laser) 3 | Laserwaffen 4 |
| 6 | **Gamma-Strahler** | 1635 | Laserschaden 99 · Reichweite (Laser) 4 · Panzerdurchdringung +10 % | Laserwaffen 5 |
| 7 | **Phasenlaser** | 3430 | Laserschaden 121 · Reichweite (Laser) 4 · Schilddurchdringung +6 % | Laserwaffen 6 |
| 8 | **Singularitätslaser** | 7205 | Laserschaden 148 · Reichweite (Laser) 4 · Schilddurchdringung +12 % | Laserwaffen 7 |

### Maserwaffen – Kristallin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Maserkanone** | 40 | Maserschaden 34 · Reichweite (Maser) 2 | — |
| 2 | **Gyrotron-Maser** | 85 | Maserschaden 39 · Reichweite (Maser) 3 | Maserwaffen 1 |
| 3 | **Kohärenter Mikrowellenstrahl** | 175 | Maserschaden 47 · Reichweite (Maser) 3 · Trefferchance +5 % | Maserwaffen 2 |
| 4 | **Gepulster Maser** | 370 | Maserschaden 57 · Reichweite (Maser) 3 · Systemausfallchance +10 % | Maserwaffen 3 |
| 5 | **Terahertz-Maser** | 780 | Maserschaden 69 · Reichweite (Maser) 3 · Schilddurchdringung +3 % | Maserwaffen 4 |
| 6 | **Synchrotron-Maser** | 1635 | Maserschaden 84 · Reichweite (Maser) 3 | Maserwaffen 5 |
| 7 | **Maser-Gitter** | 3430 | Maserschaden 103 · Reichweite (Maser) 3 · Ziele je Schuss 2 | Maserwaffen 6 |
| 8 | **Resonanzmaser** | 7205 | Maserschaden 126 · Trefferchance +5 % | Maserwaffen 7 |

### Kinetikwaffen – Terranisch

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Massetreiber** | 40 | Kinetikschaden 46 · Reichweite (Kinetik) 1 | — |
| 2 | **Railgun** | 85 | Kinetikschaden 53 · Reichweite (Kinetik) 1 · Panzerdurchdringung +5 % | Kinetikwaffen 1 |
| 3 | **Gauß-Batterie** | 175 | Kinetikschaden 63 · Reichweite (Kinetik) 1 | Kinetikwaffen 2 |
| 4 | **Wolfram-Salve** | 370 | Kinetikschaden 77 · Reichweite (Kinetik) 1 · Schilddurchdringung +6 % | Kinetikwaffen 3 |
| 5 | **Relativistische Kanone** | 780 | Kinetikschaden 93 · Reichweite (Kinetik) 3 | Kinetikwaffen 4, Materialien 4 |
| 6 | **Gravitationsbeschleuniger** | 1635 | Kinetikschaden 114 · Reichweite (Kinetik) 3 · Panzerdurchdringung +18 % | Kinetikwaffen 5 |
| 7 | **Massebrecher** | 3430 | Kinetikschaden 139 · Reichweite (Kinetik) 3 · kritische Trefferchance +15 % | Kinetikwaffen 6 |
| 8 | **Impaktorkanone** | 7205 | Kinetikschaden 170 · Reichweite (Kinetik) 3 · Panzerdurchdringung +25 % | Kinetikwaffen 7 |

### Torpedos & Raketen – Terranisch

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Chemische Rakete** | 40 | Torpedoschaden 26 · Salven (Torpedo) 2 · Reichweite (Torpedo) 3 | — |
| 2 | **Nuklearsprengkopf** | 85 | Torpedoschaden 30 · Salven (Torpedo) 2 · Reichweite (Torpedo) 3 | Torpedos & Raketen 1 |
| 3 | **Fusions-Torpedo** | 175 | Torpedoschaden 24 · Salven (Torpedo) 3 · Reichweite (Torpedo) 3 | Torpedos & Raketen 2 |
| 4 | **Antimaterie-Torpedo** | 370 | Torpedoschaden 29 · Salven (Torpedo) 3 · Schilddurchdringung +9 % · Reichweite (Torpedo) 3 | Torpedos & Raketen 3, Reaktoren 4 |
| 5 | **Schwarmtorpedo** | 780 | Torpedoschaden 26 · Salven (Torpedo) 4 · Reichweite (Torpedo) 3 | Torpedos & Raketen 4 |
| 6 | **Dunkle-Materie-Sprengkopf** | 1635 | Torpedoschaden 32 · Salven (Torpedo) 4 · Schilddurchdringung +18 % · Reichweite (Torpedo) 3 | Torpedos & Raketen 5 |
| 7 | **Singularitätstorpedo** | 3430 | Torpedoschaden 26 · Salven (Torpedo) 6 · Reichweite (Torpedo) 3 | Torpedos & Raketen 6 |
| 8 | **Raumriss-Torpedo** | 7205 | Torpedoschaden 32 · Salven (Torpedo) 6 · Schilddurchdringung +45 % · Reichweite (Torpedo) 3 | Torpedos & Raketen 7 |

### Bomber – Terranisch

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Bombenbucht** | 40 | Bomberschaden 60 | — |
| 2 | **Bomberrumpf** | 85 | Bomberschaden 69 | Bomber 1 |
| 3 | **Bombenschwarm** | 175 | Bomberschaden 83 | Bomber 2 |
| 4 | **Schwerer Bomber** | 370 | Bomberschaden 101 | Bomber 3 |
| 5 | **Staffelbomber** | 780 | Bomberschaden 122 | Bomber 4 |
| 6 | **Präzisionsbomber** | 1635 | Bomberschaden 149 | Bomber 5 |
| 7 | **Massenbomber** | 3430 | Bomberschaden 182 | Bomber 6 |
| 8 | **Todesbomber** | 7205 | Bomberschaden 222 | Bomber 7 |

### Plasmawaffen – Organisch gewachsen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Plasmabrenner** | 40 | Plasmaschaden 36 · Reichweite (Plasma) 1 · Plasma-Nachschaden 12 | — |
| 2 | **Plasma-Injektor** | 85 | Plasmaschaden 41 · Reichweite (Plasma) 2 · Plasma-Nachschaden 14 | Plasmawaffen 1 |
| 3 | **Fusionsplasmakanone** | 175 | Plasmaschaden 50 · Reichweite (Plasma) 2 · Plasma-Nachschaden 17 | Plasmawaffen 2, Reaktoren 3 |
| 4 | **Geführter Plasmastrom** | 370 | Plasmaschaden 60 · Reichweite (Plasma) 2 · Plasma-Nachschaden 20 · Trefferchance +10 % | Plasmawaffen 3 |
| 5 | **Sternenplasmawerfer** | 780 | Plasmaschaden 73 · Reichweite (Plasma) 2 · Plasma-Nachschaden 24 · Schilddurchdringung +8 % | Plasmawaffen 4 |
| 6 | **Plasmoid-Kanone** | 1635 | Plasmaschaden 89 · Reichweite (Plasma) 2 · Plasma-Nachschaden 30 · Ziele je Schuss 3 | Plasmawaffen 5 |
| 7 | **Nova-Kanone** | 3430 | Plasmaschaden 109 · Reichweite (Plasma) 2 · Plasma-Nachschaden 36 · Ziele je Schuss 8 | Plasmawaffen 6 |
| 8 | **Säurereaktor** | 7205 | Plasmaschaden 133 | Plasmawaffen 7 |

### Ionen- & EMP-Waffen – Organisch gewachsen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Ionisator** | 40 | Ionenschaden 14 · Schilddurchdringung +4 % · Reichweite (Ion) 2 | — |
| 2 | **EMP-Generator** | 85 | Ionenschaden 16 · Systemausfallchance +20 % · Reichweite (Ion) 2 | Ionen- & EMP-Waffen 1 |
| 3 | **Ionenstrahler** | 175 | Ionenschaden 19 · Schilddurchdringung +12 % · Reichweite (Ion) 2 | Ionen- & EMP-Waffen 2, Reaktoren 2 |
| 4 | **Systemstörer** | 370 | Ionenschaden 23 · Systemausfallchance +30 % · Reichweite (Ion) 2 | Ionen- & EMP-Waffen 3 |
| 5 | **Neutronen-Ionisator** | 780 | Ionenschaden 28 · Besatzungsschaden 15 · Reichweite (Ion) 2 | Ionen- & EMP-Waffen 4 |
| 6 | **Nullfeld-Projektor** | 1635 | Ionenschaden 35 · Runden Schildabschaltung 1 · Reichweite (Ion) 2 | Ionen- & EMP-Waffen 5 |
| 7 | **Nervenknotenwerfer** | 3430 | Ionenschaden 42 · Systemausfallchance +8 % | Ionen- & EMP-Waffen 6 |
| 8 | **Synapsenstörer** | 7205 | Ionenschaden 52 · Systemausfallchance +10 % | Ionen- & EMP-Waffen 7 |

### Gravitationswaffen – Kristallin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 5 | **Graviton-Impulsor** | 780 | Gravitonschaden 101 · Panzerdurchdringung +60 % | Reaktoren 5, Sensoren 4 |
| 6 | **Krümmungswaffe** | 1635 | Gravitonschaden 124 · Verlangsamung 1 | Gravitationswaffen 5 |
| 7 | **Raumfalten-Projektor** | 3430 | Gravitonschaden 151 · Reichweite (Graviton) 99 | Gravitationswaffen 6 |
| 8 | **Schwarze-Loch-Kanone** | 7205 | Gravitonschaden 185 · Ziele je Schuss 3 | Gravitationswaffen 7 |
| 9 | **Raum-Zeit-Riss** | 15130 | Gravitonschaden 228 · Sofortvernichtungschance +5 % | Gravitationswaffen 8 |

### Jäger & Drohnen – Organisch gewachsen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Jägerrumpf** | 40 | Jäger je Staffel 12 · Jägerschaden 32 | — |
| 2 | **Brutstaffel** | 85 | Jägerschaden 37 · Jäger je Staffel 14 | Jäger & Drohnen 1 |
| 3 | **Schwarmraketen** | 175 | Jägerschaden 44 | Jäger & Drohnen 2, Schiffssysteme & Module 2 |
| 4 | **Stealth-Jäger** | 370 | Jäger-Ausweichen +25 % | Jäger & Drohnen 3, Tarnung 2 |
| 5 | **Drohnenschwarm** | 780 | Jäger je Staffel 16 | Jäger & Drohnen 4 |
| 6 | **Autonome Killerdrohnen** | 1635 | Drohnen autonom | Jäger & Drohnen 5, Künstliche Intelligenz 5 |
| 7 | **Schwarmkönigin** | 3430 | Jägerschaden 97 · Jäger je Staffel 20 | Jäger & Drohnen 6 |
| 8 | **Hive-Koordination** | 7205 | Jägerschaden 118 · Jäger je Staffel 24 | Jäger & Drohnen 7 |

### Planetare Bombardementwaffen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 3 | **Massenbombardement** | 175 | Planetenschaden 20 · Moralverlust 1 | Schiffssysteme & Module 2 |
| 5 | **Virusbombe** | 780 | getötete Bevölkerung +10 % | Planetare Bombardementwaffen 3, Medizin 3 |
| 7 | **Nanitenwolke** | 3430 | Gebäudeschaden 30 | Planetare Bombardementwaffen 5, Fertigung 6 |
| 9 | **Planetenzerstörer** | 15130 | Planetenzerstörung | Planetare Bombardementwaffen 7, Überlichtantriebe 8, Schiffshüllen 9 |

## Schild- & Tarntechnik (SCH) – 20 Projekte, 54.405 FP

### Deflektorschilde

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Deflektorschild** | 40 | Schildstärke 40 | — |
| 2 | **Mehrschicht-Deflektor** | 90 | Schildstärke 70 · Schildschichten 2 | Deflektorschilde 1 |
| 3 | **Frequenzmodulation** | 185 | Schildstärke 125 · Laserresistenz +25 % | Deflektorschilde 2, Reaktoren 2 |
| 4 | **Phasenschild** | 390 | Schildstärke 220 · Schilddurchdringung +4 % | Deflektorschilde 3 |
| 5 | **Absorptionsschild** | 815 | Schildstärke 370 · Schadensabsorption +10 % | Deflektorschilde 4, Energieverteilung 3 |
| 6 | **Adaptiver Schild** | 1715 | Schildstärke 620 · Adaption je Runde +15 % | Deflektorschilde 5, Künstliche Intelligenz 5 |
| 7 | **Quantenschild** | 3600 | Schildstärke 1000 · Schildregeneration +20 % | Deflektorschilde 6 |
| 8 | **Nullfeld-Schild** | 7565 | Schildstärke 1600 · immun gegen Treffer je Runde 1 | Deflektorschilde 7, Sensoren 7 |

### Planetare Schilde

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 3 | **Planetarer Schild I** | 185 | planetarer Schild +25 % | Deflektorschilde 3, Reaktoren 3 |
| 5 | **Planetarer Schild II** | 815 | planetarer Schild +50 % | Planetare Schilde 3 |
| 7 | **Planetarer Schild III** | 3600 | planetarer Schild +75 % | Planetare Schilde 5 |
| 9 | **Planetarer Nullschild** | 15885 | planetarer Schild +95 % · reflektiert Orbitalfeuer | Planetare Schilde 7 |

### Tarnung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Emissionsdämpfung** | 90 | Tarnung +40 % | Sensoren 2 |
| 4 | **Tarnfeld** | 390 | Tarnung +75 % · Schilde offline | Tarnung 2 |
| 6 | **Phasentarnung** | 1715 | Tarnung +95 % | Tarnung 4, Materialien 5 |
| 8 | **Quantentarnung** | 7565 | Tarnung +100 % · Angriff aus der Tarnung | Tarnung 6 |

### Punktverteidigung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **PD-Laser** | 90 | Punktverteidigung +50 % | Sensoren 2 |
| 4 | **PD-Gitter** | 390 | Punktverteidigung +70 % | Punktverteidigung 2 |
| 6 | **Drohnenabwehr** | 1715 | Punktverteidigung +85 % | Punktverteidigung 4, Feuerleitung 5 |
| 8 | **Gravitationsschirm** | 7565 | Punktverteidigung +95 % · munitionslos | Punktverteidigung 6 |

## Elektronik & Information (ELE) – 31 Projekte, 62.545 FP

### Sensoren

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Radar** | 40 | Sichtweite 2 | — |
| 2 | **Tachyon-Scanner** | 80 | Sichtweite 3 · Sprungerkennung | Sensoren 1, Überlichtantriebe 2 |
| 3 | **Subraumsonde** | 170 | Sichtweite 4 · deckt Tarnung auf | Sensoren 2 |
| 4 | **Gravitationsdetektor** | 350 | Sichtweite 5 · Sicht durch Nebel | Sensoren 3 |
| 5 | **Quantenradar** | 740 | Sichtweite 6 · Trefferchance +15 % | Sensoren 4 |
| 6 | **Präkognitiver Scanner** | 1550 | Sichtweite 7 · Vorwarnung 1 Runde | Sensoren 5 |
| 7 | **Omnisensor** | 3260 | Sichtweite 8 · ignoriert Tarnung | Sensoren 6 |

### Feuerleitung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Zielcomputer** | 40 | Trefferchance +5 % | — |
| 2 | **Analogrechner** | 80 | Trefferchance +10 % | Feuerleitung 1 |
| 3 | **Feuerleitrechner** | 170 | Trefferchance +18 % · koordinierte Schiffe 4 | Feuerleitung 2, Künstliche Intelligenz 3 |
| 4 | **Neuronale Zielerfassung** | 350 | Trefferchance +25 % · ignoriertes Ausweichen +15 % | Feuerleitung 3 |
| 5 | **KI-Feuerleitung** | 740 | Trefferchance +35 % · koordinierte Schiffe 12 | Feuerleitung 4 |
| 6 | **Schwarmkoordination** | 1550 | Trefferchance +45 % · Jäger-Koordination | Feuerleitung 5 |
| 7 | **Prädiktive Feuerleitung** | 3260 | Trefferchance +60 % · Schuss vor dem Manöver | Feuerleitung 6 |

### Elektronische Kampfführung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Störsender** | 80 | feindliche Trefferchance +15 % | Sensoren 2 |
| 4 | **Täuschkörper** | 350 | feindliche Trefferchance +25 % | Elektronische Kampfführung 2 |
| 6 | **Holo-Projektion** | 1550 | feindliche Trefferchance +40 % · Phantomziele | Elektronische Kampfführung 4 |
| 8 | **Realitätsstörung** | 6845 | feindliche Trefferchance +60 % · Positionsfälschung | Elektronische Kampfführung 6 |

### Spionage

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Spionagenetz** | 40 | Agenten 1 | Verwaltung 1 |
| 3 | **Sabotage** | 170 | Sabotage | Spionage 1 |
| 5 | **Wirtschaftsspionage** | 740 | Technologiediebstahl | Spionage 3 |
| 7 | **Maulwurf-Programm** | 3260 | Flottensabotage | Spionage 5 |
| 9 | **Gedankenkontrolle** | 14375 | Gedankenkontrolle | Spionage 7, Psychologie & Kontrolle 6 |

### Künstliche Intelligenz

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 3 | **Expertensysteme** | 170 | Forschung +10 % · Bauzeit +10 % | — |
| 5 | **Neuronale Netze** | 740 | Forschung +20 % · autonome Verteidigung | Künstliche Intelligenz 3 |
| 7 | **Bewusste KI** | 3260 | Forschung +35 % · autonome Schiffsentscheidungen | Künstliche Intelligenz 5 |
| 9 | **Hyperintelligenz** | 14375 | Forschung +60 % · Projektvorhersage | Künstliche Intelligenz 7 |

### Kommunikation

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Funk** | 40 | Kommunikationsreichweite 1 | — |
| 3 | **Hyperfunk** | 170 | Kommunikationsreichweite 2 | Kommunikation 1, Überlichtantriebe 3 |
| 5 | **Quantenverschränkung** | 740 | Kommunikationsreichweite 99 · Echtzeitkommunikation | Kommunikation 3 |
| 7 | **Subraumrelais** | 3260 | Flottenkapazität 2 · kein Moralverlust über Distanz | Kommunikation 5 |

## Industrie & Material (IND) – 28 Projekte, 24.760 FP

### Bergbau

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Tagebau** | 40 | Bergbauertrag +10 % | — |
| 2 | **Tiefenbergbau** | 80 | Bergbauertrag +20 % | Bergbau 1 |
| 3 | **Asteroidenbergbau** | 170 | Bergbauertrag +35 % · Asteroidenfelder nutzbar | Bergbau 2, Unterlichtantriebe 3 |
| 4 | **Automatisierter Abbau** | 350 | Bergbauertrag +50 % · Arbeiterbedarf +30 % | Bergbau 3 |
| 5 | **Plasma-Bohrer** | 740 | Bergbauertrag +70 % · erreicht Tiefenlager | Bergbau 4 |
| 6 | **Kernbohrung** | 1550 | Bergbauertrag +95 % · unerschöpflich | Bergbau 5 |
| 7 | **Molekularer Abbau** | 3260 | Bergbauertrag +130 % · kein Abraum | Bergbau 6 |

### Fertigung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Manufaktur** | 40 | Baukosten +5 % | — |
| 2 | **Fließband** | 80 | Baukosten +10 % · Bauzeit +10 % | Fertigung 1 |
| 3 | **Robotik** | 170 | Baukosten +20 % · Bauzeit +20 % | Fertigung 2, Künstliche Intelligenz 3 |
| 4 | **Nanofabrikation** | 350 | Baukosten +30 % · Schiffe je Werftslot 1 | Fertigung 3 |
| 5 | **Molekularfertigung** | 740 | Baukosten +40 % · Bauzeit +40 % | Fertigung 4 |
| 6 | **Replikatoren** | 1550 | Baukosten +50 % · Selbstreparatur | Fertigung 5 |
| 7 | **Materiedruck** | 3260 | Baukosten +65 % · Schiffe je Werftslot 2 | Fertigung 6 |

### Materialien

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Stahllegierung** | 40 | Panzerungsbonus +10 % | — |
| 2 | **Keramik** | 80 | Gebäudehärte +20 % | Materialien 1 |
| 3 | **Kohlenstofffaser** | 170 | Baugewicht +15 % | Materialien 2 |
| 4 | **Supraleiter** | 350 | Energieeffizienz +25 % | Materialien 3 |
| 5 | **Metamaterialien** | 740 | Panzerungsbonus +40 % · Sensorsignatur -15 % | Materialien 4 |
| 6 | **Neutroniumlegierung** | 1550 | Hüllenstärke +70 % | Materialien 5 |
| 7 | **Exotische Materie** | 3260 | Hüllenstärke +110 % · Gravitationsbauten | Materialien 6 |

### Logistik

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Frachtraum** | 40 | Frachtraum 20 | — |
| 2 | **Containersystem** | 80 | Frachtraum 30 | Logistik 1 |
| 3 | **Nachschubkette** | 170 | Versorgungsreichweite 1 | Logistik 2 |
| 4 | **Orbitalaufzug** | 350 | Orbitalaufzug | Logistik 3 |
| 5 | **Massetreiber-Katapult** | 740 | Versorgungsreichweite 2 · Frachtkosten +15 % | Logistik 4 |
| 6 | **Antigrav-Transporter** | 1550 | Landungsverluste +50 % | Logistik 5 |
| 7 | **Materietransmitter** | 3260 | Materietransmitter | Logistik 6 |

## Biologie & Bevölkerung (BIO) – 22 Projekte, 13.295 FP

### Bevölkerung & Habitat

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Lebenserhaltung** | 35 | bewohnbare Planetklasse 1 | — |
| 2 | **Wasseraufbereitung** | 75 | Bevölkerungswachstum +20 % | Bevölkerung & Habitat 1 |
| 3 | **Habitattechnik** | 160 | bewohnbare Planetklasse 3 | Bevölkerung & Habitat 2 |
| 4 | **Kryoschlaf** | 335 | Siedlerkosten +50 % | Bevölkerung & Habitat 3, Medizin 2 |
| 5 | **Genetische Anpassung** | 700 | bewohnbare Planetklasse 4 | Bevölkerung & Habitat 4 |
| 6 | **Klonbevölkerung** | 1470 | Bevölkerungswachstum +50 % · Moral -10 % | Bevölkerung & Habitat 5 |
| 7 | **Digitale Seelen** | 3090 | Bevölkerungswachstum +75 % · Wohnraum unabhängig | Bevölkerung & Habitat 6, Künstliche Intelligenz 7 |

### Terraforming

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Atmosphärenanalyse** | 35 | Planetenanalyse | — |
| 2 | **Treibhausgase** | 75 | Klimastufen 1 | Terraforming 1 |
| 3 | **Biosphären-Impfung** | 160 | Klimastufen 1 · Nahrungsertrag +10 % | Terraforming 2 |
| 4 | **Vollterraforming** | 335 | Klimastufen 2 | Terraforming 3, Reaktoren 4 |
| 5 | **Gaia-Formung** | 700 | Klimastufen 3 · keine Habitatkosten | Terraforming 4 |
| 6 | **Planetenkonstruktion** | 1470 | Klimastufen 4 · Planetenkonstruktion | Terraforming 5 |

### Medizin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Erste Hilfe** | 35 | Bevölkerungsverluste +10 % | — |
| 2 | **Krankenhauswesen** | 75 | Bevölkerungswachstum +15 % · Seuchenrisiko +15 % | Medizin 1 |
| 3 | **Genidentifikation** | 160 | Bevölkerungswachstum +25 % · seuchenfrei | Medizin 2 |
| 4 | **Regeneration** | 335 | Heilung (Runden) 1 | Medizin 3 |
| 5 | **Nanomedizin** | 700 | Bevölkerungswachstum +50 % · Überleben im Vakuum | Medizin 4 |
| 6 | **Unsterblichkeit** | 1470 | keine Alterung | Medizin 5 |

### Psychologie & Kontrolle

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 2 | **Propaganda** | 75 | Moral +10 % · Unruhe -15 % | — |
| 4 | **Meinungssteuerung** | 335 | Moral +25 % · Unruhe -50 % | Psychologie & Kontrolle 2 |
| 6 | **Bewusstseinslenkung** | 1470 | Integration eroberter Planeten | Psychologie & Kontrolle 4 |

## Gesellschaft & Wirtschaft (SOZ) – 24 Projekte, 10.480 FP

### Verwaltung

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Kolonialverwaltung** | 35 | Verwaltungskapazität 1 | — |
| 2 | **Provinzverwaltung** | 70 | Verwaltungskapazität 3 · Korruption -10 % | Verwaltung 1 |
| 3 | **Bürokratieabbau** | 150 | Unterhalt +20 % | Verwaltung 2 |
| 4 | **Autonome Verwaltung** | 315 | Verwaltungskapazität 6 · Unruhe -10 % | Verwaltung 3 |
| 5 | **KI-Regierung** | 660 | Verwaltungskapazität 13 · Korruption -100 % | Verwaltung 4, Künstliche Intelligenz 5 |
| 6 | **Hive-Verwaltung** | 1390 | Verwaltungskapazität 99 · Produktionsbonus +10 % | Verwaltung 5 |

### Wirtschaft

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Tauschhandel** | 35 | Handelsrouten 1 | — |
| 2 | **Währung** | 70 | Steuereinnahmen +15 % | Wirtschaft 1 |
| 3 | **Interstellarer Handel** | 150 | Handelsrouten 3 | Wirtschaft 2, Überlichtantriebe 2 |
| 4 | **Börse** | 315 | Einnahmen +25 % | Wirtschaft 3 |
| 5 | **Wirtschaftsprognose** | 660 | Forschungsetat +10 % | Wirtschaft 4 |
| 6 | **Post-Knappheit** | 1390 | Einnahmen +50 % · Grundgüter kostenlos | Wirtschaft 5 |

### Diplomatie

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Kontaktprotokoll** | 35 | Diplomatieoptionen 1 | — |
| 2 | **Botschaften** | 70 | Diplomatieoptionen 2 | Diplomatie 1 |
| 3 | **Handelsverträge** | 150 | Diplomatieoptionen 3 · Rohstoffhandel | Diplomatie 2, Kommunikation 1 |
| 4 | **Bündnisse** | 315 | Diplomatieoptionen 4 · gemeinsame Flotten | Diplomatie 3 |
| 5 | **Föderation** | 660 | Diplomatieoptionen 5 · Technologieteilung | Diplomatie 4 |
| 6 | **Galaktisches Konzil** | 1390 | Diplomatieoptionen 6 · Moral bei Kriegserklärung -10 % | Diplomatie 5 |

### Militärdoktrin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Truppenausbildung** | 35 | Bodentruppen 10 | — |
| 2 | **Planetare Verteidigung** | 70 | Verteidigung +25 % | Militärdoktrin 1 |
| 3 | **Landungstruppen** | 150 | Truppentransport 2 | Militärdoktrin 2, Schiffshüllen 2 |
| 4 | **Blitzkrieg** | 315 | Angriffsrunden 1 · Invasionsverluste +20 % | Militärdoktrin 3 |
| 5 | **Orbitalbombardement-Doktrin** | 660 | Orbitalschaden +50 % · feindliche Moral -20 % | Militärdoktrin 4, Planetare Bombardementwaffen 3 |
| 6 | **Totaler Krieg** | 1390 | Truppenstärke +50 % · Moral -30 % | Militärdoktrin 5 |

## Rassenwege (RAS) – 18 Projekte, 9.255 FP

### Serienfertigung – Terranisch

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Normteile** | 40 | Produktion 5 · Bauzeit +3 % | — |
| 2 | **Fließband** | 85 | Produktion 10 · Bauzeit +6 % | Serienfertigung 1 |
| 3 | **Werftstandorte** | 175 | Produktion 15 · Dockplätze 1 | Serienfertigung 2 |
| 4 | **Mobilbauweise** | 370 | Produktion 20 · Bauzeit +9 % | Serienfertigung 3 |
| 5 | **Serienwerft** | 780 | Produktion 25 · Dockplätze 2 | Serienfertigung 4 |
| 6 | **Kriegsproduktion** | 1635 | Produktion 30 · Bauzeit +12 % | Serienfertigung 5 |

### Brutzyklen – Organisch gewachsen

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Sporenkultur** | 40 | Nahrung 20 · Bevölkerungswachstum +3 % | — |
| 2 | **Brutkammern** | 85 | Nahrung 35 · Bevölkerungswachstum +5 % | Brutzyklen 1 |
| 3 | **Selbstheilung** | 175 | Heilung (Runden) 1 · Nahrung 50 | Brutzyklen 2 |
| 4 | **Nährschleim** | 370 | Nahrung 70 · Bevölkerungswachstum +8 % | Brutzyklen 3 |
| 5 | **Regenerationsknoten** | 780 | Heilung (Runden) 2 · Hüllenregeneration +5 % | Brutzyklen 4 |
| 6 | **Volkskörper** | 1635 | Nahrung 110 · Bevölkerungswachstum +12 % | Brutzyklen 5 |

### Resonanz – Kristallin

| Stufe | Projekt | Kosten | Wirkung | Voraussetzung |
|---:|---|---:|---|---|
| 1 | **Kristallgitter** | 40 | Schildschichten 1 · planetarer Schild +5 % | — |
| 2 | **Resonanzkammer** | 85 | Schildschichten 2 · Schildregeneration +10 % | Resonanz 1 |
| 3 | **Schichtharmonie** | 175 | Schildschichten 3 · planetarer Schild +10 % | Resonanz 2 |
| 4 | **Gitterwachstum** | 370 | Schildschichten 4 · Schildregeneration +20 % | Resonanz 3 |
| 5 | **Kristallherz** | 780 | Schildschichten 5 · planetarer Schild +20 % | Resonanz 4 |
| 6 | **Vollresonanz** | 1635 | Schildschichten 6 · Schildregeneration +30 % | Resonanz 5 |

