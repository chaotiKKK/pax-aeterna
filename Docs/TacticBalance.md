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
- Produktionsmatrix: 9.216 Kämpfe über `Pax.Campaign.Balance.CampaignMatrix`
  (32 Seeds je Zelle, echte 3×3-Kampagnenhüllen).

| Achse | Messbereich | Bewertung |
| --- | --- | --- |
| Doktrin aggregiert (alle Rassen/Profile) | 47,5–50,7 % | im 33–67-%-Band |
| Rasse × Doktrin | 41,1–55,1 % | im 33–67-%-Band |
| Rassenpaar × Doktrin | 34,8–66,9 % | im 33–67-%-Band |
| Einzelne Rassenpaar × Taktik-Zelle | 7,5–91,0 % | 48 Zellen außerhalb 33–67 %, keine außerhalb 5–95 % |
| Produktionsmatrix | 45,7–50,0 % je Rasse; 47,7–49,1 % je Taktik | `pass=true`, keine Pathologie |

Die 48 Detailzellen außerhalb des engeren Ziels sind **Rassen-×-Taktik-Konter**,
keine Durchschnittsdominanz. Sie sind vollständig in
`Docs/quality/balance/native-outliers.csv` aufgeführt. Eine Garantie von
33–67 % für jede geordnete Detailzelle würde eine Modelländerung
(Schadensvarianz, größere Hüllenpools oder Fokusfeuer-Streuung) erfordern und
ist als offene Entscheidung dokumentiert, nicht eigenmächtig eingebaut.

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

1. **Detail-Hard-Counter:** 48 von 432 Zellen liegen außerhalb 33–67 %, aber
   keine außerhalb 5–95 %. Ursache ist die diskrete Salven-/Kill-Auflösung; eine
   Modelländerung wäre nötig, um sie zu glätten.
2. **Profil-AI:** `standard`, `aggressive`, `defensive` teilen dieselbe
   Eröffnungsgeometrie und sind Kalibrierungslabels, keine eigenen AI-Verhalten.
3. **Crew/Munition:** Die Simulation verbraucht beides nicht als Attrition; die
   Endwerte sind überlebende Besatzung/Munition, keine Wirtschaftssimulation.
4. **Flottengröße:** Harness 6×6, Produktionsmatrix 3×3. Beide Werte sind
   getrennt ausgewiesen.
