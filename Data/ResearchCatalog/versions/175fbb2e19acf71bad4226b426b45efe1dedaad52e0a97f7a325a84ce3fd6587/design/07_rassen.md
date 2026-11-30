# Rassen

> Automatisch erzeugt aus `data/races.json, data/meta.json, data/budget.json und data/research.json`. Nicht direkt bearbeiten – `node tools/generate-docs.mjs` ausführen.

Drei Bauweisen, drei Doktrinen. Gemeinsam ist allen das Fundament – Hülle, Panzerung, Antrieb, Schilde, Wirtschaft. Getrennt ist alles, was schießt: Jede Rasse besitzt drei Waffenlinien, die keine andere erforschen kann, dazu einen Rassenweg und drei eigene Gebäude. Die Tabelle prüft, ob das aufgeht: **Schlagkraft** und **Forschungsinvestition** sind vergleichbar, die **Härte** ist bewusst nicht gleich.

Schlagkraft heißt: bestes Modul der Rasse auf Stufe 8 je Slot, multipliziert mit den Slots, die 1.000 Credits im Median an Rumpf kaufen. Das ist der Wert, der im Gefecht zählt – er lässt sich nicht durch teure Forschung erkaufen.

| Rasse | Waffenlinien | Reichweite | Schaden je 1.000 Cr | TTK | Speed (Median) | Waffen-FP | Weg-FP | Abweichung |
|---|---|---|---:|---:|---:|---:|---:|---:|
| **Terranisch** (TER) | kinetik, torpedo, bomber | 1–3 | 756 | 6 | 4 | 44.245 | 3.085 | +2,5 % |
| **Organisch gewachsen** (ORG) | plasma, ion, jaeger | 2 | 761 | 5 | 4 | 44.245 | 3.085 | -14,1 % |
| **Kristallin** (KRI) | laser, maser, graviton | 3–4 | 696 | 7 | 3 | 58.705 | 3.085 | +10,1 % |

## Terranisch (TER) – 26 Klassen

Reichweite durch Torpedos, Wucht durch Kinetik, Schlagkraft durch Bomber. Terranisch gewinnt das Gefecht, das es vorher geplant hat.

Rassenwerte: — die Basis

### Waffen

| Familie | Profil | Reichweite | Modul | Slots | Schaden St. 8 | je Slot |
|---|---|---:|---|---:|---:|---:|
| **kinetik** | härterer Treffer, muss auf Schlagdistanz | 1 | Kinetikmodul | 1 | 170 | 170 |
| **torpedo** | höchster Schaden pro Runde, wird von Punktverteidigung abgefangen | 3 | Torpedorampe | 2 | 192 | 96 |
| **bomber** | Staffel gegen Großschiffe | 2 | Bomberbucht | 2 | 222 | 111 |

### Rassenweg: Serienfertigung

| Stufe | Projekt | Kosten | Wirkung |
|---:|---|---:|---|
| 1 | **Normteile** | 40 | Produktion 5 · Bauzeit +3 % |
| 2 | **Fließband** | 85 | Produktion 10 · Bauzeit +6 % |
| 3 | **Werftstandorte** | 175 | Produktion 15 · Dockplätze 1 |
| 4 | **Mobilbauweise** | 370 | Produktion 20 · Bauzeit +9 % |
| 5 | **Serienwerft** | 780 | Produktion 25 · Dockplätze 2 |
| 6 | **Kriegsproduktion** | 1.635 | Produktion 30 · Bauzeit +12 % |

### Gebäude

| Gebäude | Stufe | Baukosten | Unterhalt | Wirkung | Tech |
|---|---:|---:|---:|---|---|
| **Garnison** | 2 | 250 | 3 | Bodentruppen 25 · Moral +4 % | Planetare Verteidigung |
| **Serienwerft** | 3 | 600 | 6 | Produktion 50 | Werftstandorte |
| **Ingenieursakademie** | 3 | 600 | 6 | Forschungspunkte 40 | Fließband |

26 Schiffsklassen in 9 Rollen (Aufklärung, Jäger, Eskorte, Linie, Träger, Kapital, Zivil, Support, Spezial). Die vollständigen Listen stehen in `03_schiffe.md`.

## Organisch gewachsen (ORG) – 16 Klassen

Säure und Nervengift auf kurze Distanz, Schwärme statt Geschwader. Organisch gewinnt das Gefecht, das lange dauert.

Rassenwerte: Hüllenstärke +10 % · Schildstärke -40 % · Panzerungsbonus -60 % · Heilung (Runden) 1

### Waffen

| Familie | Profil | Reichweite | Modul | Slots | Schaden St. 8 | je Slot |
|---|---|---:|---|---:|---:|---:|
| **plasma** | Grundschaden plus Nachschaden über zwei Runden | 2 | Plasmamodul | 1 | 133 | 133 |
| **ion** | schwacher Schaden, Wirkung über Systemausfall | 2 | Ionenmodul | 1 | 52 | 52 |
| **jaeger** | Staffel, abhängig vom Träger | 2 | Jägerbucht | 2 | 118 | 59 |

### Rassenweg: Brutzyklen

| Stufe | Projekt | Kosten | Wirkung |
|---:|---|---:|---|
| 1 | **Sporenkultur** | 40 | Nahrung 20 · Bevölkerungswachstum +3 % |
| 2 | **Brutkammern** | 85 | Nahrung 35 · Bevölkerungswachstum +5 % |
| 3 | **Selbstheilung** | 175 | Heilung (Runden) 1 · Nahrung 50 |
| 4 | **Nährschleim** | 370 | Nahrung 70 · Bevölkerungswachstum +8 % |
| 5 | **Regenerationsknoten** | 780 | Heilung (Runden) 2 · Hüllenregeneration +5 % |
| 6 | **Volkskörper** | 1.635 | Nahrung 110 · Bevölkerungswachstum +12 % |

### Gebäude

| Gebäude | Stufe | Baukosten | Unterhalt | Wirkung | Tech |
|---|---:|---:|---:|---|---|
| **Brutkammer** | 2 | 250 | 3 | Bevölkerungswachstum +20 % · Moral -3 % | Kryoschlaf |
| **Nährschleimbecken** | 3 | 600 | 6 | Nahrung 40 | Treibhausgase |
| **Herzbaum** | 4 | 1.400 | 12 | Heilung (Runden) 1 · Bevölkerungswachstum +10 % | Regeneration |

16 Schiffsklassen in 9 Rollen (Aufklärung, Jäger, Eskorte, Linie, Träger, Kapital, Zivil, Support, Spezial). Die vollständigen Listen stehen in `03_schiffe.md`.

## Kristallin (KRI) – 15 Klassen

Laser und Maser mit Reichweite, Graviton gegen alles Gepanzerte. Kristallin gewinnt das Gefecht, in dem es stehen bleibt.

Rassenwerte: Hüllenstärke +10 % · Schildstärke +20 % · Panzerungsbonus +30 % · Schildregeneration +10 % · Geschwindigkeit -1

### Waffen

| Familie | Profil | Reichweite | Modul | Slots | Schaden St. 8 | je Slot |
|---|---|---:|---|---:|---:|---:|
| **laser** | Reichweite und Genauigkeit, keine Durchdringung | 4 | Lasermodul | 1 | 148 | 148 |
| **maser** | etwas schwächer, dafür Trefferchance und Systemausfall | 3 | Masermodul | 1 | 126 | 126 |
| **graviton** | ignoriert Panzerung vollständig, erst ab Stufe 5 | unbegrenzt | Gravitonwerfer | 3 | 185 | 62 |

### Rassenweg: Resonanz

| Stufe | Projekt | Kosten | Wirkung |
|---:|---|---:|---|
| 1 | **Kristallgitter** | 40 | Schildschichten 1 · planetarer Schild +5 % |
| 2 | **Resonanzkammer** | 85 | Schildschichten 2 · Schildregeneration +10 % |
| 3 | **Schichtharmonie** | 175 | Schildschichten 3 · planetarer Schild +10 % |
| 4 | **Gitterwachstum** | 370 | Schildschichten 4 · Schildregeneration +20 % |
| 5 | **Kristallherz** | 780 | Schildschichten 5 · planetarer Schild +20 % |
| 6 | **Vollresonanz** | 1.635 | Schildschichten 6 · Schildregeneration +30 % |

### Gebäude

| Gebäude | Stufe | Baukosten | Unterhalt | Wirkung | Tech |
|---|---:|---:|---:|---|---|
| **Kristallgarten** | 2 | 250 | 3 | Nahrung 30 · Klimastufen 1 | Biosphären-Impfung |
| **Resonanzhalle** | 3 | 600 | 6 | Forschungspunkte 40 | Hyperfunk |
| **Schilddom** | 4 | 1.400 | 12 | planetarer Schild +50 % | Planetarer Schild I |

15 Schiffsklassen in 9 Rollen (Aufklärung, Jäger, Eskorte, Linie, Träger, Kapital, Zivil, Support, Spezial). Die vollständigen Listen stehen in `03_schiffe.md`.

## Die dokumentierte Asymmetrie

Die Spalte *Abweichung* ist die einzige Zahl hier, die kein Gleichstand sein soll: Sie vergleicht Schlagkraft × TTK mit dem Mittel aller drei Rassen. Dass sie nicht null ist, ist entschieden, nicht übersehen – und steht als Zahl samt Begründung in `data/races.json` (`balance`). Die Grenze ist keine feste Zahl: Sie ergibt sich aus der deklarierten Abweichung plus `budget.json → rassenBalance.luft` (8 Punkte) – Terranisch ±10 %, Organisch gewachsen ±22 %, Kristallin ±18 %. Fehlt die Begründung oder wächst eine Abweichung über ihre Grenze, bricht der Lauf ab; liegt die Messung mehr als 4 Punkte neben der Absicht, gibt es einen Hinweis. Eine stille Verschiebung ist damit ausgeschlossen.

**Terranisch:** 2,5 % – Sein bestes Modul (Kinetik) ist das stärkste Einzelmodul je Slot aller drei Rassen, seine Rümpfe liefern je Credit aber die wenigsten Slots. Die Abweichung stammt deshalb allein aus der Schlagkraft – die Härte liegt im Mittel.

**Organisch gewachsen:** -14,1 % – Stirbt zwei Runden früher, hat dafür die höchste Schlagkraft je Credit und die meisten Slots je Credit. Heilung verschiebt den Rand, deckt die Lücke nicht – dafür bräuchte es 25 % Hülle je Runde.

**Kristallin:** 10,1 % – Die härteste Rasse (TTK 7) zahlt mit einem Drittel mehr Waffen-FP und der langsamsten Flotte: Median-Speed 3 gegen 4.

Zwei Dinge wurden bewusst **nicht** nachjustiert. Erstens Organisch: Die 14,1 % kommen allein aus der Härte, die Schlagkraft je Credit ist die höchste von allen dreien (761). Die Heilung deckt die Lücke nicht – für TTK 6 bräuchte die Rasse rund 1.171 Hüllenpunkte Reparatur je Runde, 25 % ihrer Hülle. Zweitens Kristallin: Die 10,1 % sind der Preis für TTK 7; die Rasse zahlt ihn mit 33 % mehr Waffen-FP als Terranisch und dem langsamsten Median-Speed. Ein Eingriff an den Familienfaktoren würde die Preisregel aushebeln – Plasma mit Laser-Faktor wäre bei kürzerer Reichweite gleich stark und zusätzlich mit Nachschaden. Wer die Abweichung wirklich verkleinern will, dreht an `budget.json → rassenZielTtk` (Härte) oder an den Rumpfpreisen (Slots je Credit) und zieht `balance` in `races.json` nach.
