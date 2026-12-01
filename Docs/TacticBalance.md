# Taktik-Balance: Rassen × Doktrinen

Dieses Dokument ist der Einstieg in den reproduzierbaren Balance-Guardrail.
Die vollständigen Messwerte, Zell-CSVs und die Bewertung jeder Kombination
stehen im generierten Report:

**[Docs/quality/balance/Balance-Report.md](quality/balance/Balance-Report.md)**

## Aktueller Messstand (2026-12-01)

- Kontrollierte Matrix: 3 Rassen × 3 Gegnerrassen × 4 Spieler- × 4
  Gegner-Doktrinen × 3 Profile × 200 Seeds × 3 Replikate = **259.200 Kämpfe**
  (6 Schiffe je Seite, echte Starterpakete).
- Referenzmatrix: dieselbe Matrix mit einer gemeinsamen Referenzhülle, um die
  Doktrinwirkung von den Rassenpaketen zu trennen.
- Produktionsmatrix: **2.304 gewertete Kämpfe** über
  `Pax.Campaign.Balance.CampaignMatrix` (8 Seeds je Zelle × 2 Seiten), echte
  3×3-Kampagnenhüllen; 0 ungültige Ergebnisse und 0 Determinismusfehler.

| Achse | Messbereich | Bewertung |
| --- | --- | --- |
| Doktrin aggregiert (alle Rassen/Profile) | 46,39–54,91 % | im 33–67-%-Band; 40–60-%-Ziel eingehalten |
| Rasse × Doktrin | 43,43–55,79 % | im 33–67-%-Band |
| Rassenpaar × Doktrin | 37,63–65,79 % | im 33–67-%-Band |
| Einzelne Rassenpaar × Taktik-Zelle | 32,00–68,17 % | 6 Zellen außerhalb 33–67 %, keine außerhalb 5–95 % |
| Produktionsmatrix | 45,05–51,04 % je Rasse; 45,83–53,12 % je Taktik | `pass=true`, 0 ungültige, 0 Determinismusfehler, keine Pathologie |

Die sechs verbleibenden Detailzellen sind **Randzellen**, keine strukturellen
Locks: maximal 1,17 Prozentpunkte Abweichung, alle 95-%-CIs schneiden das
33–67-%-Band, keine Near-Locks. Sie sind vollständig in
`Docs/quality/balance/native-outliers.csv` aufgeführt. Ursache ist die diskrete
Salven-/Kill-Auflösung: Ein Kandidatenlauf mit nur +1 Kristallin-Schild bzw.
+5 Kristallin-Hülle kippte sofort in 6,88 %/92,5 % bzw. 0 %/99,4 %. Deshalb
wurde keine rassenspezifische Sonderregel hart eingebaut; eine Modelländerung
(Schadensvarianz, größere Hüllenpools oder Fokusfeuer-Streuung) ist als offene
Entscheidung dokumentiert.

## Prüfungen des Harness

- **Hauptmatrix:** jede Doktrinpaarung über alle Rassen/Profile mit
  95-%-Wilson-CI vollständig in 33–67 %.
- **Rasse × Doktrin:** jede Taktik je Rasse in 33–67 %; die strengere
  Doktrinprüfung verlangt 40–60 %.
- **Rassenpaar × Doktrin:** Punktwert in 33–67 % (die CI steht im Report).
- **Detailzellen:** Near-Lock-Guard 5–95 %; jede Zelle außerhalb 33–67 % wird
  im Report und in `native-outliers.csv` ausgewiesen.
- **Replikate:** getrennte Seed-Blöcke, keine Seed-Überschneidung,
  unterscheidbare Matrizen; Replikate prüfen Telemetrie und Unabhängigkeit.
  Statistische Bandtests laufen auf dem Aggregat, nicht auf 200-Kampf-Zellen.
- **Determinismus:** derselbe Seed liefert Winner, Ticks und Damage identisch.
- **Metriken:** Ticks, Schiffsverluste, Crew, Munition und Ressourcen werden je
  Zelle geschrieben; die Plausibilitätsprüfung deckt 6 Schiffe je Seite ab.

## Reproduktion

```bash
# Kontrollierte Native-Matrix (Report-Hauptlauf)
./Tools/cmake/PaxSimTest/build-tactic-msvc/Release/PaxTacticBalance.exe \
  --seeds=200 --repeats=3 --seed-base=850000 --profiles=all \
  --loadout=native --out=Saved/Automation/TacticBalance-Native-6v6

# Referenzmatrix (isolierte Doktrinwirkung)
./Tools/cmake/PaxSimTest/build-tactic-msvc/Release/PaxTacticBalance.exe \
  --seeds=200 --repeats=3 --seed-base=840000 --profiles=all \
  --loadout=reference --out=Saved/Automation/TacticBalance-Reference-6v6

# Report und CSVs neu erzeugen
python -B Tools/balance/generate_balance_report.py
```

CI-Automation: `Tools/ci/run_tactic_balance.ps1` baut den Harness und führt die
Native-Matrix mit `pass`-, `replicatesPass`- und Audit-Prüfung aus.

## Offene Entscheidungen

1. **Detail-Randzellen:** 6 von 144 aggregierten Rassenpaar-×-Taktik-Zellen
   liegen maximal 1,17 pp außerhalb 33–67 %; 18 von 432 Profilzellen liegen
   außerhalb, keine außerhalb 5–95 %. Ursache ist die diskrete
   Salven-/Kill-Auflösung; eine Modelländerung wäre nötig, um sie zu glätten.
2. **Profil-AI:** `standard`, `aggressive`, `defensive` teilen dieselbe
   Eröffnungsgeometrie und sind Kalibrierungslabels, keine eigenen AI-Verhalten.
3. **Crew/Munition:** Die Simulation verbraucht beides nicht als Attrition; die
   Endwerte sind überlebende Besatzung/Munition, keine Wirtschaftssimulation.
4. **Flottengröße:** Harness 6×6, Produktionsmatrix 3×3. Beide Werte sind
   getrennt ausgewiesen.
