# Kampfbudget

Verbindliche Zielwerte für Schaden und Verteidigung. Maschinenlesbar liegt das Budget in
`data/budget.json`; die Werte der einzelnen Forschungen in `data/research.json` werden dagegen
geprüft (`node tools/generate-docs.mjs`).

## 1. Die gemeinsame Skala

Schaden wird in **Schadenspunkten (SP)** gemessen. Ein Waffenmodul der Stufe T verursacht den
folgenden Schaden **pro Kampfrunde** – bei Familienfaktor 1,0:

| Stufe | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| SP/Runde | 40 | 46 | 55 | 67 | 81 | 99 | 121 | 148 | 182 | 221 |

Die Leiter wächst um etwa 21 % je Stufe, also 5,5-fach über den gesamten Baum. Das ist bewusst
deutlich flacher als die Hüllenkurve (110-fach): Der Zuwachs kommt über die **Zahl der Slots**
(2 → 40), nicht über den Schaden des einzelnen Moduls.

## 2. Familienfaktoren

Jede Waffenlinie rechnet auf derselben Leiter und unterscheidet sich nur über einen Faktor und
einen Preis in Reichweite, Durchdringung oder Nebenwirkung.

Jede Familie gehört genau einer Bauweise – was Terranisch schießt, kann Kristallin nicht forschen und
umgekehrt. Welche Rasse welche Linie besitzt, steht in `07_rassen.md`.

| Familie | Rasse | Faktor | Reichweite | Profil |
|---|---|---:|---:|---|
| Ion | Organisch | 0,35 | 2 | schwacher Schaden, Wirkung über Systemausfall |
| Jäger | Organisch | 0,80 | 2 | Staffel, abhängig vom Träger |
| Plasma | Organisch | 0,90 | 2 | plus Nachschaden über zwei Runden |
| Maser | Kristallin | 0,85 | 3 | Trefferchance und Systemausfall statt Härte |
| Laser | Kristallin | 1,00 | 4 | größte Reichweite, keine Durchdringung |
| Graviton | Kristallin | 1,25 | unbegrenzt | ignoriert Panzerung vollständig, erst ab Stufe 5 |
| Kinetik | Terranisch | 1,15 | 1 | muss auf Schlagdistanz, durchdringt Panzerung |
| Torpedo | Terranisch | 1,30 | 3 | höchster Schaden, wird von Punktverteidigung abgefangen |
| Bomber | Terranisch | 1,50 | 2 | Staffel gegen Großschiffe |

Der Spread liegt bei **4,3 : 1** (Ion bis Bomber). Vorher lag er bei 99 : 1 – eine Laserwaffe war
schlicht 45-mal schlechter als ein Torpedo desselben Forschungsaufwands.

## 3. Salve

**Eine Salve ist die Zahl der Treffer, die ein Modul pro Kampfrunde abfeuert.**

```
Schaden pro Runde = Schaden je Treffer × Salven × Trefferquote
```

Nur Torpedos haben mehr als eine Salve (2 → 6). Deshalb **sinkt** der Schaden je Treffer mit
steigender Stufe, während der Schaden pro Runde steigt:

| Stufe | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Treffer je Runde | 2 | 2 | 3 | 3 | 4 | 4 | 6 | 6 |
| Schaden je Treffer | 26 | 30 | 24 | 29 | 26 | 32 | 26 | 32 |
| **SP/Runde** | **52** | **60** | **72** | **87** | **104** | **128** | **156** | **192** |

Der Grund ist Punktverteidigung: Sie fängt **Treffer** ab, nicht Schadenspunkte. Ein Schwarm aus
sechs Treffern verliert gegen dichte Abwehr mehr als ein einzelner schwerer Treffer – und gegen
ungeschützte Ziele entsprechend mehr.

## 4. Reichweite

Gefechte laufen auf **vier Bändern**. Ein Gefecht beginnt auf Band 4; jedes Schiff entscheidet pro
Runde, ob es ein Band näher herangeht, die Distanz hält oder sich löst. Eine Waffe feuert nur, wenn
das aktuelle Band ≤ ihrer Reichweite ist. `99` bedeutet unbegrenzt.

| Familie | Reichweite | Bedeutung |
|---|---:|---|
| Kinetik | 1 | muss drei Runden unter Feuer heran, bevor sie trifft |
| Ion, Plasma, Jäger, Bomber | 2 | Nah- und Mittelbereich |
| Maser, Torpedo | 3 | mittlere Distanz |
| Laser | 4 | feuert ab der ersten Runde |
| Graviton | 99 | trifft ohne Reichweitenlimit |

Damit ist Reichweite der eigentliche Preis der Familien: Kinetik verursacht 15 % mehr Schaden als
Laser, muss dafür aber drei Runden einstecken, bevor sie zurückschlägt.

## 5. Die drei Verteidigungsschichten

Ein Treffer läuft immer in dieser Reihenfolge: **Schild → Panzerung → Hülle**.

```
schildDurch = Treffer × Schilddurchdringung / 100
amSchild    = min(Schild, Treffer − schildDurch)
rest        = Treffer − amSchild
panzerEff   = Panzerung × (1 − Panzerdurchdringung / 100)
huelle     -= rest × (1 − panzerEff / (panzerEff + 1000))
```

**Schild** ist ein Puffer, 1 SP absorbiert 1 SP. Er regeneriert `schildRegeneration` Prozent pro
Runde (Basis 5 %). `schildSchichten` multipliziert die Regeneration – jede Schicht lädt parallel.
`schildDurchdringung` lässt einen Anteil am Schild vorbei.

**Panzerung** ist eine prozentuale Reduktion mit Sättigung:

| Panzerung | 100 | 140 | 180 | 230 | 290 | 370 | 460 | 580 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Reduktion | 9 % | 12 % | 15 % | 19 % | 23 % | 27 % | 32 % | 37 % |

`panzerDurchdringung` senkt die wirksame Panzerung, bevor die Formel greift – 50 % Durchdringung
gegen 580 Panzerung lässt 290 übrig, also 23 % statt 37 %.

**Hülle** ist der Rest. Bei 0 ist das Schiff zerstört.

## 6. Zielwerte der Verteidigung

| Stufe | Hülle | Schild | Panzerung | Reduktion |
|---|---:|---:|---:|---:|
| 1 | 100 | 40 | 100 | 9 % |
| 2 | 180 | 70 | 140 | 12 % |
| 3 | 320 | 125 | 180 | 15 % |
| 4 | 560 | 220 | 230 | 19 % |
| 5 | 950 | 370 | 290 | 23 % |
| 6 | 1.600 | 620 | 370 | 27 % |
| 7 | 2.600 | 1.000 | 460 | 32 % |
| 8 | 4.200 | 1.600 | 580 | 37 % |
| 9 | 6.800 | – | – | – |
| 10 | 11.000 | – | – | – |

Die drei Rassen rechnen mit denselben Formeln, aber eigenen Werten. Ziel-TTK je Rasse steht als
`rassenZielTtk` in `data/budget.json` und wird gegen die Rassenwerte aus `data/races.json` geprüft;
die Rechnung selbst zeigt `design/05_module.md`.

Keine dieser Schwellen ist im Code festgeschrieben: `budget.json → rassenBalance` hält `schlagkraft`
(zulässige Abweichung der Schlagkraft je 1.000 Credits), `luft` (zulässiger Abstand zwischen
gemessener und deklarierter Abweichung von Schlagkraft × TTK), `wege` (zulässiger Abstand der drei
Rassenwege in FP) und `ttkToleranz` (Rundung der TTK auf ganze Runden). Die gewollte Abweichung je
Rasse steht als Zahl samt Begründung in `races.json → balance`; erlaubt ist genau diese Abweichung
`± luft`. Gemessen wird der Abstand zur deklarierten Zahl, nicht zur Null; die Grenze gilt in beide
Richtungen. Warum auch eine Bewegung zur Mitte hin ein Fehler ist, steht in `design/07_rassen.md`.

Ebenso sind die Plausibilitätsschwellen der Daten selbst Konfiguration. `budget.json → pruefungen`
hält `schadenToleranz`, `schildToleranz`, `modulpreisToleranz`, `modulMedianToleranz`,
`modulJeSlot`, `rumpfJeSlot`, `rumpfPreisAbfallWarn`, `rumpfPreisAbfallFehler`,
`unterhaltVielfaches` und `deckelAbstand`. Im Generator steht keine dieser Zahlen; jede Meldung nennt
ihren Schlüssel und den aktuell geltenden Wert. Wer eine Grenze verschieben will, verschiebt sie in
der Datei – nicht im Code.

**Deklarierte Ausnahmen.** Zwei Prüfungen lassen eine begründete Ausnahme im Datensatz zu, statt
einen Hinweis dauerhaft stehen zu lassen:

- Ein Rumpf darf mit `preisAusnahme` (`abfall`, `grund`) unter dem Preis je Slot des nächstkleineren
  Rumpfs derselben Rolle liegen. Der Generator vergleicht die Messung mit dem deklarierten Abfall;
  weicht sie ab, meldet er eine auseinanderlaufende Absicht. Ohne Deklaration bleibt es beim Hinweis.
- Ein Deckel-Schlüssel darf mit `deckelGrund` und `deckelStand` als „dicht am Deckel, aber gewollt“
  markiert werden. Ändert sich die Summe der Linienmaxima, meldet der Lauf die Abweichung vom
  dokumentierten Stand. Ein `deckelGrund` ohne `deckelStand` ist ein Fehler, weil die Ausnahme dann
  nicht prüfbar wäre.

Beides sind Ausnahmen von einer Regel, nicht ihre Abschaffung: Die harte Grenze gilt weiter, die
Ausnahme erklärt nur den Graubereich darunter – und sie veraltet sichtbar, sobald sich die Daten
bewegen.

Regel: **Schildstärke = 39 % der Hüllenpunkte derselben Stufe.** Damit bleibt das Verhältnis der
Schichten über den ganzen Baum konstant, statt dass Schilde ab Stufe 5 bedeutungslos werden.

## 7. Was ein Gefecht dauert

Zielwert sind **6 Runden** für ein Duell gleicher Stufe. Angenommen wird, dass die Hälfte der Slots
Waffen trägt und die Trefferquote 75 % beträgt.

**Stufe 1** – Korvette (2 Slots, 1 Laser à 40 SP) gegen Korvette (Hülle 100, Schild 40, Panzerung 100):

- 40 × 0,75 = 30 SP/Runde
- Runde 1: Schild 40 → 10 · Runde 2: Schild bricht, 20 × 0,91 = 18 auf die Hülle
- danach 27 SP/Runde gegen 82 Hüllenpunkte → drei weitere Runden
- **Ergebnis: 5 Runden**

**Stufe 8** – Leviathan (26 Slots, 13 Laser à 148 SP) gegen Leviathan (Hülle 4.200, Schild 1.600, Panzerung 580):

- 13 × 148 × 0,75 = 1.443 SP/Runde
- Runde 1: Schild 1.600 → 157 · Runde 2: 157 fallen, 1.286 × 0,63 = 813 auf die Hülle
- danach 909 SP/Runde gegen 3.387 Hüllenpunkte → vier Runden
- **Ergebnis: 6 Runden**

## 8. Geltungsbereich

Das Budget gilt für **Schiff gegen Schiff**. Die planetaren Werte – `planetenschaden`,
`gebaeudeschaden`, `bevoelkerungToetung`, `orbitalabwehr`, `systemverteidigung` – messen gegen
Kolonieinfrastruktur und Truppen, nicht gegen Hüllenpunkte, und folgen einer eigenen Skala. Sie
werden hier nicht normiert.

## 9. Preisregel und Masse

Zwei Regeln verbinden die Module mit dem Budget, statt Zahlen frei zu wählen.

**Preis.** Ein Waffenmodul kostet, was sein Schaden wert ist, plus Aufschlag für Reichweite:

```
kosten = Schaden(Stufe 1) / 0,32 × (1 + 0,05 × (Reichweite − 1))    (gerundet auf 5 FP)
```

Die beiden Konstanten der Formel sind keine Literale dieses Dokuments, sondern Werte aus
`data/balance.json → modulRegel` (`schadenProCredit`, `reichweiteGewicht`); die Rundungsstufe steht
dort als `kostenRundung`. Wer sie ändert, ändert sie in der Datei.

Damit liegt jede Familie bei rund 320 Schaden je 1.000 FP; wer weiter schießen kann, zahlt dafür.
Der Preis wächst mit der Stufe um 1,21 – im Takt der Schadensleiter, damit das Verhältnis über alle
zehn Stufen konstant bleibt. Vorher lagen Kinetik und Ion bei 418 und 156 Schaden je 1.000 FP,
heute zwischen 276 und 317.

**Masse.** Jedes Modul wiegt, jeder Rumpf trägt (`masse` in `data/ships.json`, Richtwert 2,5 je Slot):

```
speed_eff = speed × (1 − 0,4 × Masse / Traglast)
```

Voll beladen bleibt 60 % der Nenngeschwindigkeit, halb beladen 80 %. Ein Kreuzer mit vier schweren
Kinetikmodulen ist damit langsamer als einer mit Lasern – Slots und Tempo sind zwei getrennte Preise.

## 10. Was das Budget nicht regelt

- **Modulkosten und Slotgrößen** sind inzwischen abgeleitet (§9), nicht mehr offen.
  Was fehlt, ist die Bauzeit: Ein Modul braucht Slots, Credits und Masse, aber keine Werftzeit.
- **Trefferchance im Detail.** Die 75 % sind eine Annahme für die Beispielrechnung; die
  Forschungswerte `trefferchance` verschieben sie.
- **Flottenkampf.** Mehrere Schiffe pro Seite, Zielwahl und Fokusfeuer ändern die Dauer, nicht die
  Skala.
