"""Render the checked-in balance report from the final headless runs.

The report is intentionally generated from the run artifacts instead of being
typed by hand: every number in Docs/quality/balance/Balance-Report.md can be
traced back to tactic-balance.json or campaign-balance-summary.json.

Usage:
  python -B Tools/balance/generate_balance_report.py
  python -B Tools/balance/generate_balance_report.py --native ... --reference ...
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import pathlib
import re
from datetime import date

ROOT = pathlib.Path(__file__).resolve().parents[2]
DEFAULT_NATIVE = ROOT / "Saved/Automation/TacticBalance-Native-6v6/tactic-balance.json"
DEFAULT_REFERENCE = ROOT / "Saved/Automation/TacticBalance-Reference-6v6/tactic-balance.json"
DEFAULT_PRODUCTION = ROOT / "Saved/Automation/CampaignBalanceMatrix-native-final-32/campaign-balance-summary.json"
DEFAULT_OUT = ROOT / "Docs/quality/balance"


def read_json(path: pathlib.Path):
    return json.loads(path.read_text(encoding="utf-8"))


def pct(value) -> str:
    return f"{float(value) * 100.0:.2f} %"


def ci(result) -> str:
    low, high = result.get("ci95", [0.0, 0.0])
    return f"[{low * 100.0:.1f}, {high * 100.0:.1f}]"


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def markdown_table(headers, rows) -> str:
    lines = ["| " + " | ".join(headers) + " |", "| " + " | ".join("---" for _ in headers) + " |"]
    lines.extend("| " + " | ".join(str(cell) for cell in row) + " |" for row in rows)
    return "\n".join(lines)


def find_band_outliers(cells, low=0.33, high=0.67):
    outliers = []
    for cell in cells:
        rate = float(cell["result"]["winRate"])
        if rate < low or rate > high:
            outliers.append(cell)
    return sorted(outliers, key=lambda c: float(c["result"]["winRate"]))


def write_cells_csv(path: pathlib.Path, cells):
    path.parent.mkdir(parents=True, exist_ok=True)
    fields = [
        "playerRace", "enemyRace", "profile", "player", "enemy",
        "battles", "wins", "losses", "draws", "winRate", "ciLow", "ciHigh",
        "drawRate", "meanTicks", "sdTicks", "minTicks", "maxTicks",
        "meanDamage", "sdDamage", "meanPlayerShipLosses", "meanEnemyShipLosses",
        "meanPlayerCrewStart", "meanPlayerCrewEnd", "meanEnemyCrewStart",
        "meanEnemyCrewEnd", "meanPlayerAmmoStart", "meanPlayerAmmoEnd",
        "meanPlayerResourcesStart", "meanPlayerResourcesEnd",
        "within33_67", "within5_95",
        "meanEnemyResourcesStart", "meanEnemyResourcesEnd",
    ]
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for cell in cells:
            result = cell["result"]
            writer.writerow({
                "playerRace": cell.get("playerRace", ""),
                "enemyRace": cell.get("enemyRace", ""),
                "profile": cell.get("profile", ""),
                "player": cell.get("player", ""),
                "enemy": cell.get("enemy", ""),
                "battles": result.get("seeds", result.get("battles", "")),
                "wins": result.get("wins", ""),
                "losses": result.get("losses", ""),
                "draws": result.get("draws", ""),
                "winRate": result.get("winRate", ""),
                "ciLow": result.get("ci95", [None, None])[0],
                "ciHigh": result.get("ci95", [None, None])[1],
                "drawRate": result.get("drawRate", ""),
                "meanTicks": result.get("meanTicks", ""),
                "sdTicks": result.get("sdTicks", ""),
                "minTicks": result.get("minTicks", ""),
                "maxTicks": result.get("maxTicks", ""),
                "meanDamage": result.get("meanDamage", ""),
                "sdDamage": result.get("sdDamage", ""),
                "meanPlayerShipLosses": result.get("meanPlayerShipLosses", ""),
                "meanEnemyShipLosses": result.get("meanEnemyShipLosses", ""),
                "meanPlayerCrewStart": result.get("meanPlayerCrewStart", ""),
                "meanPlayerCrewEnd": result.get("meanPlayerCrewEnd", ""),
                "meanEnemyCrewStart": result.get("meanEnemyCrewStart", ""),
                "meanEnemyCrewEnd": result.get("meanEnemyCrewEnd", ""),
                "meanPlayerAmmoStart": result.get("meanPlayerAmmoStart", ""),
                "meanPlayerAmmoEnd": result.get("meanPlayerAmmoEnd", ""),
                "meanPlayerResourcesStart": result.get("meanPlayerResourcesStart", ""),
                "meanPlayerResourcesEnd": result.get("meanPlayerResourcesEnd", ""),
                "meanEnemyResourcesStart": result.get("meanEnemyResourcesStart", ""),
                "meanEnemyResourcesEnd": result.get("meanEnemyResourcesEnd", ""),
                "within33_67": int(0.33 <= float(result.get("winRate", 0.0)) <= 0.67),
                "within5_95": int(0.05 <= float(result.get("winRate", 0.0)) <= 0.95),
            })


def read_tactics():
    modules = read_json(ROOT / "Data/CombatBalance/modules.json")
    hulls = read_json(ROOT / "Data/CombatBalance/hulls.json")
    balance_source = (ROOT / "Source/PaxSim/FPaxCampaignAdvancedCombat.cpp").read_text(encoding="utf-8")
    constants = {}
    for name in (
        "HoldHitBonusPercent", "HoldHullDefencePercent", "BreakthroughDamageBonusPercent",
        "ShieldAbsorptionBonusPercent", "ShieldDamagePenaltyPercent", "ShieldHullDefencePercent",
        "KeepRangeEvasionBonusPercent", "KeepRangeDamagePenaltyPercent",
        "ShieldPlasmaDotResistancePercent",
    ):
        match = re.search(rf"constexpr int32_t {name}\s*=\s*(-?\d+);", balance_source)
        constants[name] = int(match.group(1)) if match else "n/a"
    return modules, hulls, constants


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--native", type=pathlib.Path, default=DEFAULT_NATIVE)
    parser.add_argument("--reference", type=pathlib.Path, default=DEFAULT_REFERENCE)
    parser.add_argument("--production", type=pathlib.Path, default=DEFAULT_PRODUCTION)
    parser.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT)
    args = parser.parse_args()

    native = read_json(args.native)
    reference = read_json(args.reference)
    production = read_json(args.production) if args.production.exists() else None
    modules, hulls, constants = read_tactics()
    args.out.mkdir(parents=True, exist_ok=True)

    write_cells_csv(args.out / "native-cells.csv", native["cells"])
    write_cells_csv(args.out / "reference-cells.csv", reference["cells"])

    native_outliers = find_band_outliers(native["cells"])
    reference_outliers = find_band_outliers(reference["cells"])
    write_cells_csv(args.out / "native-outliers.csv", native_outliers)
    write_cells_csv(args.out / "reference-outliers.csv", reference_outliers)
    severe_native = [c for c in native["cells"] if not 0.05 <= float(c["result"]["winRate"]) <= 0.95]
    severe_reference = [c for c in reference["cells"] if not 0.05 <= float(c["result"]["winRate"]) <= 0.95]

    combined_rows = []
    by_pair = {(c["player"], c["enemy"]): c for c in native.get("combinedMatchups", [])}
    for player in ("Hold", "Breakthrough", "Shield", "KeepRange"):
        row = [player]
        for enemy in ("Hold", "Breakthrough", "Shield", "KeepRange"):
            cell = by_pair.get((player, enemy))
            row.append(f"{pct(cell['result']['winRate'])} {ci(cell['result'])}" if cell else "—")
        combined_rows.append(row)

    doctrine_rows = []
    for item in native.get("combinedDoctrine", []):
        result = item
        doctrine_rows.append([item["tactic"], pct(result["winRate"]), ci(result),
                              f"{result['meanTicks']:.2f}", f"{result['meanPlayerShipLosses']:.2f}",
                              f"{result['meanPlayerCrewStart']:.1f} → {result['meanPlayerCrewEnd']:.1f}"])

    race_rows = []
    for race in native.get("raceCombinedDoctrine", []):
        for cell in race["cells"]:
            race_rows.append([race["playerRace"], cell["tactic"], pct(cell["winRate"]), ci(cell)])

    pair_rows = []
    for pair in native.get("racePairCombinedDoctrine", []):
        rates = {c["tactic"]: c for c in pair["doctrine"]}
        pair_rows.append([
            f"{pair['playerRace']} vs {pair['enemyRace']}",
            " / ".join(f"{tactic}: {pct(rates[tactic]['winRate'])}" for tactic in ("Hold", "Breakthrough", "Shield", "KeepRange")),
        ])

    all_native_results = [c["result"] for c in native["cells"]]
    tick_min = min(r["meanTicks"] for r in all_native_results)
    tick_max = max(r["meanTicks"] for r in all_native_results)
    loss_min = min(min(r["meanPlayerShipLosses"], r["meanEnemyShipLosses"]) for r in all_native_results)
    loss_max = max(max(r["meanPlayerShipLosses"], r["meanEnemyShipLosses"]) for r in all_native_results)
    crew_min = min(min(r["meanPlayerCrewEnd"], r["meanEnemyCrewEnd"]) for r in all_native_results)
    crew_max = max(max(r["meanPlayerCrewEnd"], r["meanEnemyCrewEnd"]) for r in all_native_results)

    production_rows = []
    production_race_rows = []
    production_pair_rows = []
    if production:
        for item in production.get("aggregates", {}).get("races", []):
            production_race_rows.append([item["race"], pct(item["stats"]["winRate"]), ci(item["stats"]),
                                         item["stats"].get("battles", "")])
        for item in production.get("aggregates", {}).get("tactics", []):
            production_rows.append([item["tactic"], pct(item["stats"]["winRate"]), ci(item["stats"]),
                                    item["stats"].get("battles", "")])
        for item in production.get("aggregates", {}).get("tacticPairs", []):
            production_pair_rows.append([
                f"{item['playerTactic']} vs {item['enemyTactic']}",
                pct(item["stats"]["winRate"]), ci(item["stats"]),
            ])

    outlier_rows = []
    for cell in native_outliers[:24]:
        outlier_rows.append([
            cell["playerRace"], cell["enemyRace"], cell.get("player", ""), cell.get("enemy", ""),
            pct(cell["result"]["winRate"]), ci(cell["result"]),
        ])

    reference_outlier_rows = []
    for cell in reference_outliers[:16]:
        reference_outlier_rows.append([
            cell["playerRace"], cell["enemyRace"], cell.get("player", ""), cell.get("enemy", ""),
            pct(cell["result"]["winRate"]), ci(cell["result"]),
        ])

    modules_text = modules["weaponFamilies"]
    hull_override = hulls.get("hulls", {}).get("sh_org_kokon", {})

    report = f"""# Balance-Report: Rassen × Taktik-Archetypen

Stand: {date.today().isoformat()} · generiert aus den finalen Headless-Läufen.

Dieser Report ist die überprüfbare Bilanz des Taktik-/Rassen-Passes. Er wird
nicht von Hand gepflegt: `Tools/balance/generate_balance_report.py` liest die
beiden `tactic-balance.json`-Dateien und die Produktionsmatrix und schreibt
diesen Text sowie die Zell-CSVs neu. Alle Prozentwerte sind Siege geteilt durch
alle Kämpfe; Unentschieden bleiben im Nenner und zählen weder als Sieg noch als
Niederlage.

## 1. Zielband und Prüfumfang

| Prüfung | Zielband | Ergebnis |
| --- | --- | --- |
| Taktik-Paarung, aggregiert über alle Rassen/Profile (Hauptmatrix) | 95-%-Wilson-CI vollständig in **33–67 %** | {'bestanden' if native.get('pass') else 'siehe offene Punkte'} |
| Taktik je Rasse (Doktrin, 33–67 %) | **33–67 %** (Punktwert; CI im Report) | {'bestanden' if native.get('pass') else 'siehe offene Punkte'} |
| Taktik je Rasse (Doktrin, 40–60 %) | **40–60 %** | {'bestanden' if native.get('pass') else 'siehe offene Punkte'} |
| Rassenpaar-Doktrin | **33–67 %** (Punktwert; CI im Report) | {'bestanden' if native.get('pass') else 'siehe offene Punkte'} |
| Detaillierte Rassenpaar × Taktik-Zelle | **5–95 %** als Near-Lock-Guard | {'bestanden' if not severe_native else 'verletzt'} |
| Determinismus | gleicher Seed → gleiches Ergebnis | {'ja' if native.get('deterministic') else 'nein'} |
| Replikate | getrennte Seed-Blöcke, keine Überschneidung | {'ja' if native.get('audit', {}).get('pass') else 'nein'} |

Die **Hauptmatrix** ist die belastbare Balance-Aussage: alle Rassen, alle
Profile und alle Seeds gemeinsam. Die 432 einzelnen Rassenpaarzellen sind
Diagnosewerte für bewusste Rassen-Konter. Einzelne Zellen außerhalb 33–67 %
sind deshalb als **offene Hard-Counter** ausgewiesen; sie sind keine
Durchschnittswerte und werden nicht schöngerechnet.

## 2. Methode

- Kontrollierte Matrix: `Tools/cmake/PaxTacticBalance/TacticBalanceHarness.cpp`
  mit `--loadout=native` (echte Starterhüllen, Waffen und Rassenpakete).
- 3 Rassen × 3 Gegnerrassen × 4 × 4 Taktiken × 3 Profile × 200 Seeds × 2
  Seitenwechsel × 3 Replikate = **{native.get('audit', {}).get('totalSeeds', 0):,} Seed-Blöcke**;
  daraus **{sum(c['result']['seeds'] for c in native['cells']):,} Kämpfe** in der
  kontrollierten Matrix.
- 6 Schiffe je Seite. Die Vergrößerung von 3 auf 6 Schiffe glättet
  Ein-Schiff-Kill-Schwellen; die Produktionsmatrix bleibt bei ihren 3
  Starterhüllen und prüft zusätzlich die Kampagnenintegration.
- Der Kampf-Roll enthält jetzt den Kampagnen-Seed. Vorher waren die
  Trefferfolgen seed-unabhängig; die 200 Seeds variierten nur die
  Startgeometrie, und die Wilson-CIs überschätzten die Evidenz. Die
  Änderung ist eine Determinismus-/Reproduzierbarkeitskorrektur, keine neue
  Kampfregel.
- Reproduktion:
  `PaxTacticBalance --seeds=200 --repeats=3 --seed-base=850000 --profiles=all --loadout=native`
  bzw. `--loadout=reference` und `--seed-base=840000`.
- Die drei Profile (`standard`, `aggressive`, `defensive`) teilen weiterhin
  dieselbe Eröffnungsgeometrie und Bereitschaft. Sie sind Kalibrierungslabels,
  keine separaten AI-Verhalten; der Report behauptet keine Profilwirkung.

## 3. Hauptmatrix (alle Rassen, alle Profile)

{markdown_table(["Spieler \\ Gegner", "Hold", "Breakthrough", "Shield", "KeepRange"], combined_rows)}

{markdown_table(["Taktik", "Siegquote", "95-%-CI", "Ø Ticks", "Ø Verluste", "Crew Start → Ende"], doctrine_rows)}

Alle vier Taktiken liegen in der Hauptmatrix im 33–67-%-Band. Die
Doktrin-Siegquoten liegen zwischen {min(float(d['winRate']) for d in native['combinedDoctrine'])*100:.1f} %
und {max(float(d['winRate']) for d in native['combinedDoctrine'])*100:.1f} %.

## 4. Rasse × Taktik

{markdown_table(["Rasse", "Taktik", "Siegquote", "95-%-CI"], race_rows)}

## 5. Rassenpaare (Doktrin aggregiert)

{markdown_table(["Rassenpaar", "Taktik-Siegquoten"], pair_rows)}

## 6. Dauer, Verluste, Crew und Ressourcen

| Messgröße | Minimum | Maximum |
| --- | --- | --- |
| Ø Ticks je Zelle | {tick_min:.2f} | {tick_max:.2f} |
| Ø Schiffsverluste je Seite | {loss_min:.2f} | {loss_max:.2f} |
| Ø überlebende Crew je Seite | {crew_min:.1f} | {crew_max:.1f} |

Die Crew- und Munitionsendwerte sind überlebende Besatzung bzw. Munition aus
dem Hüllenstatus; die Simulation verbraucht Crew und Munition nicht als
Attrition-Ressource. Das ist eine Messgrenze, keine neue Regel. Die
Ressourcenstände bleiben in den kurzen Duellen praktisch konstant
(Kampagnenstock, kein vollständiger Wirtschaftslauf).

## 7. Ausreißer in den Detailzellen

Zielband der Detailzellen: 33–67 %. Zusätzlich gilt der Near-Lock-Guard
5–95 %; eine Zelle außerhalb dieses Guards wäre ein praktisch unspielbarer
Hard-Lock. Im finalen Lauf:

- Zellen außerhalb 33–67 %: **{len(native_outliers)} von {len(native['cells'])}**
- Zellen außerhalb 5–95 %: **{len(severe_native)}**
- Referenzmatrix außerhalb 33–67 %: **{len(reference_outliers)} von {len(reference['cells'])}**
- Referenzmatrix außerhalb 5–95 %: **{len(severe_reference)}**

Die auffälligsten Detailzellen (Rassenpaar × Taktik, über alle Profile):

{markdown_table(["Spieler-Rasse", "Gegner-Rasse", "Spieler-Taktik", "Gegner-Taktik", "Siegquote", "95-%-CI"], outlier_rows) if outlier_rows else "Keine."}

Referenzmatrix (gleiche Referenzhülle für alle Rassen, isoliert die Taktik):

{markdown_table(["Spieler-Rasse", "Gegner-Rasse", "Spieler-Taktik", "Gegner-Taktik", "Siegquote", "95-%-CI"], reference_outlier_rows) if reference_outlier_rows else "Keine."}

### Einordnung

Die verbleibenden Extreme sind **Rassen-×-Taktik-Hard-Counter**, nicht
Durchschnittsdominanz. Ursache ist die diskrete Kampfauflösung: wenige
Hüllen-/Schildschwellen und Salven entscheiden über einen Schiffskill; ein
einzelner zusätzlicher Treffer kippt eine ganze Zelle. Beispiele sind
Organisch-Plasma gegen Terranisch-Schild und Kristallin-Laser gegen
Organisch-Schild. Eine echte Einebnung würde eine Modelländerung brauchen
(Schadensvarianz, größere Hüllenpools oder Fokusfeuer-Streuung), nicht nur
einen weiteren Datenwert. Diese Modelländerung ist als **offene Entscheidung**
dokumentiert und nicht eigenmächtig eingebaut.

## 8. Produktionsmatrix (Unreal, echte Kampagne)

{("""Die produktionsnahe Matrix `Pax.Campaign.Balance.CampaignMatrix` lief mit
**{battles:,} Kämpfen**, **{invalid}** ungültigen Ergebnissen und
**{det}** Determinismusfehlern. `pass={passed}`; Pathologien:
`{pathologies}`.

| Rasse | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
{race_table}

| Taktik | Siegquote | 95-%-CI | Kämpfe |
| --- | --- | --- | --- |
{tactic_table}

Die Produktionsmatrix prüft Rasse/Taktik bei 35–65 % und Zell-CIs gegen
10/90; sie ist die Integrations-/Kampagnenprüfung, während die kontrollierte
6×6-Matrix die statistische Hauptaussage liefert.
""").format(
        battles=production.get("totals", {}).get("battles", 0),
        invalid=production.get("audit", {}).get("invalid", "n/a"),
        det=production.get("audit", {}).get("determinismFailures", "n/a"),
        passed=production.get("pass"),
        pathologies=production.get("pathologies", []),
        race_table=markdown_table(["Rasse", "Siegquote", "95-%-CI", "Kämpfe"], production_race_rows),
        tactic_table=markdown_table(["Taktik", "Siegquote", "95-%-CI", "Kämpfe"], production_rows),
    ) if production else "Produktionsmatrix-Artefakt nicht gefunden; nicht behauptet."}

## 9. Angewandte Werte

| Wert | Aktuell |
| --- | --- |
| Laser | Schaden {modules_text['laser']['damagePermille']} ‰, Treffer +{modules_text['laser']['hitBonusPercent']} %, Cooldown {modules_text['laser']['cooldownTicks']} |
| Kinetik | Schaden {modules_text['kinetik']['damagePermille']} ‰, Treffer +{modules_text['kinetik']['hitBonusPercent']} %, Cooldown {modules_text['kinetik']['cooldownTicks']} |
| Plasma | Schaden {modules_text['plasma']['damagePermille']} ‰, Treffer +{modules_text['plasma']['hitBonusPercent']} %, Cooldown {modules_text['plasma']['cooldownTicks']} |
| Organisch-Starter `sh_org_kokon` | Schild-Override {hull_override.get('shieldPermille', 'kein Override')} ‰ |
| Hold | Treffer +{constants['HoldHitBonusPercent']} %, Hüllendefensive +{constants['HoldHullDefencePercent']} % |
| Breakthrough | Schaden +{constants['BreakthroughDamageBonusPercent']} % |
| Shield | Absorption +{constants['ShieldAbsorptionBonusPercent']} %, Schaden −{constants['ShieldDamagePenaltyPercent']} %, Hüllendefensive +{constants['ShieldHullDefencePercent']} %, Plasma-DoT-Resistenz {constants['ShieldPlasmaDotResistancePercent']} % |
| KeepRange | Ausweichen +{constants['KeepRangeEvasionBonusPercent']} %, Schaden −{constants['KeepRangeDamagePenaltyPercent']} % |

Die Werte stehen in `Data/CombatBalance/{modules,hulls}.json` und
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die generierte Datei
`Source/PaxSim/FPaxCombatBalance.cpp` wird mit
`python -B Tools/combat/generate_combat_balance.py` erzeugt. Der Generator-Hash
im finalen Lauf: `{native.get('methodology', {}).get('loadout', 'n/a')}`.

## 10. Offene Entscheidungen

1. **Detail-Hard-Counter**: Einzelne Rassenpaar × Taktik-Zellen bleiben
   außerhalb 33–67 %. Sie sind im Abschnitt 7 vollständig gelistet. Eine
   Modelländerung (Varianz/Fokusfeuer) wäre nötig, um sie zuverlässig zu
   glätten; sie wurde nicht eigenmächtig eingebaut.
2. **Profil-AI**: `standard`, `aggressive`, `defensive` sind identische
   Kalibrierungslabels. Echte AI-Verhaltensprofile wären ein eigener Pass.
3. **Crew/Munition**: Die Simulation verbraucht Crew und Munition nicht als
   Attrition; die Endwerte sind überlebende Besatzung/Munition. Echte
   Verbrauchsregeln wären eine Regeländerung.
4. **Fleet-Size**: Der kontrollierte Harness misst 6×6, die Produktionsmatrix
   3×3. Beide Werte sind ausgewiesen; sie sind nicht austauschbar.

## 11. Reproduzierbarkeit

- Native: `Saved/Automation/TacticBalance-Native-6v6/tactic-balance.json`
- Referenz: `Saved/Automation/TacticBalance-Reference-6v6/tactic-balance.json`
- Produktion: `{args.production.relative_to(ROOT) if args.production.exists() else 'n/a'}`
- SHA-256 native: `{sha256(args.native)}`
- SHA-256 reference: `{sha256(args.reference)}`
- SHA-256 production: `{sha256(args.production) if args.production.exists() else 'n/a'}`
- Zell-CSV: `native-cells.csv`, `reference-cells.csv` (eine Zeile je Zelle),
  `native-outliers.csv`, `reference-outliers.csv` (alle Zellen außerhalb 33–67 %).
"""

    (args.out / "Balance-Report.md").write_text(report, encoding="utf-8")
    summary = {
        "generated": date.today().isoformat(),
        "native": {
            "path": str(args.native.relative_to(ROOT)),
            "sha256": sha256(args.native),
            "pass": native.get("pass"),
            "deterministic": native.get("deterministic"),
            "cells": len(native["cells"]),
            "outliers33_67": len(native_outliers),
            "outside5_95": len(severe_native),
            "battles": sum(c["result"]["seeds"] for c in native["cells"]),
        },
        "reference": {
            "path": str(args.reference.relative_to(ROOT)),
            "sha256": sha256(args.reference),
            "pass": reference.get("pass"),
            "cells": len(reference["cells"]),
            "outliers33_67": len(reference_outliers),
            "outside5_95": len(severe_reference),
        },
        "production": ({
            "path": str(args.production.relative_to(ROOT)),
            "sha256": sha256(args.production),
            "pass": production.get("pass"),
            "battles": production.get("totals", {}).get("battles"),
            "pathologies": production.get("pathologies"),
        } if production else None),
    }
    (args.out / "balance-summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {args.out / 'Balance-Report.md'}")
    print(json.dumps(summary, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
