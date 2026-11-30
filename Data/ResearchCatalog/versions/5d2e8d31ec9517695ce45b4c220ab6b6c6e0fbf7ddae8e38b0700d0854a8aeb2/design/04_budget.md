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

| Familie | Faktor | Reichweite | Profil |
|---|---:|---:|---|
| Ion | 0,35 | 2 | schwacher Schaden, Wirkung über Systemausfall |
| Jäger | 0,80 | 2 | Staffel, abhängig vom Träger |
| Maser | 0,85 | 3 | Trefferchance und Systemausfall statt Härte |
| Plasma | 0,90 | 2 | plus Nachschaden über zwei Runden |
| Laser | 1,00 | 4 | größte Reichweite, keine Durchdringung |
| Kinetik | 1,15 | 1 | muss auf Schlagdistanz, durchdringt Panzerung |
| Graviton | 1,25 | unbegrenzt | ignoriert Panzerung vollständig, erst ab Stufe 5 |
| Torpedo | 1,30 | 3 | höchster Schaden, wird von Punktverteidigung abgefangen |
| Bomber | 1,50 | 2 | Staffel gegen Großschiffe |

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

## 9. Was das Budget nicht regelt

- **Modulkosten und Slotgrößen.** Das Budget sagt, wie viel Schaden ein Modul macht, nicht wie viele
  Slots es belegt oder was es kostet. Das ist der nächste Schritt.
- **Trefferchance im Detail.** Die 75 % sind eine Annahme für die Beispielrechnung; die
  Forschungswerte `trefferchance` verschieben sie.
- **Flottenkampf.** Mehrere Schiffe pro Seite, Zielwahl und Fokusfeuer ändern die Dauer, nicht die
  Skala.
