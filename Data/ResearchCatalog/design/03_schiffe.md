# Schiffsklassen

> Automatisch erzeugt aus `data/ships.json und data/races.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Die Listen sind Alternativen, keine Addition: Ein Reich spielt eine Rasse. Rollen und Slots entsprechen einander, die Bauweisen unterscheiden sich in Hülle, Panzerung, Schild und Preis.

## Terranisch (TER) – 26 Klassen

Die Basis: Stahl, Industrie, Standardisierung. Jede andere Rasse ist gegen diese Linie zu lesen.

| Klasse | Rolle | Stufe | Slots | Baukosten | Speed | Tech-Voraussetzung | Beschreibung |
|---|---|---:|---:|---:|---:|---|---|
| **Aufklärungssonde** | Aufklärung | 1 | 0 | 60 | 9 | Frachtraum | Billig, schnell, nicht wiederverwendbar. |
| **Jäger** | Jäger | 1 | 1 | 90 | 8 | Massetreiber | Staffelwaffe gegen alles Kleine. |
| **Korvette** | Eskorte | 1 | 2 | 200 | 7 | Korvettenrumpf | Der erste Rumpf mit Waffen. |
| **Transporter** | Zivil | 1 | 2 | 300 | 5 | Frachtraum | Fracht und Nachschub. |
| **Kolonieschiff** | Zivil | 1 | 2 | 500 | 4 | Lebenserhaltung | Ein Planet in einem Rumpf. |
| **Bomber** | Jäger | 2 | 1 | 140 | 6 | Bomberrumpf | Langsam, aber gefährlich für Großschiffe. |
| **Fregatte** | Eskorte | 2 | 4 | 380 | 6 | Fregattenrumpf | Begleitschutz mit Reichweite. |
| **Tanker** | Zivil | 2 | 2 | 400 | 4 | Fusionsreaktor | Treibstoff für die Flotte. |
| **Minenleger** | Spezial | 2 | 3 | 650 | 5 | Nuklearsprengkopf | Verteidigung, die wartet. |
| **Zerstörer** | Linie | 3 | 6 | 700 | 6 | Zerstörerrumpf | Gegen Schiffe und Raketen gleichermaßen. |
| **Versorger** | Support | 3 | 3 | 750 | 4 | Nachschubkette | Verlängert die Reichweite jeder Flotte. |
| **Landungsschiff** | Zivil | 3 | 4 | 800 | 4 | Landungstruppen | Truppen vom Orbit auf den Boden. |
| **Großfrachter** | Zivil | 3 | 4 | 900 | 3 | Nachschubkette | Wirtschaft als Schiff. |
| **Kommandoschiff** | Support | 3 | 5 | 2.500 | 5 | Hyperfunk | +1 Flottenkapazität und Initiative. |
| **Belagerungsschiff** | Spezial | 3 | 8 | 3.000 | 3 | Massenbombardement | Gegen Planeten, nicht gegen Schiffe. |
| **Tarnkreuzer** | Aufklärung | 4 | 6 | 450 | 7 | Emissionsdämpfung | Unsichtbar, aber verletzlich. |
| **Reparaturschiff** | Support | 4 | 3 | 1.000 | 4 | Autonome Reparaturdrohnen | Die Werft, die mitkommt. |
| **Kreuzer** | Linie | 4 | 9 | 1.300 | 5 | Kreuzerrumpf | Das Rückgrat jeder Flotte. |
| **Schwerer Kreuzer** | Linie | 5 | 12 | 2.200 | 5 | Schwerer Kreuzer | Mehr Waffen als Verstand. |
| **Träger** | Träger | 5 | 12 | 4.200 | 4 | Staffelbomber | Kampfkraft aus der Ferne. |
| **Schlachtschiff** | Kapital | 6 | 16 | 3.800 | 4 | Schlachtschiffrumpf | Ein Schiff, das Systeme bedroht. |
| **Titan** | Kapital | 7 | 20 | 6.500 | 3 | Titanrumpf | Flaggschiff einer Flotte. |
| **Leviathan** | Kapital | 8 | 26 | 11.000 | 3 | Leviathanrumpf | Flaggschiff einer Zivilisation. |
| **Dreadnought** | Kapital | 9 | 32 | 18.000 | 3 | Dreadnought-Rumpf | Abschreckung in Stahl. |
| **Superwaffe** | Spezial | 9 | 20 | 40.000 | 3 | Todesbomber | Ein Schiff, eine Entscheidung. |
| **Mobile Festung** | Kapital | 10 | 40 | 28.000 | 2 | Mobile Festung | Ein System auf Reisen. |

## Organisch gewachsen (ORG) – 16 Klassen

Rümpfe werden gezüchtet statt gebaut: billiger, selbstheilend, aber schlecht gepanzert. Ein organisches Schiff ist ein Lebewesen mit Besatzung, kein Werkzeug mit Crew.

Rassenwerte: Hüllenstärke +10 % · Schildstärke -40 % · Panzerungsbonus -60 % · Heilung (Runden) 1

| Klasse | Rolle | Stufe | Slots | Baukosten | Speed | Tech-Voraussetzung | Beschreibung |
|---|---|---:|---:|---:|---:|---|---|
| **Sporensonde** | Aufklärung | 1 | 0 | 45 | 10 | Lebenserhaltung | Ein Samen mit Kamera. |
| **Schwarmling** | Jäger | 1 | 1 | 70 | 9 | Wasseraufbereitung | Tausend Tiere, ein Wille. |
| **Kokon** | Eskorte | 1 | 2 | 165 | 7 | Wasseraufbereitung | Der erste Leib mit Panzer. |
| **Samenkapsel** | Zivil | 1 | 2 | 420 | 4 | Lebenserhaltung | Ein Planet als Same. |
| **Verdauerschiff** | Jäger | 2 | 1 | 115 | 7 | Habitattechnik | Frisst Rümpfe von innen. |
| **Rankenschiff** | Eskorte | 2 | 4 | 320 | 6 | Kryoschlaf | Greift zu, bevor es schießt. |
| **Fresser** | Zivil | 2 | 4 | 700 | 4 | Containersystem | Fracht wird verdaut, nicht geladen. |
| **Brutkreuzer** | Linie | 3 | 6 | 600 | 6 | Genetische Anpassung | Was abgeschossen wird, wächst nach. |
| **Säureschleuder** | Spezial | 3 | 8 | 2.500 | 3 | Massenbombardement | Gegen Städte, nicht gegen Schiffe. |
| **Regenerator** | Support | 4 | 3 | 880 | 4 | Genidentifikation | Heilt, was neben ihm fliegt. |
| **Symbiosekreuzer** | Linie | 4 | 9 | 1.100 | 5 | Klonbevölkerung | Zwei Organismen, ein Kommando. |
| **Herzschiff** | Linie | 5 | 12 | 1.900 | 4 | Digitale Seelen | Wer es trifft, trifft die ganze Flotte. |
| **Mutterschiff** | Träger | 5 | 12 | 3.500 | 4 | Stealth-Jäger | Setzt Schwärme frei, statt sie zu tragen. |
| **Lebensraum** | Kapital | 6 | 16 | 3.300 | 4 | Vollterraforming | Ein Habitat, das fliegen kann. |
| **Weltkörper** | Kapital | 8 | 26 | 9.000 | 3 | Planetenkonstruktion | Ein Mond mit Nervensystem. |
| **Weltfresser** | Spezial | 9 | 20 | 35.000 | 3 | Nova-Kanone | Frisst Systeme, nicht Schiffe. |

## Kristallin (KRI) – 15 Klassen

Rümpfe wachsen aus einem Kristallkern: langsamer und teurer, dafür hart und mit Schilden, die sich selbst nachziehen. Ein kristallines Schiff ändert seine Form über Jahrhunderte, nicht über Werftzyklen.

Rassenwerte: Hüllenstärke +10 % · Schildstärke +20 % · Panzerungsbonus +30 % · Schildregeneration +10 % · Geschwindigkeit -1

| Klasse | Rolle | Stufe | Slots | Baukosten | Speed | Tech-Voraussetzung | Beschreibung |
|---|---|---:|---:|---:|---:|---|---|
| **Splitter** | Aufklärung | 1 | 0 | 60 | 8 | Korvettenrumpf | Bricht ab und berichtet. |
| **Nadelschwarm** | Jäger | 1 | 1 | 100 | 7 | Kohärenzlaser | Viele Spitzen, ein Ziel. |
| **Prisma** | Eskorte | 1 | 2 | 240 | 6 | Korvettenrumpf | Teilt Licht und Geschosse. |
| **Kristallgarten** | Zivil | 1 | 2 | 600 | 4 | Atmosphärenanalyse | Eine Kolonie, die blüht. |
| **Speer** | Jäger | 2 | 1 | 155 | 6 | Gaslaser | Ein Wurf, der durch zwei Rümpfe geht. |
| **Facettenschiff** | Eskorte | 2 | 4 | 460 | 5 | Fregattenrumpf | Jede Fläche ein Spiegel. |
| **Ader** | Zivil | 2 | 4 | 850 | 3 | Containersystem | Fracht fließt, statt zu liegen. |
| **Achat** | Linie | 3 | 6 | 850 | 5 | Zerstörerrumpf | Wächst um Treffer herum. |
| **Resonanzschiff** | Support | 3 | 5 | 2.900 | 4 | Hyperfunk | Stimmt Flotten aufeinander ab. |
| **Drusenkreuzer** | Linie | 4 | 10 | 1.600 | 4 | Kreuzerrumpf | Ein Kristall mit Waffen. |
| **Schwarmkuppel** | Träger | 5 | 12 | 5.200 | 3 | Graviton-Impulsor | Setzt Nadelnester frei statt Jäger. |
| **Kristallkathedrale** | Kapital | 6 | 18 | 4.700 | 3 | Schlachtschiffrumpf | Ein Bauwerk, das fliegt. |
| **Monolith** | Kapital | 8 | 28 | 13.000 | 2 | Leviathanrumpf | Unbeweglich, auch in Bewegung. |
| **Singularitätskristall** | Spezial | 9 | 22 | 45.000 | 2 | Schwarze-Loch-Kanone | Ein Riss, der zur Waffe wurde. |
| **Urkristall** | Kapital | 10 | 42 | 33.000 | 2 | Mobile Festung | Der erste Stein, der dachte. |

