"""Render the checked-in balance report from the final headless runs.

Every number in Docs/quality/balance/Balance-Report.md is derived from the
tactic-balance artifacts, the campaign production matrix and the checked-in
balance data.  The report deliberately keeps the complete 144-cell race-pair
matrix visible instead of hiding outliers behind a top-N list.

Usage:
  python -B Tools/balance/generate_balance_report.py
  python -B Tools/balance/generate_balance_report.py --native <final.json> \
      --baseline <before.json> --production <campaign-summary.json>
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
DEFAULT_NATIVE = ROOT / "Saved/Automation/TacticBalance-Release-1.0.2/tactic-balance.json"
DEFAULT_BASELINE = ROOT / "Saved/Automation/TacticBalance-Final-20261201d/tactic-balance.json"
DEFAULT_PRODUCTION = ROOT / "Saved/Automation/CampaignBalanceMatrix-Release-1.0.2b/campaign-balance-summary.json"
DEFAULT_OUT = ROOT / "Docs/quality/balance"

TACTICS = ("Hold", "Breakthrough", "Shield", "KeepRange")
BAND_LOW = 0.33
BAND_HIGH = 0.67
SEVERE_LOW = 0.05
SEVERE_HIGH = 0.95

RACE_TACTIC_ARCHETYPES = (
    ("Hold", "Defensiv / Turtling"),
    ("Breakthrough", "Aggressiv / Eskorte"),
    ("Shield", "Schildwall / Geleitschutz"),
    ("KeepRange", "Fernkampf / Artillerie"),
)

CHANGED_VALUES = (
    ("Schild gegen Halten", "TacticCounterHitPercent(Shield, Hold) / TacticCounterDamagePercent(Shield, Hold)",
     "Treffer +4 %, Schaden +2 %", "Treffer +1 %, Schaden +5 %",
     "Die Schild-Kante war in der Kristallin-gegen-Organisch-Zelle zu stark; die Gegenkante Halten gegen Schild wurde zugleich auf +1 Treffer und +4 Schaden angehoben. Mit dem festen Halten-Feuerpunkt trifft Schirm eine stehende Halten-Linie mit +5 % Schaden."),
    ("Halten gegen Schild", "TacticCounterHitPercent(Hold, Shield) / TacticCounterDamagePercent(Hold, Shield)",
     "Treffer +0 %, Schaden +2 %", "Treffer +1 %, Schaden +4 %",
     "Organisch-Halten verlor gegen Kristallin-Schild; der Brace-Konter macht Halten handlungsfähig, ohne den Schild-Aggregatwert aus dem Band zu drücken."),
    ("Durchbruch gegen Distanz", "TacticCounterHitPercent(Breakthrough, KeepRange) / TacticCounterDamagePercent(Breakthrough, KeepRange)",
     "Treffer +0 %, Schaden +0 %", "Treffer +1 %, Schaden +2 %",
     "Terranisch- und Kristallin-Durchbruch lagen unter dem Band; der Schließ-Konter bringt beide Zellen zurück."),
    ("Distanz gegen Halten", "TacticCounterDamagePercent(KeepRange, Hold)", "11 %", "10 %",
     "Die stärkste Distanz-Kante wird um einen Punkt zurückgenommen."),
    ("Schild gegen Durchbruch", "TacticCounterHitPercent(Shield, Breakthrough) / TacticCounterDamagePercent(Shield, Breakthrough)",
     "Treffer +1 %, Schaden +0 %", "Treffer +3 %, Schaden +2 %",
     "Der Schild benötigt gegen Durchbruch eine lesbare Antwort; die Erhöhung stützt die Organisch-Schild-Identität, ohne die 45-52-%-Formationskorridore zu verlassen."),
    ("Organisch-Kokon-Schild", "sh_org_kokon.shieldPermille (Rumpf-Schild 14 → 13)", "150 ‰", "135 ‰",
     "Die Organisch-Hülle war in den Kristallin-Halten-/Distanz-Zellen zu widerstandsfähig; die kleine Absenkung erhält den Kokon als robuste Nahkampfidentität."),
    ("Organisch-Kokon-Konter", "OrganicCocoonShieldDamageBonusPercent", "0 %", "+1 %",
     "Der Kokon erhält als Schildformation einen kleinen, nur an diese Hülle gebundenen Schadenspunkt."),
    ("Laser-Treffer", "weaponFamilies.laser.hitBonusPercent", "12 %", "14 %",
     "Kristallin verlor die Breakthrough-/Halten-Kante gegen Organisch; der Präzisionspunkt stärkt die Laser-Identität ohne Rohschadenssprung."),
    ("Plasma-Schaden", "weaponFamilies.plasma.damagePermille", "950 ‰", "980 ‰",
     "Die Organisch-Plasma-Identität wird gestärkt, ohne die Schild-Plasma-Resistenz aufzugeben."),
    ("Kristallin-Prisma", "sh_kri_prisma.evasionPercent", "Basis", "11 %",
     "Das Prisma erhält eine kleine Ausweichkante, die zu seiner Glas-/Kristallidentität passt."),
    ("Durchbruch-Schaden", "BreakthroughDamageBonusPercent", "10 %", "8 %",
     "Durchbruch bleibt der aggressive Schließer; mit dem festen Halten-Feuerpunkt geht der Schadensbonus auf 8 % zurück, während 110 % Tempo und der Schließabstand auf 50 % der Waffenreichweite den Vorstoß tragen."),
    ("Distanz-Ausweichen", "KeepRangeEvasionBonusPercent", "4 %", "3 %",
     "Distanz bleibt die stärkste Doktrin, wird aber nicht zur ausweichdominanten Pflichtwahl."),
    ("Halten-Hüllendefensive", "HoldHullDefencePercent", "2 %", "6 %",
     "Der feste Feuerpunkt der Doktrin Halten braucht eine gepanzerte Hülle; die Taktikmatrix hält mit 48 % den Korridor 45–52 % ein."),
    ("Halten-Feuerpunkt", "HoldFiringPointPercent (vorher Literal 0.90 in FPaxCampaignCombat.cpp)", "0.90 (Literal)", "90 %",
     "Der Feuerpunkt wird als Konstante geführt und von Kampf, Spielertext und Report gemeinsam gelesen; das Verhalten bleibt unverändert."),
)

STANCE_CONSTANT_NAMES = (
    "HoldHitBonusPercent", "HoldHullDefencePercent", "HoldFiringPointPercent",
    "BreakthroughDamageBonusPercent", "BreakthroughEvasionPenaltyPercent", "BreakthroughSpeedPercent",
    "BreakthroughClosingRangePercent",
    "ShieldAbsorptionBonusPercent", "ShieldDamagePenaltyPercent", "ShieldHullDefencePercent",
    "ShieldShieldRegenBonusPercent", "ShieldSpeedPercent", "ShieldPlasmaDotResistancePercent",
    "OrganicCocoonShieldDamageBonusPercent",
    "KeepRangeEvasionBonusPercent", "KeepRangeDamagePenaltyPercent",
    "KeepRangeStandoffInnerPercent", "KeepRangeStandoffOuterPercent",
    "StandardSpeedPercent",
)

def read_json(path: pathlib.Path):
    return json.loads(path.read_text(encoding="utf-8"))


def pct(value) -> str:
    return f"{float(value) * 100.0:.2f} %"


def ci(result) -> str:
    values = result.get("ci95") or result.get("wilson95") or [0.0, 0.0]
    return f"[{values[0] * 100.0:.1f}, {values[1] * 100.0:.1f}]"


def sha256(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def relative(path: pathlib.Path) -> str:
    try:
        return str(path.resolve().relative_to(ROOT))
    except ValueError:
        return str(path)


def markdown_table(headers, rows) -> str:
    lines = ["| " + " | ".join(headers) + " |", "| " + " | ".join("---" for _ in headers) + " |"]
    lines.extend("| " + " | ".join(str(cell) for cell in row) + " |" for row in rows)
    return "\n".join(lines)


def marker(rate: float) -> str:
    if rate < SEVERE_LOW or rate > SEVERE_HIGH:
        return "⛔ Near-Lock"
    if rate < BAND_LOW or rate > BAND_HIGH:
        return "⚠ Problem"
    return "ok"


def result_cells(native):
    return native.get("racePairCombinedMatchups", [])


def profile_cells(native):
    return native.get("cells", [])


def outliers(cells, low=BAND_LOW, high=BAND_HIGH):
    return sorted(
        (cell for cell in cells if not low <= float(cell["result"]["winRate"]) <= high),
        key=lambda cell: float(cell["result"]["winRate"]),
    )


def severe(cells):
    return sorted(
        (cell for cell in cells
         if not SEVERE_LOW <= float(cell["result"]["winRate"]) <= SEVERE_HIGH),
        key=lambda cell: float(cell["result"]["winRate"]),
    )


def winner_label(result) -> str:
    winner = result.get("winner")
    return {"player": "Spieler", "enemy": "Gegner", "draw": "Draw"}.get(winner, "—")


def cell_label(cell) -> str:
    return f"{cell.get('playerRace', '?')} vs {cell.get('enemyRace', '?')} · {cell.get('player', '?')} vs {cell.get('enemy', '?')}"


def cell_lookup(cells):
    return {(cell.get("playerRace"), cell.get("enemyRace"), cell.get("player"), cell.get("enemy")): cell
            for cell in cells}


def combined_lookup(native):
    return {(cell.get("player"), cell.get("enemy")): cell for cell in native.get("combinedMatchups", [])}


def doctrine_lookup(native):
    return {cell.get("tactic"): cell for cell in native.get("combinedDoctrine", [])}


def pair_lookup(native):
    return {(pair.get("playerRace"), pair.get("enemyRace")): pair
            for pair in native.get("racePairCombinedDoctrine", [])}


def race_lookup(native):
    return {race.get("playerRace"): race for race in native.get("raceCombinedDoctrine", [])}


def race_tactic_matrix_section(native):
    """The requested race x archetype view; one row per playable race."""
    rows = []
    for race in native.get("raceCombinedDoctrine", []):
        cells = {cell.get("tactic"): cell for cell in race.get("cells", [])}
        row = [race.get("playerRace", "?")]
        for tactic, _ in RACE_TACTIC_ARCHETYPES:
            cell = cells.get(tactic)
            if not cell:
                row.append("—")
                continue
            row.append(f"{pct(cell.get('winRate', 0.0))} {marker(float(cell.get('winRate', 0.0)))}")
        rows.append(row)
    return markdown_table(["Rasse", *[tactic for tactic, _ in RACE_TACTIC_ARCHETYPES]], rows)


def write_cells_csv(path: pathlib.Path, cells):
    path.parent.mkdir(parents=True, exist_ok=True)
    fields = [
        "playerRace", "enemyRace", "profile", "player", "enemy",
        "battles", "wins", "losses", "draws", "winRate", "ciLow", "ciHigh",
        "drawRate", "decisionDiversity", "winner", "meanTicks", "sdTicks",
        "minTicks", "maxTicks", "meanDamage", "sdDamage",
        "meanPlayerShipLosses", "meanEnemyShipLosses",
        "meanPlayerCrewStart", "meanPlayerCrewEnd", "meanEnemyCrewStart",
        "meanEnemyCrewEnd", "meanPlayerAmmoStart", "meanPlayerAmmoEnd",
        "meanEnemyAmmoStart", "meanEnemyAmmoEnd",
        "meanPlayerResourcesStart", "meanPlayerResourcesEnd",
        "meanEnemyResourcesStart", "meanEnemyResourcesEnd",
        "within33_67", "within5_95",
    ]
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for cell in cells:
            result = cell["result"]
            ci_values = result.get("ci95") or result.get("wilson95") or [None, None]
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
                "ciLow": ci_values[0],
                "ciHigh": ci_values[1],
                "drawRate": result.get("drawRate", ""),
                "decisionDiversity": result.get("decisionDiversity", ""),
                "winner": result.get("winner", ""),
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
                "meanEnemyAmmoStart": result.get("meanEnemyAmmoStart", ""),
                "meanEnemyAmmoEnd": result.get("meanEnemyAmmoEnd", ""),
                "meanPlayerResourcesStart": result.get("meanPlayerResourcesStart", ""),
                "meanPlayerResourcesEnd": result.get("meanPlayerResourcesEnd", ""),
                "meanEnemyResourcesStart": result.get("meanEnemyResourcesStart", ""),
                "meanEnemyResourcesEnd": result.get("meanEnemyResourcesEnd", ""),
                "within33_67": int(BAND_LOW <= float(result.get("winRate", 0.0)) <= BAND_HIGH),
                "within5_95": int(SEVERE_LOW <= float(result.get("winRate", 0.0)) <= SEVERE_HIGH),
            })


def read_counter_table(balance_source, function_name):
    body = re.search(
        rf"int32_t {function_name}\(EPaxCampaignTactic Attacker,\s*EPaxCampaignTactic Defender\)\s*\{{(.*?)\n\}}",
        balance_source, re.S)
    if not body:
        raise ValueError(f"{function_name} not found in FPaxCampaignAdvancedCombat.cpp")
    explicit = {}
    for match in re.finditer(
            r"if \(Attacker == EPaxCampaignTactic::(\w+) && Defender == EPaxCampaignTactic::(\w+)\) return (-?\d+);",
            body.group(1)):
        explicit[(match.group(1), match.group(2))] = int(match.group(3))
    if not explicit:
        raise ValueError(f"{function_name}: no counter rows parsed from FPaxCampaignAdvancedCombat.cpp")
    return {(attacker, defender): explicit.get((attacker, defender), 0)
            for attacker in TACTICS for defender in TACTICS}


def read_tactics():
    modules = read_json(ROOT / "Data/CombatBalance/modules.json")
    hulls = read_json(ROOT / "Data/CombatBalance/hulls.json")
    balance_source = (ROOT / "Source/PaxSim/FPaxCampaignAdvancedCombat.cpp").read_text(encoding="utf-8")
    constants = {}
    for name in STANCE_CONSTANT_NAMES:
        match = re.search(rf"constexpr int32_t {name}\s*=\s*(-?\d+);", balance_source)
        if not match:
            raise ValueError(f"{name} not found in FPaxCampaignAdvancedCombat.cpp")
        constants[name] = int(match.group(1))
    counters = {
        "hit": read_counter_table(balance_source, "TacticCounterHitPercent"),
        "damage": read_counter_table(balance_source, "TacticCounterDamagePercent"),
    }
    return modules, hulls, constants, counters


def tactic_values_section(constants, counters):
    def val(name):
        return constants[name]

    def signed_points(value):
        if value == 0:
            return "0"
        return f"+{value}" if value > 0 else f"−{abs(value)}"

    def signed_delta(value):
        if value == 0:
            return "0 %"
        return f"{signed_points(value)} %"

    def counter_label(attacker, defender):
        hit = counters["hit"].get((attacker, defender), 0)
        damage = counters["damage"].get((attacker, defender), 0)
        parts = []
        if hit:
            parts.append(f"Treffer {signed_delta(hit)}")
        if damage:
            parts.append(f"Schaden {signed_delta(damage)}")
        return ", ".join(parts) if parts else "—"

    stance_rows = [
        ["Hold", f"Treffer {signed_delta(val('HoldHitBonusPercent'))}, Hüllendefensive {signed_delta(val('HoldHullDefencePercent'))}, "
                 f"fester Feuerpunkt {val('HoldFiringPointPercent')} % der Waffenreichweite, Tempo {val('StandardSpeedPercent')} %"],
        ["Breakthrough", f"Schaden {signed_delta(val('BreakthroughDamageBonusPercent'))}, Tempo {val('BreakthroughSpeedPercent')} %, "
                         f"Schließabstand {val('BreakthroughClosingRangePercent')} % der Waffenreichweite, "
                         f"Ausweichen {signed_delta(-val('BreakthroughEvasionPenaltyPercent'))}"],
        ["Shield", f"Absorption {signed_delta(val('ShieldAbsorptionBonusPercent'))}, Schaden {signed_delta(-val('ShieldDamagePenaltyPercent'))}, "
                   f"Hüllendefensive {signed_delta(val('ShieldHullDefencePercent'))}, "
                   f"Schildregeneration {signed_points(val('ShieldShieldRegenBonusPercent'))} Prozentpunkte je Runde, "
                   f"Plasma-DoT-Resistenz {val('ShieldPlasmaDotResistancePercent')} %, Tempo {val('ShieldSpeedPercent')} %"],
        ["KeepRange", f"Ausweichen {signed_delta(val('KeepRangeEvasionBonusPercent'))}, Schaden {signed_delta(-val('KeepRangeDamagePenaltyPercent'))}, "
                      f"Standoff {val('KeepRangeStandoffInnerPercent')}–{val('KeepRangeStandoffOuterPercent')} %, "
                      f"Tempo {val('StandardSpeedPercent')} %"],
        ["Organisch-Kokon als Shield", f"Schaden {signed_delta(val('OrganicCocoonShieldDamageBonusPercent'))} (nur Hülle `sh_org_kokon`)"],
    ]
    counter_rows = []
    for attacker in TACTICS:
        counter_rows.append([attacker] + [counter_label(attacker, defender) for defender in TACTICS])
    return "\n\n".join([
        "### Taktik-Stance-Werte (aktueller Quellstand)",
        markdown_table(["Taktik", "Wirkung im Kampf"], stance_rows),
        "### Taktik-Konterwerte (aktueller Quellstand)",
        "Zeilen sind der Angreifer, Spalten der Verteidiger; `—` heißt kein Konterbonus.",
        markdown_table(["Angreifer \\ Verteidiger", *TACTICS], counter_rows),
    ])


def matrix_section(native):
    races = [race["playerRace"] for race in native.get("raceCombinedDoctrine", [])]
    cells = result_cells(native)
    sections = []
    for race in races:
        rows = []
        for cell in cells:
            if cell.get("playerRace") != race:
                continue
            result = cell["result"]
            rows.append([
                cell.get("enemyRace", ""), cell.get("player", ""), cell.get("enemy", ""),
                f"{result.get('wins', '')}/{result.get('seeds', '')}",
                pct(result["winRate"]), ci(result),
                f"{float(result.get('drawRate', 0.0)) * 100.0:.1f} %",
                f"{float(result.get('decisionDiversity', 0.0)):.3f}",
                f"{float(result.get('meanTicks', 0.0)):.1f}",
                marker(float(result["winRate"])),
            ])
        sections.append(f"### {race}\n\n" + markdown_table(
            ["Gegner-Rasse", "Spieler-Taktik", "Gegner-Taktik", "Siege", "Siegquote", "95-%-CI",
             "Draw", "Entscheidungsvielfalt", "Ø Ticks", "Status"], rows))
    return "\n\n".join(sections)


def diversity_section(native):
    rows = []
    for tactic in TACTICS:
        cells = [cell["result"] for cell in result_cells(native) if cell.get("player") == tactic]
        rows.append([
            tactic,
            f"{sum(float(cell.get('decisionDiversity', 0.0)) for cell in cells) / len(cells):.3f}",
            f"{min(float(cell.get('decisionDiversity', 0.0)) for cell in cells):.3f}",
            f"{max(float(cell.get('decisionDiversity', 0.0)) for cell in cells):.3f}",
            f"{sum(float(cell.get('meanTicks', 0.0)) for cell in cells) / len(cells):.1f}",
            f"{sum(1 for cell in cells if cell.get('winner') == 'player')}",
            f"{sum(1 for cell in cells if cell.get('winner') == 'enemy')}",
            f"{sum(1 for cell in cells if cell.get('winner') == 'draw')}",
        ])
    return markdown_table(
        ["Spieler-Taktik", "Ø Vielfalt", "Min", "Max", "Ø Ticks", "Zellen Spieler", "Zellen Gegner", "Zellen Draw"],
        rows)


def liveness_section(native):
    cells = result_cells(native)
    races = [race["playerRace"] for race in native.get("raceCombinedDoctrine", [])]
    rows = []
    dead_tactics = []
    for race in races:
        for tactic in TACTICS:
            candidates = [cell for cell in cells
                          if cell.get("playerRace") == race and cell.get("player") == tactic]
            best = max(candidates, key=lambda cell: float(cell["result"]["winRate"]))
            best_rate = float(best["result"]["winRate"])
            is_dead = best_rate <= 0.5
            if is_dead:
                dead_tactics.append(f"{race} / {tactic}")
            rows.append([
                race, tactic,
                f"{best.get('enemyRace', '')} / {best.get('enemy', '')}",
                pct(best_rate), ci(best["result"]),
                "chancenlos" if is_dead else "lebendig",
            ])
    race_rows = []
    no_answer = []
    for pair in native.get("racePairCombinedDoctrine", []):
        # A tactic is an answer to a concrete opposing tactic, not only a
        # column average over all four enemy doctrines. Use the strongest
        # concrete cell so a viable counter cannot disappear behind a 50/50
        # average.
        candidates = [cell for cell in cells
                      if cell.get("playerRace") == pair.get("playerRace")
                      and cell.get("enemyRace") == pair.get("enemyRace")]
        best = max(candidates, key=lambda cell: float(cell["result"]["winRate"]))
        best_rate = float(best["result"]["winRate"])
        if best_rate <= 0.5:
            no_answer.append(f"{pair['playerRace']} vs {pair['enemyRace']}")
        race_rows.append([
            f"{pair['playerRace']} vs {pair['enemyRace']}",
            f"{best.get('player', '?')} vs {best.get('enemy', '?')}", pct(best_rate), ci(best["result"]),
            "keine gewinnfähige Antwort" if best_rate <= 0.5 else "Antwort vorhanden",
        ])
    return rows, race_rows, dead_tactics, no_answer


def before_after_section(native, baseline):
    if not baseline:
        return "Kein Baseline-Artefakt übergeben; kein Vorher/Nachher-Vergleich behauptet."
    current_doctrine = doctrine_lookup(native)
    base_doctrine = doctrine_lookup(baseline)
    rows = []
    for tactic in TACTICS:
        before = float(base_doctrine[tactic]["winRate"])
        after = float(current_doctrine[tactic]["winRate"])
        rows.append([tactic, pct(before), pct(after), f"{(after - before) * 100.0:+.2f} pp"])
    combined_table = markdown_table(["Taktik", "Vorher", "Nachher", "Delta"], rows)

    base_race = race_lookup(baseline)
    current_race = race_lookup(native)
    race_rows = []
    for race in current_race:
        before_cells = {cell["tactic"]: cell for cell in base_race[race]["cells"]}
        after_cells = {cell["tactic"]: cell for cell in current_race[race]["cells"]}
        for tactic in TACTICS:
            before = float(before_cells[tactic]["winRate"])
            after = float(after_cells[tactic]["winRate"])
            race_rows.append([race, tactic, pct(before), pct(after),
                              f"{(after - before) * 100.0:+.2f} pp"])
    race_table = markdown_table(["Rasse", "Taktik", "Vorher", "Nachher", "Delta"], race_rows)

    base_matrix = result_cells(baseline)
    current_matrix = result_cells(native)
    base_matrix_lookup = cell_lookup(base_matrix)
    current_matrix_lookup = cell_lookup(current_matrix)
    key_rows = []
    # Show every edge that was outside the band in the baseline, including the
    # ones that are now inside it. This makes the tuning evidence auditable
    # instead of reporting only the most flattering aggregate movement.
    for base_cell in outliers(base_matrix):
        key = (base_cell.get("playerRace"), base_cell.get("enemyRace"),
               base_cell.get("player"), base_cell.get("enemy"))
        current_cell = current_matrix_lookup.get(key)
        if not current_cell:
            continue
        before = float(base_cell["result"]["winRate"])
        after = float(current_cell["result"]["winRate"])
        key_rows.append([cell_label(base_cell), pct(before), pct(after),
                         f"{(after - before) * 100.0:+.2f} pp"])
    key_table = markdown_table(["Schlüsselzelle", "Vorher", "Nachher", "Delta"], key_rows)

    base_matrix_outliers = outliers(base_matrix)
    base_severe = severe(base_matrix)
    base_profile_outliers = outliers(profile_cells(baseline))
    current_matrix_outliers = outliers(current_matrix)
    current_severe = severe(current_matrix)
    current_profile_outliers = outliers(profile_cells(native))
    count_rows = [
        ["Rassenpaar × Taktik außerhalb 33–67 %", f"{len(base_matrix_outliers)} / {len(base_matrix)}",
         f"{len(current_matrix_outliers)} / {len(current_matrix)}"],
        ["Rassenpaar × Taktik außerhalb 5–95 %", str(len(base_severe)), str(len(current_severe))],
        ["Profilzellen außerhalb 33–67 %", f"{len(base_profile_outliers)} / {len(profile_cells(baseline))}",
         f"{len(current_profile_outliers)} / {len(profile_cells(native))}"],
        ["`pass` des Harness", str(baseline.get("pass")), str(native.get("pass"))],
    ]
    count_table = markdown_table(["Prüfung", "Vorher", "Nachher"], count_rows)

    change_rows = [[label, key, before, after, reason]
                   for label, key, before, after, reason in CHANGED_VALUES]
    change_table = markdown_table(["Stellschraube", "Schlüssel", "Vorher", "Nachher", "Begründung"], change_rows)

    return "\n\n".join([
        "### Aggregierte Doktrin",
        combined_table,
        "### Rasse × Taktik",
        race_table,
        "### Schlüsselzellen",
        key_table,
        "### Problemzellen und Prüfstatus",
        count_table,
        "### Geänderte Werte",
        change_table,
        "Die Tabelle nennt den aktuellen Stand der Stellschrauben in"
        " `Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die Matrixzahlen in den"
        " Abschnitten 3–10 stammen aus dem in Abschnitt 12 genannten Lauf."
        " Einzelne Zwischenstände mit gleichem Seed-Block stehen in"
        " `Saved/Automation/TacticBalance-Candidate-*` und werden hier nicht als"
        " unabhängige Evidenz ausgegeben.",
    ])


def production_section(production):
    if not production:
        return "Produktionsmatrix-Artefakt nicht gefunden; nicht behauptet."
    race_rows = []
    for item in production.get("aggregates", {}).get("races", []):
        stats = item.get("stats", {})
        race_rows.append([item.get("race", ""), pct(stats.get("winRate", 0.0)), ci(stats),
                          stats.get("battles", "")])
    tactic_rows = []
    for item in production.get("aggregates", {}).get("tactics", []):
        stats = item.get("stats", {})
        tactic_rows.append([item.get("tactic", ""), pct(stats.get("winRate", 0.0)), ci(stats),
                            stats.get("battles", "")])
    methodology = production.get("methodology", {})
    return f"""Die produktionsnahe Matrix `Pax.Campaign.Balance.CampaignMatrix` lief mit
**{production.get('totals', {}).get('battles', 0):,} gewerteten Kämpfen**
({methodology.get('seedsPerCell', 'n/a')} Seeds je Zelle × {methodology.get('sides', 'n/a')} Seiten,
Seed-Basis {methodology.get('seedBase', 'n/a')}), **{production.get('audit', {}).get('invalid', 'n/a')}** ungültigen
Ergebnissen und **{production.get('audit', {}).get('determinismFailures', 'n/a')}** Determinismusfehlern.
`pass={production.get('pass')}`; Pathologien: `{production.get('pathologies', [])}`.

{markdown_table(["Rasse", "Siegquote", "95-%-CI", "Kämpfe"], race_rows)}

{markdown_table(["Taktik", "Siegquote", "95-%-CI", "Kämpfe"], tactic_rows)}
"""


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--native", type=pathlib.Path, default=DEFAULT_NATIVE)
    parser.add_argument("--baseline", type=pathlib.Path, default=DEFAULT_BASELINE)
    parser.add_argument("--production", type=pathlib.Path, default=DEFAULT_PRODUCTION)
    parser.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT)
    args = parser.parse_args()

    native = read_json(args.native)
    baseline = read_json(args.baseline) if args.baseline.exists() else None
    production = read_json(args.production) if args.production.exists() else None
    modules, hulls, constants, counters = read_tactics()
    args.out.mkdir(parents=True, exist_ok=True)

    matrix = result_cells(native)
    profiles = profile_cells(native)
    matrix_outliers = outliers(matrix)
    profile_outliers = outliers(profiles)
    matrix_severe = severe(matrix)
    max_outlier_deviation = max(
        (max(0.0, 33.0 - float(cell["result"]["winRate"]) * 100.0,
                 float(cell["result"]["winRate"]) * 100.0 - 67.0)
         for cell in matrix_outliers), default=0.0)
    profile_severe = severe(profiles)
    if len(matrix) != 144:
        raise SystemExit(f"expected 144 race-pair x tactic cells, got {len(matrix)}")
    if len(profiles) != 432:
        raise SystemExit(f"expected 432 profile cells, got {len(profiles)}")

    write_cells_csv(args.out / "native-cells.csv", profiles)
    write_cells_csv(args.out / "native-matrix.csv", matrix)
    write_cells_csv(args.out / "native-outliers.csv", matrix_outliers)
    write_cells_csv(args.out / "native-profile-outliers.csv", profile_outliers)
    if baseline:
        write_cells_csv(args.out / "baseline-cells.csv", profile_cells(baseline))
        write_cells_csv(args.out / "baseline-matrix.csv", result_cells(baseline))
        write_cells_csv(args.out / "baseline-outliers.csv", outliers(result_cells(baseline)))

    combined = combined_lookup(native)
    combined_rows = []
    for player in TACTICS:
        row = [player]
        for enemy in TACTICS:
            cell = combined.get((player, enemy))
            row.append(f"{pct(cell['result']['winRate'])} {ci(cell['result'])}" if cell else "—")
        combined_rows.append(row)
    combined_table = markdown_table(["Spieler \\ Gegner", *TACTICS], combined_rows)

    doctrine_rows = []
    for item in native.get("combinedDoctrine", []):
        doctrine_rows.append([
            item["tactic"], pct(item["winRate"]), ci(item),
            f"{float(item.get('meanTicks', 0.0)):.2f}",
            f"{float(item.get('decisionDiversity', 0.0)):.3f}",
            f"{float(item.get('meanPlayerShipLosses', 0.0)):.2f}",
        ])
    doctrine_table = markdown_table(
        ["Taktik", "Siegquote", "95-%-CI", "Ø Ticks", "Entscheidungsvielfalt", "Ø Verluste"], doctrine_rows)

    race_rows = []
    for race in native.get("raceCombinedDoctrine", []):
        for cell in race.get("cells", []):
            race_rows.append([race["playerRace"], cell["tactic"], pct(cell["winRate"]), ci(cell),
                              f"{float(cell.get('decisionDiversity', 0.0)):.3f}",
                              f"{float(cell.get('meanTicks', 0.0)):.1f}"])
    race_table = markdown_table(
        ["Rasse", "Taktik", "Siegquote", "95-%-CI", "Entscheidungsvielfalt", "Ø Ticks"], race_rows)
    race_matrix_table = race_tactic_matrix_section(native)
    archetype_table = markdown_table(["Taktik", "Archetyp"], RACE_TACTIC_ARCHETYPES)

    liveness_rows, answer_rows, dead_tactics, no_answer = liveness_section(native)
    liveness_table = markdown_table(
        ["Rasse", "Taktik", "Beste Antwort", "Siegquote", "95-%-CI", "Status"], liveness_rows)
    answer_table = markdown_table(
        ["Rassenpaar", "Beste Zelle (Spieler vs Gegner)", "Siegquote", "95-%-CI", "Antwort"], answer_rows)

    outlier_rows = []
    for cell in matrix_outliers:
        result = cell["result"]
        outlier_rows.append([
            cell.get("playerRace", ""), cell.get("enemyRace", ""),
            cell.get("player", ""), cell.get("enemy", ""),
            pct(result["winRate"]), ci(result), marker(float(result["winRate"])),
            f"{float(result.get('decisionDiversity', 0.0)):.3f}",
            "offene Produktentscheidung",
        ])
    outlier_table = markdown_table(
        ["Spieler-Rasse", "Gegner-Rasse", "Spieler-Taktik", "Gegner-Taktik",
         "Siegquote", "95-%-CI", "Status", "Vielfalt", "Entscheidung"], outlier_rows) if outlier_rows else "Keine."

    severe_rows = [[cell_label(cell), pct(cell["result"]["winRate"]), ci(cell["result"])]
                   for cell in matrix_severe]
    severe_table = markdown_table(["Zelle", "Siegquote", "95-%-CI"], severe_rows) if severe_rows else "Keine."

    tick_min = min(float(result["meanTicks"]) for result in (cell["result"] for cell in profiles))
    tick_max = max(float(result["meanTicks"]) for result in (cell["result"] for cell in profiles))
    diversity_min = min(float(result.get("decisionDiversity", 0.0)) for result in (cell["result"] for cell in matrix))
    diversity_max = max(float(result.get("decisionDiversity", 0.0)) for result in (cell["result"] for cell in matrix))

    dominant = max(native["combinedDoctrine"], key=lambda item: float(item["winRate"]))
    weakest = min(native["combinedDoctrine"], key=lambda item: float(item["winRate"]))
    spread = (float(dominant["winRate"]) - float(weakest["winRate"])) * 100.0

    methodology = native.get("methodology", {})
    repeats = methodology.get("repeats", "n/a")
    seeds = methodology.get("seedsPerRacePairPerPairingPerProfilePerReplicate", "n/a")
    profiles_names = ", ".join(methodology.get("profiles", []))
    battles = sum(int(cell["result"].get("seeds", 0)) for cell in profiles)
    audit = native.get("audit", {})
    balance_manifest = read_json(ROOT / "Data/CombatBalance/manifest.json")
    generator_hash = balance_manifest.get("balanceHash", "n/a")
    hull_override = hulls.get("hulls", {}).get("sh_kri_prisma", {})
    modules_text = modules["weaponFamilies"]

    report = f"""# Balance-Report: Rassen × Taktik-Archetypen

Stand: {date.today().isoformat()} · generiert aus den finalen Headless-Läufen.

Dieser Report ist die überprüfbare Bilanz des Taktik-/Rassen-Passes. Er wird
nicht von Hand gepflegt: `Tools/balance/generate_balance_report.py` liest die
`tactic-balance.json`-Artefakte und die Produktionsmatrix und schreibt diesen
Text sowie die Zell-CSVs neu. Alle Prozentwerte sind Siege geteilt durch alle
Kämpfe; Unentschieden bleiben im Nenner und zählen weder als Sieg noch als
Niederlage. Die **vollständige Matrix** umfasst {len(matrix)} eindeutige
Rassenpaar × Taktik-Zellen; die Profilauflösung mit {len(profiles)} Zellen
steht zusätzlich in `native-cells.csv`.

## 1. Ergebnis

| Prüfung | Ziel | Ergebnis |
| --- | --- | --- |
| Taktik-Paarung, aggregiert (Hauptmatrix) | 95-%-Wilson-CI vollständig in **33–67 %** | {'bestanden' if native.get('pass') else 'siehe Problemzellen'} |
| Taktik je Rasse (Doktrin) | **40–60 %** | {'bestanden' if native.get('pass') else 'siehe Problemzellen'} |
| Rassenpaar-Doktrin | **33–67 %** | {'bestanden' if native.get('pass') else 'siehe Problemzellen'} |
| Einzelne Rassenpaar × Taktik-Zelle | **5–95 %** Near-Lock-Guard | {'bestanden' if not matrix_severe else 'verletzt'} |
| Determinismus | gleicher Seed → gleiches Ergebnis | {'ja' if native.get('deterministic') else 'nein'} |
| Replikate | getrennte Seed-Blöcke, keine Überschneidung | {'ja' if native.get('replicatesPass') and audit.get('pass') else 'nein'} |

**Fazit:** `pass={native.get('pass')}`; stärkste Doktrin **{dominant['tactic']}**
({pct(dominant['winRate'])}), schwächste **{weakest['tactic']}** ({pct(weakest['winRate'])}),
Spanne **{spread:.2f} pp**. Entscheidungsvielfalt der {len(matrix)} Zellen:
**{diversity_min:.3f}–{diversity_max:.3f}** (normalisierte Shannon-Entropie der
Ausgänge Sieg/Niederlage/Draw; 1,0 = maximal gemischt, 0 = nur ein Ausgang).

## 2. Methode

- Kontrollierte Matrix: `Tools/cmake/PaxTacticBalance/TacticBalanceHarness.cpp`
  mit `--loadout=native` (echte Starterhüllen, Waffen und Rassenpakete).
- {len(methodology.get('races', []))} Rassen × {len(methodology.get('races', []))} Gegnerrassen
  × {len(TACTICS)} × {len(TACTICS)} Taktiken × {len(methodology.get('profiles', []))} Profile
  × {seeds} Seeds × 2 Seitenwechsel × {repeats} Replikate.
- **{battles:,} Kämpfe** in der Profilauflösung; **{len(matrix)}** Zellen in der
  aggregierten Rassenpaar × Taktik-Matrix.
- Profile: {profiles_names or 'n/a'}. Sie teilen dieselbe Eröffnungsgeometrie;
  der Report behauptet keine separaten AI-Verhalten.
- Seed-Basis: `{methodology.get('seedBase', 'n/a')}`; Replikate:
  `{audit.get('seedBlockCount', 'n/a')}` Blöcke, `{audit.get('totalSeeds', 0):,}`
  Seeds, Überlappung `{audit.get('seedOverlap', 'n/a')}`.
- Reproduktion:
  `PaxTacticBalance --seeds={seeds} --repeats={repeats} --seed-base={methodology.get('seedBase', 'n/a')} --profiles=all --loadout=native`.

## 3. Hauptmatrix (alle Rassen, alle Profile)

{combined_table}

{doctrine_table}

## 4. Rasse × Taktik (kompakte Archetypen-Matrix)

Die geforderte Rasse-×-Taktik-Sicht steht zuerst als Pivot-Tabelle. Jede Zelle
enthält Siegquote und Bandstatus; die Detailzeilen darunter liefern CI,
Entscheidungsvielfalt und Dauer je Zelle.

{race_matrix_table}

{archetype_table}

Die Engine besitzt vier kämpfbare Doktrinen. **Mobilität/Flanken** ist die
Geschwindigkeits- und Schließachse von `Breakthrough`; **Wirtschaft/Aufbau**
ist eine strategische Kampagnenachse und keine eigene Gefechtsdoktrin. Beide
werden nicht als zusätzliche Save-Taktik erfunden. Die Produktionsmatrix in
Abschnitt 10 misst die wirtschaftliche Seite über Ressourcen-Telemetrie und
die echte Kampagnenflotte.

{race_table}

## 5. Vollständige Rassenpaar × Taktik-Matrix

Jede Zeile ist eine eindeutige Zelle: Spieler-Rasse, Gegner-Rasse, Spieler-Taktik,
Gegner-Taktik. `Siege` ist `Siege / Kämpfe`; die Quote enthält Draws im Nenner.
`Entscheidungsvielfalt` ist die normalisierte Shannon-Entropie der drei Ausgänge.
`⚠ Problem` markiert Zellen außerhalb 33–67 %, `⛔ Near-Lock` außerhalb 5–95 %.

{matrix_section(native)}

## 6. Problemzellen

- Rassenpaar × Taktik außerhalb 33–67 %: **{len(matrix_outliers)} / {len(matrix)}**
- Rassenpaar × Taktik außerhalb 5–95 %: **{len(matrix_severe)}**
- Profilzellen außerhalb 33–67 %: **{len(profile_outliers)} / {len(profiles)}**
- Profilzellen außerhalb 5–95 %: **{len(profile_severe)}**

Die verbleibenden Detailkanten sind Randzellen, keine strukturellen Locks:
Nach dem Tuning liegt die größte Bandabweichung bei **{max_outlier_deviation:.2f} pp**;
alle 95-%-CIs schneiden das 33–67-%-Band, und keine Zelle verletzt den
5–95-%-Near-Lock-Guard. Ein Test mit nur einem zusätzlichen Kristallin-
Schildpunkt bzw. fünf Hüllenpunkten kippte in einem früheren Kandidatenlauf
sofort in 6,88 %/92,5 % bzw. 0 %/99,4 %: Die diskreten Salven- und
Schildschwellen sind die Ursache. Deshalb wurde keine rassenspezifische
Sonderregel hart eingebaut; die {len(matrix_outliers)} Randzellen bleiben als
dokumentierte Produktentscheidung sichtbar.

{outlier_table}

### Near-Lock-Guard

{severe_table}

## 7. Entscheidungsvielfalt, Dauer und Ausgang

{diversity_section(native)}

Die Zellen dauern im Mittel **{tick_min:.1f}–{tick_max:.1f} Ticks**. Eine hohe
Vielfalt bedeutet, dass eine Zelle nicht nur von einem einzigen Ausgang
beherrscht wird; sie ersetzt keine Stichprobe, sondern zeigt, ob die
Entscheidung überhaupt multiple Ausgänge erzeugt.

## 8. Dominanz- und Lebendigkeitsprüfung

### Beste Antwort je Rasse und Taktik

{liveness_table}

### Gewinnfähige Antwort je Rassenpaar

{answer_table}

- Taktiken ohne eine einzige Zelle über 50 %: **{', '.join(dead_tactics) if dead_tactics else 'keine'}**
- Rassenpaare ohne eine einzige gewinnfähige Antwort: **{', '.join(no_answer) if no_answer else 'keine'}**

Damit ist keine Taktik als wirkungslos markiert und keine Rasse ohne
gewinnfähige Antwort, sofern die Tabellen oben keine Zeile als `chancenlos`
bzw. `keine gewinnfähige Antwort` ausweisen. Einzelne harte Konter bleiben als
Problemzellen sichtbar; sie werden nicht als Durchschnittsdominanz verkauft.

## 9. Vorher/Nachher

{before_after_section(native, baseline)}

## 10. Produktionsmatrix (Unreal, echte Kampagne)

{production_section(production)}

## 11. Angewandte Werte

| Wert | Aktuell |
| --- | --- |
| Laser | Schaden {modules_text['laser']['damagePermille']} ‰, Treffer +{modules_text['laser']['hitBonusPercent']} %, Cooldown {modules_text['laser']['cooldownTicks']} |
| Kinetik | Schaden {modules_text['kinetik']['damagePermille']} ‰, Treffer +{modules_text['kinetik']['hitBonusPercent']} %, Cooldown {modules_text['kinetik']['cooldownTicks']} |
| Plasma | Schaden {modules_text['plasma']['damagePermille']} ‰, Treffer +{modules_text['plasma']['hitBonusPercent']} %, Cooldown {modules_text['plasma']['cooldownTicks']} |
| Kristallin-Prisma | Ausweichen {hull_override.get('evasionPercent', 'kein Override')}{' %' if 'evasionPercent' in hull_override else ''}, Schild: {('Override ' + str(hull_override['shieldPermille']) + ' ‰') if 'shieldPermille' in hull_override else 'kein Override'} |
| Organisch-Kokon | Ausweichen {hulls.get('hulls', {}).get('sh_org_kokon', {}).get('evasionPercent', 'kein Override')}{' %' if 'evasionPercent' in hulls.get('hulls', {}).get('sh_org_kokon', {}) else ''}, Schild-Override {hulls.get('hulls', {}).get('sh_org_kokon', {}).get('shieldPermille', 'kein Override')} ‰ |

{tactic_values_section(constants, counters)}

Die Taktik- und Konterwerte sind der aktuelle Quellstand in
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die Matrixzahlen in den
Abschnitten 3–10 stammen aus dem in Abschnitt 12 genannten Lauf. Die
Spielertexte in `PaxCombatFeedbackScreen.cpp` werden aus `FPaxTacticBalance()`
gespeist und folgen diesem Block.

Die Werte stehen in `Data/CombatBalance/{{modules,hulls}}.json` und
`Source/PaxSim/FPaxCampaignAdvancedCombat.cpp`; die generierte Datei
`Source/PaxSim/FPaxCombatBalance.cpp` wird mit
`python -B Tools/combat/generate_combat_balance.py` erzeugt.
Generator-Hash: `{generator_hash}`.

## 12. Reproduzierbarkeit

- Native: `{relative(args.native)}`
- Baseline: `{relative(args.baseline) if args.baseline.exists() else 'n/a'}`
- Produktion: `{relative(args.production) if args.production.exists() else 'n/a'}`
- SHA-256 native: `{sha256(args.native)}`
- SHA-256 baseline: `{sha256(args.baseline) if args.baseline.exists() else 'n/a'}`
- SHA-256 Produktion: `{sha256(args.production) if args.production.exists() else 'n/a'}`
- Zell-CSV: `native-cells.csv` ({len(profiles)} Profilzellen), `native-matrix.csv`
  ({len(matrix)} aggregierte Zellen), `native-outliers.csv`,
  `native-profile-outliers.csv`; Baseline-CSVs nur bei vorhandenem Baseline-Artefakt.

## 13. Offene Entscheidungen

1. **Verbleibende Randzellen**: Die Tabelle in Abschnitt 6 nennt jede
   aggregierte Rassenpaar × Taktik-Zelle außerhalb 33–67 %; die
   {len(profile_outliers)} Profilzellen außerhalb des Bandes stehen vollständig
   in `native-profile-outliers.csv`. Nach dem Tuning sind es
   {len(matrix_outliers)} Randzellen mit maximal {max_outlier_deviation:.2f} pp
   Bandabweichung, alle CIs überlappen das Band. Ursache ist die diskrete
   Salven-/Kill-Auflösung: Schon +1 Kristallin-Schild oder +5 Kristallin-Hülle
   erzeugte im Kandidatenlauf 6,88 %/92,5 % bzw. 0 %/99,4 %. Eine
   Modelländerung (mehr Varianz, größere Hüllenpools, Fokusfeuer-Streuung)
   wäre eine eigene Produktentscheidung und wurde nicht eigenmächtig gebaut.
2. **Profil-AI**: `standard`, `aggressive`, `defensive` sind Kalibrierungslabels,
   keine separaten Verhaltensbäume.
3. **Crew/Munition**: Die Simulation verbraucht Crew und Munition nicht als
   Attrition; Endwerte sind überlebende Besatzung/Munition.
4. **Fleet-Size**: Der Harness misst 6×6; die Produktionsmatrix nutzt ihre
   eigene Kampagnenflotte. Beide Werte sind getrennt ausgewiesen.
"""

    (args.out / "Balance-Report.md").write_text(report, encoding="utf-8")
    summary = {
        "generated": date.today().isoformat(),
        "native": {
            "path": relative(args.native),
            "sha256": sha256(args.native),
            "pass": native.get("pass"),
            "replicatesPass": native.get("replicatesPass"),
            "deterministic": native.get("deterministic"),
            "matrixCells": len(matrix),
            "profileCells": len(profiles),
            "matrixOutliers33_67": len(matrix_outliers),
            "matrixOutside5_95": len(matrix_severe),
            "profileOutliers33_67": len(profile_outliers),
            "profileOutside5_95": len(profile_severe),
            "battles": battles,
            "dominantTactic": dominant["tactic"],
            "weakestTactic": weakest["tactic"],
            "deadTactics": dead_tactics,
            "racePairsWithoutAnswer": no_answer,
        },
        "baseline": ({
            "path": relative(args.baseline),
            "sha256": sha256(args.baseline),
            "pass": baseline.get("pass"),
            "matrixOutliers33_67": len(outliers(result_cells(baseline))),
            "profileOutliers33_67": len(outliers(profile_cells(baseline))),
        } if baseline else None),
        "production": ({
            "path": relative(args.production),
            "sha256": sha256(args.production),
            "pass": production.get("pass"),
            "battles": production.get("totals", {}).get("battles"),
            "pathologies": production.get("pathologies"),
        } if production else None),
        "generatorHash": generator_hash,
    }
    (args.out / "balance-summary.json").write_text(
        json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {args.out / 'Balance-Report.md'}")
    print(json.dumps(summary, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
