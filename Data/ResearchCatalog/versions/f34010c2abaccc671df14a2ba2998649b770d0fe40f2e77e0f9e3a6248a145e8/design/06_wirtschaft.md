# Wirtschaftliche Plausibilität

> Automatisch erzeugt aus `data/balance.json und data/buildings.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Kein Modell, sondern eine Rechnung: Unterhalt je Gebäudestufe gegen die Baukosten, dazu die Summe der Wirkungen je Stufe. Zeigt, ob große Gebäude billiger zu halten sind als kleine und wo die Erträge springen.

| Stufe | Baukosten | Unterhalt | Unterhalt je 100 Baukosten |
|---:|---:|---:|---:|
| 1 | 100 | 1 | 1.00 |
| 2 | 250 | 3 | 1.20 |
| 3 | 600 | 6 | 1.00 |
| 4 | 1.400 | 12 | 0.86 |
| 5 | 3.200 | 25 | 0.78 |
| 6 | 7.500 | 55 | 0.73 |
| 7 | 18.000 | 120 | 0.67 |

| Ertragsschlüssel | Gebäude mit Wert | Summe | Höchstwert |
|---|---:|---:|---:|
| **Forschungspunkte** | 14 | 693 | 180 |
| **Erz** | 9 | 495 | 140 |
| **Credits** | 9 | 435 | 110 |
| **Orbitalabwehr** | 9 | 1.335 | 350 |
| **Wohnraum** | 8 | 152 | 45 |
| **Nahrung** | 7 | 253 | 85 |
| **Energie** | 7 | 2.770 | 1500 |
| **Produktion** | 7 | 610 | 260 |
| **Sichtweite** | 7 | 19 | 8 |
| **max. Rumpfgröße (Slots)** | 6 | 83 | 40 |
| **Dockplätze** | 6 | 17 | 6 |
| **Versorgungsreichweite** | 6 | 8 | 2 |
| **Bodentruppen** | 5 | 245 | 120 |
| **Klimastufen** | 5 | 6 | 2 |
| **Verwaltungskapazität** | 4 | 14 | 7 |
| **Handelsrouten** | 3 | 3 | 1 |
| **Lagerkapazität** | 3 | 6.000 | 4000 |
| **Agenten** | 3 | 4 | 2 |
| **Reparatur je Runde** | 3 | 100 | 50 |
| **Systemverteidigung** | 3 | 600 | 400 |
| **Flottenkapazität** | 3 | 6 | 3 |
| **Heilung (Runden)** | 2 | 2 | 1 |
| **bewohnbare Planetklasse** | 1 | 4 | 4 |
| **Schiffe je Werftslot** | 1 | 1 | 1 |
| **Ziele je Schuss** | 1 | 3 | 3 |
| **koordinierte Schiffe** | 1 | 4 | 4 |
| **Verlangsamung** | 1 | 1 | 1 |
| **Treibstoff** | 1 | 60 | 60 |
| **Wasser** | 1 | 80 | 80 |
| **Sprungweite** | 1 | 1 | 1 |
| **Spionagekapazität** | 1 | 1 | 1 |
