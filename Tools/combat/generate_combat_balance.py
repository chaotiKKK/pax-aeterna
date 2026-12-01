"""Generate the immutable 0.7.0 combat-balance layer from Data/CombatBalance.

The generator reads the frozen research catalogue only as input.  It never
rewrites Data/ResearchCatalog, so CatalogHash and all research IDs stay
byte-identical.  Output is deterministic C++ plus a receipt manifest.

Usage:
  python -B Tools/combat/generate_combat_balance.py
  python -B Tools/combat/generate_combat_balance.py --check
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BALANCE_DIR = ROOT / "Data" / "CombatBalance"
RESEARCH_DIR = ROOT / "Data" / "ResearchCatalog" / "data"
HEADER = ROOT / "Source" / "PaxSim" / "FPaxCombatBalance.h"
SOURCE = ROOT / "Source" / "PaxSim" / "FPaxCombatBalance.cpp"
MANIFEST = BALANCE_DIR / "manifest.json"

VERSION = 1
WEAPON_LINES = {"laser", "maser", "kinetik", "plasma", "ion", "graviton", "torpedo", "jaeger", "bomber"}
SUPPORT_LINES = {"deflektor", "panzerung"}
ROLES = {"Aufklärung", "Jäger", "Eskorte", "Linie", "Träger", "Kapital", "Zivil", "Support", "Spezial"}


class BalanceError(ValueError):
    pass


def parse_json(text: str, source: str):
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result:
                raise BalanceError(f"{source}: duplicate JSON field {key!r}")
            result[key] = value
        return result

    def constant(value):
        raise BalanceError(f"{source}: non-finite JSON number {value}")

    def decimal(value):
        number = float(value)
        if not math.isfinite(number):
            raise BalanceError(f"{source}: non-finite JSON number {value}")
        return number

    try:
        return json.loads(text, object_pairs_hook=pairs, parse_constant=constant, parse_float=decimal)
    except (json.JSONDecodeError, UnicodeError) as error:
        raise BalanceError(f"{source}: {error}") from error


def read_json(path: pathlib.Path):
    return parse_json(path.read_text(encoding="utf-8"), str(path.relative_to(ROOT)))


def check(condition, message):
    if not condition:
        raise BalanceError(message)


def integer(value, label, low, high):
    check(type(value) is int and low <= value <= high, f"{label}: integer {low}..{high} required")
    return value


def text(value, label, key=False):
    check(isinstance(value, str) and bool(value.strip()), f"{label}: non-empty string required")
    check("\0" not in value, f"{label}: embedded NUL")
    if key:
        check(re.fullmatch(r"[a-z][A-Za-z0-9_]{0,63}", value) is not None, f"{label}: invalid stable key")
    return value


def round_half_up(value: float) -> int:
    return int(math.floor(value + 0.5))


def canonical(value) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode("utf-8")


def cpp_string(value: str) -> str:
    escapes = {34: r"\"", 92: r"\\", 10: r"\n", 13: r"\r", 9: r"\t"}
    result = '"'
    for byte in value.encode("utf-8"):
        result += escapes.get(byte, chr(byte) if 32 <= byte < 127 else "\\%03o" % byte)
    return result + '"'


def load_balance():
    return load_balance_documents(
        read_json(BALANCE_DIR / "budget.json"),
        read_json(BALANCE_DIR / "families.json"),
        read_json(BALANCE_DIR / "hulls.json"),
        read_json(BALANCE_DIR / "modules.json"),
    )


def load_balance_documents(budget_doc, families_doc, hulls_doc, modules_doc):
    check(isinstance(budget_doc, dict) and isinstance(families_doc, dict)
          and isinstance(hulls_doc, dict) and isinstance(modules_doc, dict),
          "balance documents must be JSON objects")
    check(budget_doc.get("version") == VERSION, "budget.json: version 1 required")
    check(families_doc.get("version") == VERSION, "families.json: version 1 required")
    check(hulls_doc.get("version") == VERSION, "hulls.json: version 1 required")
    check(modules_doc.get("version") == VERSION, "modules.json: version 1 required")

    combat = budget_doc.get("combat")
    check(isinstance(combat, dict), "budget.json: combat object required")
    budget = {
        "ttkRounds": integer(combat.get("ttkRounds"), "combat.ttkRounds", 3, 20),
        "baseHitPercent": integer(combat.get("baseHitPercent"), "combat.baseHitPercent", 40, 95),
        "armourConstant": integer(combat.get("armourConstant"), "combat.armourConstant", 100, 100000),
        "shieldHullPermille": integer(combat.get("shieldHullPermille"), "combat.shieldHullPermille", 0, 1000),
        "shieldRegenerationPercent": integer(combat.get("shieldRegenerationPercent"), "combat.shieldRegenerationPercent", 0, 50),
        "dotRounds": integer(combat.get("dotRounds"), "combat.dotRounds", 0, 10),
    }

    families = []
    seen_families = set()
    for row in families_doc.get("families", []):
        check(isinstance(row, dict), "families.json: record required")
        key = text(row.get("key"), "family.key", True)
        check(key not in seen_families, f"families.json: duplicate {key}")
        seen_families.add(key)
        family = {
            "key": key,
            "name": text(row.get("name"), f"{key}.name"),
            "profile": text(row.get("profile"), f"{key}.profile"),
            "damagePermille": integer(row.get("damagePermille"), f"{key}.damagePermille", 1, 5000),
            "rangePermille": integer(row.get("rangePermille"), f"{key}.rangePermille", 100, 5000),
            "hitBonusPercent": integer(row.get("hitBonusPercent"), f"{key}.hitBonusPercent", -50, 50),
            "cooldownTicks": integer(row.get("cooldownTicks"), f"{key}.cooldownTicks", 1, 60),
            "salvoDelta": integer(row.get("salvoDelta"), f"{key}.salvoDelta", -8, 8),
            "shieldPenetrationPercent": integer(row.get("shieldPenetrationPercent"), f"{key}.shieldPenetrationPercent", 0, 100),
            "armourPenetrationPercent": integer(row.get("armourPenetrationPercent"), f"{key}.armourPenetrationPercent", 0, 100),
        }
        families.append(family)
    check(set(seen_families) == WEAPON_LINES | {"bombardement"}, "families.json: all ship weapon families required")

    roles = {}
    for role, row in hulls_doc.get("roles", {}).items():
        check(role in ROLES, f"hulls.json: unknown role {role}")
        check(isinstance(row, dict), f"hulls.json: role {role} object required")
        roles[role] = {
            "hullPermille": integer(row.get("hullPermille"), f"{role}.hullPermille", 100, 3000),
            "shieldPermille": integer(row.get("shieldPermille"), f"{role}.shieldPermille", 0, 1000),
            "armour": integer(row.get("armour"), f"{role}.armour", 0, 100000),
            "evasionPercent": integer(row.get("evasionPercent"), f"{role}.evasionPercent", 0, 90),
            "battleSpeed": integer(row.get("battleSpeed"), f"{role}.battleSpeed", 30, 1000),
            "initiative": integer(row.get("initiative"), f"{role}.initiative", 0, 100),
        }
    check(set(roles) == ROLES, "hulls.json: all nine roles required")

    overrides = {}
    for key, row in hulls_doc.get("hulls", {}).items():
        check(isinstance(row, dict), f"hulls.json: {key} override object required")
        allowed = set(roles["Linie"])
        check(set(row) <= allowed, f"hulls.json: {key} has unknown override field")
        overrides[key] = row

    weapon_rules = modules_doc.get("weaponFamilies")
    check(isinstance(weapon_rules, dict) and set(weapon_rules) == WEAPON_LINES | {"bombardement"},
          "modules.json: weaponFamilies must match families.json")
    for key, row in weapon_rules.items():
        check(isinstance(row, dict), f"modules.json: {key} object required")
        integer(row.get("damagePermille"), f"{key}.damagePermille", 1, 5000)
        integer(row.get("cooldownTicks"), f"{key}.cooldownTicks", 1, 60)
        integer(row.get("salvoDelta"), f"{key}.salvoDelta", -8, 8)
        integer(row.get("hitBonusPercent"), f"{key}.hitBonusPercent", -50, 50)
    shield = modules_doc.get("shield")
    armour = modules_doc.get("armour")
    check(isinstance(shield, dict) and isinstance(armour, dict), "modules.json: shield/armour objects required")
    integer(shield.get("strengthPermille"), "shield.strengthPermille", 100, 5000)
    integer(armour.get("strengthPermille"), "armour.strengthPermille", 100, 5000)
    module_overrides = modules_doc.get("moduleOverrides", {})
    check(isinstance(module_overrides, dict), "modules.json: moduleOverrides object required")
    for key, row in module_overrides.items():
        check(isinstance(key, str) and key, "modules.json: module override key required")
        check(isinstance(row, dict) and set(row) == {"range"},
              f"modules.json: {key} override supports only range")
        integer(row.get("range"), f"{key}.range", 100, 100000)

    return budget, families, roles, overrides, weapon_rules, shield["strengthPermille"], armour["strengthPermille"]


def load_research():
    research = read_json(RESEARCH_DIR / "research.json")
    ships = read_json(RESEARCH_DIR / "ships.json")
    stats = read_json(RESEARCH_DIR / "stats.json")
    check(isinstance(research, list) and research, "research.json: nonempty list required")
    check(isinstance(ships, list) and ships, "ships.json: nonempty list required")
    check(isinstance(stats, dict) and stats, "stats.json: nonempty object required")
    by_id = {row["id"]: row for row in research}
    check(len(by_id) == len(research), "research.json: duplicate IDs")
    return research, ships, stats, by_id


def line_stats(tech, research, stats):
    chosen = {}
    for row in research:
        if row.get("line") != tech.get("line") or row.get("tier", 0) > tech.get("tier", 0):
            continue
        for key, value in row.get("stats", {}).items():
            kind = stats[key]["art"]
            previous = chosen.get(key, (0, 0))
            if kind == "flag":
                chosen[key] = (max(previous[0], row["tier"]), max(previous[1], value))
            elif row["tier"] >= previous[0]:
                chosen[key] = (row["tier"], value)
    return {key: value for key, (_, value) in chosen.items()}


def build_hulls(ships, research_by_id, roles, overrides):
    result = []
    for ship in ships:
        key = text(ship.get("id"), "ships.id", True)
        role = ship.get("role")
        check(role in roles, f"ships.json: {key} has unknown role {role}")
        tier = integer(ship.get("tier"), f"{key}.tier", 1, 10)
        hull_tech = research_by_id.get(f"kon_huelle_{tier}")
        check(hull_tech is not None, f"ships.json: {key} tier {tier} has no hull tech")
        base_hull = hull_tech.get("stats", {}).get("huelle")
        check(type(base_hull) is int and base_hull > 0, f"{key}: hull stat missing")
        profile = dict(roles[role])
        profile.update(overrides.get(key, {}))
        hull = max(1, round_half_up(base_hull * profile["hullPermille"] / 1000))
        shield = max(0, round_half_up(hull * profile["shieldPermille"] / 1000))
        result.append({
            "key": key,
            "role": role,
            "hull": hull,
            "shield": shield,
            "armour": profile["armour"],
            "evasionPercent": profile["evasionPercent"],
            "battleSpeed": profile["battleSpeed"],
            "initiative": profile["initiative"],
        })
    check(len(result) == len({row["key"] for row in result}), "ships.json: duplicate hull keys")
    return result


def build_modules(research, stats, families, weapon_rules, shield_permille, armour_permille):
    family_by_key = {row["key"]: row for row in families}
    result = []
    for tech in research:
        line = tech.get("line")
        key = text(tech.get("id"), "research.id", True)
        tier = integer(tech.get("tier"), f"{key}.tier", 1, 10)
        effective = line_stats(tech, research, stats)
        if line in WEAPON_LINES and tech.get("cat") == "waffen":
            family = line
            if line == "jaeger" and effective.get("bomberSchaden", 0) > 0:
                family = "bomber"
            damage_key = "planetenschaden" if line == "bombardement" else family + "Schaden"
            base_damage = effective.get(damage_key, 0)
            if base_damage <= 0:
                continue
            rule = weapon_rules[family]
            family_row = family_by_key[family]
            damage = max(1, round_half_up(base_damage * rule["damagePermille"] / 1000))
            cells = effective.get(line + "Reichweite", 2)
            if cells >= 99:
                battle_range = 100000
            else:
                cells = max(1, round_half_up(cells * family_row["rangePermille"] / 1000))
                battle_range = cells * 2500
            salvos = max(1, min(16, effective.get("torpedoSalven", 1) + rule["salvoDelta"]))
            result.append({
                "key": key,
                "damage": damage,
                "range": battle_range,
                "cooldownTicks": rule["cooldownTicks"],
                "salvos": salvos,
                "hitBonusPercent": rule["hitBonusPercent"],
                "shieldPenetrationPercent": family_row["shieldPenetrationPercent"],
                "armourPenetrationPercent": family_row["armourPenetrationPercent"],
                "shieldStrength": -1,
                "armourStrength": -1,
            })
        elif line == "deflektor":
            base = effective.get("schildStaerke", 0)
            if base <= 0:
                continue
            result.append({
                "key": key,
                "damage": 0,
                "range": 0,
                "cooldownTicks": 0,
                "salvos": 0,
                "hitBonusPercent": 0,
                "shieldPenetrationPercent": 0,
                "armourPenetrationPercent": 0,
                "shieldStrength": max(0, round_half_up(base * shield_permille / 1000)),
                "armourStrength": -1,
            })
        elif line == "panzerung":
            base = effective.get("panzerung", 0)
            if base <= 0:
                continue
            result.append({
                "key": key,
                "damage": 0,
                "range": 0,
                "cooldownTicks": 0,
                "salvos": 0,
                "hitBonusPercent": 0,
                "shieldPenetrationPercent": 0,
                "armourPenetrationPercent": 0,
                "shieldStrength": -1,
                "armourStrength": max(0, round_half_up(base * armour_permille / 1000)),
            })
    check(result, "no combat modules generated")
    check(len(result) == len({row["key"] for row in result}), "duplicate module keys generated")
    return result


def build_payload():
    return build_payload_from_documents(
        read_json(BALANCE_DIR / "budget.json"),
        read_json(BALANCE_DIR / "families.json"),
        read_json(BALANCE_DIR / "hulls.json"),
        read_json(BALANCE_DIR / "modules.json"),
    )


def build_payload_from_documents(budget_doc, families_doc, hulls_doc, modules_doc):
    budget, families, roles, overrides, weapon_rules, shield_permille, armour_permille = load_balance_documents(
        budget_doc, families_doc, hulls_doc, modules_doc)
    research, ships, stats, research_by_id = load_research()
    hulls = build_hulls(ships, research_by_id, roles, overrides)
    unknown_overrides = set(overrides) - {row["key"] for row in hulls}
    if unknown_overrides:
        raise BalanceError(f"hulls.json: unknown hull override {min(unknown_overrides)}")
    modules = build_modules(research, stats, families, weapon_rules, shield_permille, armour_permille)
    module_overrides = modules_doc.get("moduleOverrides", {})
    unknown_module_overrides = set(module_overrides) - {row["key"] for row in modules}
    if unknown_module_overrides:
        raise BalanceError(f"modules.json: unknown module override {min(unknown_module_overrides)}")
    for row in modules:
        if row["key"] in module_overrides:
            row["range"] = integer(module_overrides[row["key"]].get("range"),
                                   f"{row['key']}.range", 100, 100000)
    payload = {
        "version": VERSION,
        "budget": budget,
        "families": families,
        "hulls": hulls,
        "modules": modules,
    }
    return payload, research, ships, stats


def generate_header() -> str:
    return """#pragma once

#include <cstdint>
#include <string>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

/** Generated 0.7.0 combat balance overlay. Never part of the frozen research catalog. */
namespace FPaxCombatBalance
{
constexpr int32_t Version = 1;

struct FHull
{
    std::string Key;
    int32_t Hull = 0, Shield = 0, Armour = 0;
    int32_t EvasionPercent = 0, BattleSpeed = 0, Initiative = 0;
};
struct FModule
{
    std::string Key;
    int32_t Damage = 0, Range = 0, CooldownTicks = 0, Salvos = 0;
    int32_t HitBonusPercent = 0, ShieldPenetrationPercent = 0, ArmourPenetrationPercent = 0;
    // -1 means "not a shield/armour module"; otherwise the final strength.
    int32_t ShieldStrength = -1, ArmourStrength = -1;
};
struct FFamily
{
    std::string Key, Name, Profile;
    int32_t DamagePermille = 0, RangePermille = 0, HitBonusPercent = 0;
    int32_t CooldownTicks = 0, SalvoDelta = 0;
    int32_t ShieldPenetrationPercent = 0, ArmourPenetrationPercent = 0;
};
struct FBudget
{
    int32_t TtkRounds = 0, BaseHitPercent = 0, ArmourConstant = 0;
    int32_t ShieldHullPermille = 0, ShieldRegenerationPercent = 0, DotRounds = 0;
};

PAXSIM_API const std::vector<FHull>& Hulls();
PAXSIM_API const FHull* Hull(const std::string& Key);
PAXSIM_API const std::vector<FModule>& Modules();
PAXSIM_API const FModule* Module(const std::string& Key);
PAXSIM_API const std::vector<FFamily>& Families();
PAXSIM_API const FFamily* Family(const std::string& Key);
PAXSIM_API const FBudget& Budget();
/** SHA-256 of the normalized balance payload; 64 lowercase hex characters. */
PAXSIM_API const char* BalanceHash();
PAXSIM_API bool Validate(std::string* Error = nullptr);
}
"""


def generate_source(payload) -> str:
    lines = [
        '#include "FPaxCombatBalance.h"',
        "#include <algorithm>",
        "#include <set>",
        "",
        "namespace",
        "{",
        "template<typename T> const T* FindKey(const std::vector<T>& Values, const std::string& Key)",
        "{",
        "    const auto Found = std::find_if(Values.begin(), Values.end(), [&Key](const T& Value) { return Value.Key == Key; });",
        "    return Found != Values.end() ? &*Found : nullptr;",
        "}",
        "const std::vector<FPaxCombatBalance::FHull>& HullData()",
        "{",
        "    static const std::vector<FPaxCombatBalance::FHull> Values = {",
    ]
    for row in payload["hulls"]:
        lines.append("        {%s, %d, %d, %d, %d, %d, %d}," % (
            cpp_string(row["key"]), row["hull"], row["shield"], row["armour"],
            row["evasionPercent"], row["battleSpeed"], row["initiative"]))
    lines += ["    };", "    return Values;", "}", "const std::vector<FPaxCombatBalance::FModule>& ModuleData()", "{",
              "    static const std::vector<FPaxCombatBalance::FModule> Values = {"]
    for row in payload["modules"]:
        lines.append("        {%s, %d, %d, %d, %d, %d, %d, %d, %d, %d}," % (
            cpp_string(row["key"]), row["damage"], row["range"], row["cooldownTicks"], row["salvos"],
            row["hitBonusPercent"], row["shieldPenetrationPercent"], row["armourPenetrationPercent"],
            row["shieldStrength"], row["armourStrength"]))
    lines += ["    };", "    return Values;", "}", "const std::vector<FPaxCombatBalance::FFamily>& FamilyData()", "{",
              "    static const std::vector<FPaxCombatBalance::FFamily> Values = {"]
    for row in payload["families"]:
        lines.append("        {%s, %s, %s, %d, %d, %d, %d, %d, %d, %d}," % (
            cpp_string(row["key"]), cpp_string(row["name"]), cpp_string(row["profile"]),
            row["damagePermille"], row["rangePermille"], row["hitBonusPercent"], row["cooldownTicks"],
            row["salvoDelta"], row["shieldPenetrationPercent"], row["armourPenetrationPercent"]))
    budget = payload["budget"]
    lines += [
        "    };",
        "    return Values;",
        "}",
        "const FPaxCombatBalance::FBudget& BudgetData()",
        "{",
        "    static const FPaxCombatBalance::FBudget Value = {%d, %d, %d, %d, %d, %d};" % (
            budget["ttkRounds"], budget["baseHitPercent"], budget["armourConstant"],
            budget["shieldHullPermille"], budget["shieldRegenerationPercent"], budget["dotRounds"]),
        "    return Value;",
        "}",
        "const char Hash[] = %s;" % cpp_string(hashlib.sha256(canonical(payload)).hexdigest()),
        "}",
        "",
        "namespace FPaxCombatBalance",
        "{",
        "const std::vector<FHull>& Hulls() { return HullData(); }",
        "const FHull* Hull(const std::string& Key) { return FindKey(HullData(), Key); }",
        "const std::vector<FModule>& Modules() { return ModuleData(); }",
        "const FModule* Module(const std::string& Key) { return FindKey(ModuleData(), Key); }",
        "const std::vector<FFamily>& Families() { return FamilyData(); }",
        "const FFamily* Family(const std::string& Key) { return FindKey(FamilyData(), Key); }",
        "const FBudget& Budget() { return BudgetData(); }",
        "const char* BalanceHash() { return Hash; }",
        "",
        "bool Validate(std::string* Error)",
        "{",
        "    const auto Fail = [&](const char* Text) { if (Error) *Error = Text; return false; };",
        "    if (Hulls().empty() || Modules().empty() || Families().empty()) return Fail(\"Leere Balance-Ebene.\");",
        "    std::set<std::string> Keys;",
        "    for (const auto& Value : Hulls())",
        "    {",
        "        if (Value.Key.empty() || !Keys.insert(Value.Key).second || Value.Hull <= 0 || Value.Shield < 0",
        "            || Value.Armour < 0 || Value.EvasionPercent < 0 || Value.EvasionPercent > 90",
        "            || Value.BattleSpeed < 30 || Value.BattleSpeed > 1000 || Value.Initiative < 0 || Value.Initiative > 100)",
        "            return Fail(\"Ungueltiger Rumpfwert in der Balance-Ebene.\");",
        "    }",
        "    Keys.clear();",
        "    for (const auto& Value : Modules())",
        "    {",
        "        if (Value.Key.empty() || !Keys.insert(Value.Key).second || Value.Damage < 0 || Value.Range < 0",
        "            || Value.CooldownTicks < 0 || Value.CooldownTicks > 60 || Value.Salvos < 0 || Value.Salvos > 16",
        "            || Value.ShieldStrength < -1 || Value.ArmourStrength < -1",
        "            || (Value.Damage > 0 && (Value.CooldownTicks < 1 || Value.Salvos < 1)))",
        "            return Fail(\"Ungueltiger Modulwert in der Balance-Ebene.\");",
        "    }",
        "    Keys.clear();",
        "    for (const auto& Value : Families())",
        "    {",
        "        if (Value.Key.empty() || Value.Name.empty() || Value.Profile.empty() || !Keys.insert(Value.Key).second",
        "            || Value.DamagePermille <= 0 || Value.RangePermille <= 0 || Value.CooldownTicks < 1 || Value.CooldownTicks > 60)",
        "            return Fail(\"Ungueltige Waffenfamilie in der Balance-Ebene.\");",
        "    }",
        "    const auto& B = Budget();",
        "    if (B.TtkRounds < 3 || B.TtkRounds > 20 || B.BaseHitPercent < 40 || B.BaseHitPercent > 95",
        "        || B.ArmourConstant < 100 || B.ShieldHullPermille < 0 || B.ShieldHullPermille > 1000",
        "        || B.ShieldRegenerationPercent < 0 || B.ShieldRegenerationPercent > 50 || B.DotRounds < 0 || B.DotRounds > 10)",
        "        return Fail(\"Ungueltiges Kampfbudget in der Balance-Ebene.\");",
        "    return true;",
        "}",
        "}",
        "",
    ]
    return "\n".join(lines)


def build_manifest(payload, header: str, source: str):
    inputs = {}
    for name in ("budget.json", "families.json", "hulls.json", "modules.json"):
        inputs["Data/CombatBalance/" + name] = hashlib.sha256((BALANCE_DIR / name).read_bytes()).hexdigest()
    for name in ("research.json", "ships.json", "stats.json"):
        inputs["Data/ResearchCatalog/data/" + name] = hashlib.sha256((RESEARCH_DIR / name).read_bytes()).hexdigest()
    return {
        "version": VERSION,
        "balanceHash": hashlib.sha256(canonical(payload)).hexdigest(),
        "counts": {
            "hulls": len(payload["hulls"]),
            "modules": len(payload["modules"]),
            "families": len(payload["families"]),
        },
        "inputs": dict(sorted(inputs.items())),
        "outputs": {
            "Source/PaxSim/FPaxCombatBalance.h": hashlib.sha256(header.encode("utf-8")).hexdigest(),
            "Source/PaxSim/FPaxCombatBalance.cpp": hashlib.sha256(source.encode("utf-8")).hexdigest(),
        },
    }


def write(path: pathlib.Path, content: str):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write(content)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="verify generated files without writing")
    parser.add_argument("--report", action="store_true", help="print the resolved balance summary")
    args = parser.parse_args()

    try:
        payload, _, _, _ = build_payload()
        header = generate_header()
        source = generate_source(payload)
        manifest = build_manifest(payload, header, source)
        manifest_text = json.dumps(manifest, indent=2, ensure_ascii=False) + "\n"
        if args.report:
            print("Balance hash:", manifest["balanceHash"])
            print("Counts:", manifest["counts"])
            for row in payload["hulls"][:5]:
                print("Hull", row)
        if args.check:
            problems = []
            if HEADER.read_text(encoding="utf-8") != header:
                problems.append(str(HEADER.relative_to(ROOT)))
            if SOURCE.read_text(encoding="utf-8") != source:
                problems.append(str(SOURCE.relative_to(ROOT)))
            if MANIFEST.read_text(encoding="utf-8") != manifest_text:
                problems.append(str(MANIFEST.relative_to(ROOT)))
            if problems:
                print("Combat balance is stale: " + ", ".join(problems), file=sys.stderr)
                return 1
            print("Combat balance is current:", manifest["balanceHash"])
            return 0
        write(HEADER, header)
        write(SOURCE, source)
        write(MANIFEST, manifest_text)
        print("Combat balance generated:", manifest["balanceHash"])
        return 0
    except BalanceError as error:
        print("Combat balance error:", error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
