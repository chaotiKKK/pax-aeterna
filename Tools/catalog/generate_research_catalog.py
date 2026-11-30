"""Build-time-only canonical catalogue. Does not execute or rewrite source documents."""
import argparse
import collections
import copy
from fractions import Fraction
import hashlib
import json
import math
import pathlib
import re
import sys

SCHEMA_VERSION = 2
RANGES = {"technologies": (1000, 1999), "buildings": (2000, 2999), "hulls": (3000, 3999),
          "stats": (4000, 4999), "categories": (5000, 5999), "lines": (6000, 6999), "families": (7000, 7999),
          "modules": (15000,15999), "races": (16000,16099)}

class CatalogError(ValueError):
    pass

def parse_json(text, source="<memory>"):
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result: raise CatalogError(f"{source}: duplicate JSON field {key!r}")
            result[key] = value
        return result
    def constant(value): raise CatalogError(f"{source}: nonfinite JSON number {value}")
    def decimal(value):
        number=float(value)
        if not math.isfinite(number): raise CatalogError(f"{source}: nonfinite JSON number {value}")
        return number
    try: return json.loads(text, object_pairs_hook=pairs, parse_constant=constant, parse_float=decimal)
    except (json.JSONDecodeError, UnicodeError) as error: raise CatalogError(f"{source}: {error}") from error

def read_sources(root):
    result={name: parse_json((root / "data" / (name + ".json")).read_text(encoding="utf-8"), name)
            for name in ("research", "buildings", "ships", "stats", "meta", "balance", "budget", "modules", "races")}
    result["source_ids"]=parse_json((root/"data/ids.lock.json").read_text(encoding="utf8"),"source IDs")
    return result

def validate_sources(sources):
    def check(ok, message):
        if not ok: raise CatalogError(message)
    def text(value, label, key=False):
        check(isinstance(value, str) and bool(value.strip()), f"{label}: nonempty string required")
        check("\0" not in value, f"{label}: embedded NUL cannot be represented as a C++ C-string")
        try: value.encode("utf8")
        except UnicodeError as error: raise CatalogError(f"{label}: invalid Unicode") from error
        if key: check(re.fullmatch(r"[a-z][A-Za-z0-9_]{0,63}", value) is not None, f"{label}: invalid stable key")
    def integer(value, label, lo=0, hi=2147483647):
        check(type(value) is int and lo <= value <= hi, f"{label}: integer {lo}..{hi} required")
    def positive(value, label):
        check(type(value) in (int,float) and math.isfinite(value) and value > 0, f"{label}: positive finite number required")
    def records(rows, label):
        check(isinstance(rows,list) and bool(rows), f"{label}: nonempty list required")
        result={}
        for row in rows:
            check(isinstance(row,dict),f"{label}: record required")
            text(row.get("id"),label+".id",True)
            check(row["id"] not in result,f"{label}: duplicate ID {row['id']}")
            result[row["id"]]=row
        return result
    check(set(sources)=={"research","buildings","ships","stats","meta","balance","budget","races","modules","source_ids"},"complete version 2 source documents required")
    meta,balance,budget=sources["meta"],sources["balance"],sources["budget"]
    check(isinstance(meta,dict) and isinstance(balance,dict) and isinstance(budget,dict),"metadata/balance/budget must be objects")
    categories=records(meta.get("kategorien"),"categories");lines=records(meta.get("linien"),"lines")
    races=records(sources["races"],"races")
    for row in categories.values(): text(row.get("titel"),row["id"]+".titel");text(row.get("kurz"),row["id"]+".kurz")
    for row in lines.values():
        text(row.get("titel"),row["id"]+".titel");check(row.get("cat") in categories,f"{row['id']}: unknown category")
        if "race" in row:check(isinstance(row["race"],str) and row["race"] in races,row["id"]+": unknown line race")
    check(isinstance(meta.get("rollen"),list) and bool(meta["rollen"]),"original roles required")
    for role in meta["rollen"]:text(role,"role")
    check(len(set(meta["rollen"]))==len(meta["rollen"]),"duplicate roles")
    integer(balance.get("maxStufe"),"maxStufe",10,10)
    for field in ("kostenBasis","kostenWachstum","kostenRundung"): positive(balance.get(field),field)
    integer(balance["kostenRundung"],"kostenRundung",1)
    check(balance.get("forschungEinheit")=="FP pro Minute","research unit must be FP pro Minute")
    check(isinstance(balance.get("kategorieFaktor"),dict) and set(balance["kategorieFaktor"])==set(categories),"category factors do not match categories")
    for key,value in balance["kategorieFaktor"].items(): positive(value,"category factor "+key)
    for field in ("gebaeudeKosten","gebaeudeUnterhalt"):
        check(isinstance(balance.get(field),list) and len(balance[field])==7,field+": schema 1 requires seven building tiers")
        for value in balance[field]: integer(value,field,1)
    check(len(balance["gebaeudeKosten"])==len(balance["gebaeudeUnterhalt"]),"building price/upkeep grids differ")
    definitions=sources["stats"];check(isinstance(definitions,dict) and bool(definitions),"stat definitions required")
    for key,definition in definitions.items():
        text(key,"stat key",True);check(isinstance(definition,dict),key+": stat object required")
        text(definition.get("label"),key+".label")
        check(definition.get("art") in ("abs","pct","flag"),key+": unknown stat kind")
        check(definition.get("ueberLinien") in ("summe","maximum"),key+": unknown aggregation")
        check(definition["art"]!="flag" or definition["ueberLinien"]=="maximum",key+": flags cannot sum across lines")
        if "deckel" in definition:
            check(definition["art"]=="pct",key+": explicit percentage cap belongs to a percent stat")
            integer(definition["deckel"],key+".deckel",0,9223372036854775807)
    prefix_lines={"laser":"laser","maser":"maser","kinetik":"kinetik","plasma":"plasma","ion":"ion","graviton":"graviton","torpedo":"torpedo","jaeger":"jaeger","bomber":"bomber"}
    def stats(row, family_check=False, allow_empty=False):
        check(isinstance(row.get("stats"),dict) and (bool(row["stats"]) or allow_empty),row["id"]+": stats required")
        for key,value in row["stats"].items():
            check(key in definitions,row["id"]+": unknown stat "+key)
            integer(value,row["id"]+"."+key,-9223372036854775808,9223372036854775807)
            if definitions[key]["art"]=="flag": check(value in (0,1),row["id"]+": flag must be 0 or 1")
            if family_check and key!="jaegerKoordination":
                for prefix,line in prefix_lines.items():
                    if key.startswith(prefix) and len(key)>len(prefix) and key[len(prefix)].isupper():
                        check(row["line"]==line,row["id"]+": weapon stat belongs to line "+line)
    research=records(sources["research"],"research");grouped=collections.defaultdict(list)
    for row in research.values():
        for field in ("name","desc"): text(row.get(field),row["id"]+"."+field)
        integer(row.get("tier"),row["id"]+".tier",1,balance["maxStufe"])
        check(row.get("cat") in categories and row.get("line") in lines,row["id"]+": unknown category/line")
        check(lines[row["line"]]["cat"]==row["cat"],row["id"]+": category does not match line")
        stats(row,True);grouped[row["line"]].append(row)
        check(isinstance(row.get("req",[]),list),row["id"]+": prerequisites must be a list")
        for key in row.get("req",[]): check(isinstance(key,str) and key in research,row["id"]+": unknown prerequisite")
        research_cost(row["tier"],row["cat"],balance)
    for line,rows in grouped.items(): check(len({r["tier"] for r in rows})==len(rows),line+": duplicate tier")
    edges=effective_prerequisites(sources);done=set();active=set()
    for row in research.values():
        own=lines[row["line"]].get("race","")
        for parent in edges[row["id"]]:
            parent_race=lines[research[parent]["line"]].get("race","")
            check(not parent_race or parent_race==own,row["id"]+": prerequisite belongs to a different race")
    def visit(key):
        check(key not in active,"cycle at "+key)
        if key in done:return
        active.add(key)
        for parent in edges[key]:visit(parent)
        active.remove(key);done.add(key)
    for key in sorted(edges):visit(key)
    buildings=records(sources["buildings"],"buildings");building_families=collections.defaultdict(list)
    for row in buildings.values():
        for field in ("name","desc"):text(row.get(field),row["id"]+"."+field)
        integer(row.get("tier"),row["id"]+".tier",1,len(balance["gebaeudeKosten"]))
        check(row.get("cat") in ("planet","orbital","system"),row["id"]+": unknown building scope")
        check(row.get("req") in research,row["id"]+": unknown building technology")
        if "race" in row:check(isinstance(row["race"],str) and row["race"] in races,row["id"]+": unknown building race")
        stats(row);match=re.fullmatch(r"(.*)_\d+",row["id"])
        if match:building_families[match[1]].append(row)
    for row in records(sources["ships"],"ships").values():
        for field in ("name","desc","role"):text(row.get(field),row["id"]+"."+field)
        integer(row.get("tier"),row["id"]+".tier",1,balance["maxStufe"])
        check(row.get("req") in research,row["id"]+": unknown hull technology")
        integer(row.get("slots"),row["id"]+".slots",0,64)
        for field in ("cost","speed","masse"):integer(row.get(field),row["id"]+"."+field)
        check(isinstance(row.get("race"),str) and row["race"] in races,row["id"]+": unknown hull race")
        check(row["role"] in meta["rollen"],row["id"]+": unknown hull role")
    monotone="laserSchaden maserSchaden kinetikSchaden plasmaSchaden ionSchaden gravitonSchaden jaegerSchaden bomberSchaden plasmaNachschaden planetenschaden gebaeudeschaden orbitalabwehr systemverteidigung truppen laserReichweite maserReichweite kinetikReichweite plasmaReichweite gravitonReichweite torpedoSalven schildDurchdringung schildStaerke schildSchichten schildRegeneration planetarSchild systemSchild huelle panzerung huelleRegeneration erz nahrung produktion forschung credits energie wohnraum lager wasser treibstoff maxSlots dockplaetze".split()
    for name,rows in list(grouped.items())+list(building_families.items()):
        for key in monotone:
            values=[row["stats"][key] for row in sorted(rows,key=lambda r:r["tier"]) if key in row["stats"]]
            check(all(a<=b for a,b in zip(values,values[1:])),name+": decreasing "+key)
    if "version" in budget:integer(budget["version"],"budget.version",1)
    checks=budget.get("pruefungen");check(isinstance(checks,dict),"explicit original validation policy required")
    for key in ("schadenToleranz","schildToleranz","modulpreisToleranz","modulMedianToleranz","rumpfPreisAbfallWarn","rumpfPreisAbfallFehler","preisAusnahmeToleranz"):
        positive(checks.get(key),"validation."+key);check(checks[key]<1,"validation ratio must be below one")
    for key in ("modulJeSlot","rumpfJeSlot"):
        check(isinstance(checks.get(key),list) and len(checks[key])==2,"validation interval required")
        for value in checks[key]:integer(value,key,1)
        check(checks[key][0]<=checks[key][1],"inverted validation interval")
    for key in ("unterhaltVielfaches","deckelAbstand"):integer(checks.get(key),"validation."+key,1)
    combat=budget.get("kampf");check(isinstance(combat,dict),"combat budget required")
    for key in ("ttkRunden","trefferquoteBasis","panzerungKonstante","schildRegenerationBasis","nachschadenRunden","reichweitenBaender","reichweiteUnbegrenzt"):
        integer(combat.get(key),"combat."+key,1)
    for key in ("waffenAnteilDerSlots","schildAnteilDerHuelle"):positive(combat.get(key),"combat."+key);_permille(combat[key])
    check(combat["trefferquoteBasis"]<=100,"base hit probability exceeds 100 percent")
    check(combat["waffenAnteilDerSlots"]<=1,"weapon slot fraction exceeds one")
    check(combat["reichweiteUnbegrenzt"]>=combat["reichweitenBaender"],"unlimited range lies inside finite range bands")
    ladder=budget.get("schadenProRunde");check(isinstance(ladder,dict),"damage ladder required")
    for tier in range(1,balance["maxStufe"]+1):integer(ladder.get(str(tier)),"damage ladder",1)
    check(set(ladder)=={str(t) for t in range(1,balance["maxStufe"]+1)},"damage ladder tiers differ from research tiers")
    check(all(ladder[str(t)]<ladder[str(t+1)] for t in range(1,balance["maxStufe"])),"damage ladder must increase")
    families=budget.get("familien");check(isinstance(families,dict) and bool(families),"weapon families required")
    for key,row in families.items():
        check(key in prefix_lines,"unknown weapon family "+key)
        positive(row.get("faktor"),key+".faktor");_permille(row["faktor"])
        check(row.get("schadensSchluessel") in definitions,key+": unknown damage stat")
        integer(row.get("reichweite"),key+".range",1);text(row.get("profil"),key+".profile")
        for tech in research.values():
            stat=row["schadensSchluessel"]
            if stat not in tech["stats"]:continue
            actual=tech["stats"][stat]*tech["stats"].get(stat.replace("Schaden","Salven"),1)
            target=Fraction(ladder[str(tech["tier"])])*Fraction(str(row["faktor"]))
            check(abs(Fraction(actual)/target-1)<=Fraction(str(checks["schadenToleranz"])),tech["id"]+": damage outside original budget tolerance")
    for tech in research.values():
        if not tech["id"].startswith("sch_deflektor_"):continue
        hull=next((x for x in research.values() if x["line"]=="huelle" and x["tier"]==tech["tier"]),None)
        if hull:
            target=hull["stats"]["huelle"]*Fraction(str(combat["schildAnteilDerHuelle"]))
            check(abs(Fraction(tech["stats"]["schildStaerke"])/target-1)<=Fraction(str(checks["schildToleranz"])),tech["id"]+": shield outside original budget tolerance")
    for race in races.values():
        for field in ("name","kurz","beschreibung","profil","zweig"):text(race.get(field),race["id"]+"."+field)
        stats(race,allow_empty=True)
        check(race["zweig"] in lines and lines[race["zweig"]].get("race")==race["id"],race["id"]+": race branch ownership mismatch")
        check(isinstance(race.get("balance"),dict),race["id"]+": race balance metadata required")
        _signed_permille(race["balance"].get("abweichung"));text(race["balance"].get("grund"),race["id"]+".balance reason")
    modules=records(sources["modules"],"modules")
    for module in modules.values():
        for field in ("name","desc","art","familie"):text(module.get(field),module["id"]+"."+field)
        check(module["art"] in ("waffe","schild","modul"),module["id"]+": unknown module kind")
        integer(module.get("slots"),module["id"]+".slots",1,8);integer(module.get("masse"),module["id"]+".mass",1,8)
        integer(module.get("kosten"),module["id"]+".cost",1)
        check(checks["modulJeSlot"][0]<=Fraction(module["kosten"],module["slots"])<=checks["modulJeSlot"][1],module["id"]+": module price per slot outside original budget")
        if module["art"]=="waffe":check(module["familie"] in families,module["id"]+": unknown weapon family")
    for key in ("modulKostenWachstum","unterhaltAnteil","masseGewicht"):positive(balance.get(key),key);_permille(balance[key])
    check(isinstance(balance.get("modulRegel"),dict),"module policy required")
    for key in ("schadenProCredit","reichweiteGewicht"):positive(balance["modulRegel"].get(key),key);_permille(balance["modulRegel"][key])
    for module in modules.values():
        if module["art"]!="waffe":continue
        family=families[module["familie"]]
        salvos=next((r["stats"].get("torpedoSalven",1) for r in research.values() if r["line"]=="torpedo" and r["tier"]==1),1) if module["familie"]=="torpedo" else 1
        expected=Fraction(ladder["1"])*Fraction(str(family["faktor"]))*salvos/Fraction(str(balance["modulRegel"]["schadenProCredit"]))
        expected*=1+Fraction(str(balance["modulRegel"]["reichweiteGewicht"]))*(min(family["reichweite"],4)-1)
        check(abs(Fraction(module["kosten"])/expected-1)<=Fraction(str(checks["modulpreisToleranz"])),module["id"]+": weapon price differs from original formula")
    reference=budget.get("referenz");check(isinstance(reference,dict),"racial reference budget required")
    integer(reference.get("tier"),"reference tier",1,10);integer(reference.get("slots"),"reference slots",1,64)
    integer(reference.get("trefferquote"),"reference hit chance",1,100);positive(reference.get("waffenAnteil"),"reference weapon ratio");check(reference["waffenAnteil"]<=1,"reference weapon ratio exceeds one")
    targets=budget.get("rassenZielTtk");check(isinstance(targets,dict) and set(targets)==set(races),"racial TTK targets mismatch")
    for value in targets.values():integer(value,"racial TTK",1)
    racial=budget.get("rassenBalance");check(isinstance(racial,dict),"racial balance policy required")
    for key in ("luft","wege","ttkToleranz"):positive(racial.get(key),key);_permille(racial[key])
    order=sources["source_ids"]
    check(isinstance(order,dict) and set(order)=={"research","buildings","ships","modules"},"original string ID lock required")
    for kind,rows in (("research",research),("buildings",buildings),("ships",{r["id"]:r for r in sources["ships"]}),("modules",modules)):
        values=order[kind]
        check(isinstance(values,list) and all(isinstance(k,str) for k in values) and len(values)==len(set(values)) and set(values)==set(rows),kind+": original string ID lock differs from source keys")

def research_cost(tier, category, balance):
    if type(tier) is not int or not 1<=tier<=balance["maxStufe"]:raise CatalogError("invalid research tier")
    value=Fraction(str(balance["kostenBasis"]))*Fraction(str(balance["kostenWachstum"]))**(tier-1)*Fraction(str(balance["kategorieFaktor"][category]))
    rounding=balance["kostenRundung"]
    cost=int(value/rounding+Fraction(1,2))*rounding
    if not 0<cost<=2147483647:raise CatalogError("research cost exceeds positive int32")
    return cost

def effective_prerequisites(sources):
    result={row["id"]:set(row.get("req",[])) for row in sources["research"]}
    lines=collections.defaultdict(list)
    for row in sources["research"]:lines[row["line"]].append(row)
    for rows in lines.values():
        ordered=sorted(rows,key=lambda row:row["tier"])
        for old,new in zip(ordered,ordered[1:]):result[new["id"]].add(old["id"])
    return {key:sorted(value) for key,value in result.items()}

def make_id_lock(sources, existing=None):
    keys = {"technologies": [x["id"] for x in sources["research"]], "buildings": [x["id"] for x in sources["buildings"]],
            "hulls": [x["id"] for x in sources["ships"]], "stats": list(sources["stats"]),
            "categories": [x["id"] for x in sources["meta"]["kategorien"]], "lines": [x["id"] for x in sources["meta"]["linien"]],
            "families": list(sources["budget"]["familien"]),"modules":[x["id"] for x in sources["modules"]],"races":[x["id"] for x in sources["races"]]}
    lock=copy.deepcopy(existing) if existing is not None else {"schemaVersion":SCHEMA_VERSION,"ids":{kind:{} for kind in RANGES}}
    if not isinstance(lock,dict) or type(lock.get("schemaVersion"))is not int or lock["schemaVersion"] not in (1,SCHEMA_VERSION) or not isinstance(lock.get("ids"),dict):raise CatalogError("unsupported ID registry schema")
    expected=set(RANGES)-{"modules","races"} if lock["schemaVersion"]==1 else set(RANGES)
    if set(lock["ids"])!=expected:raise CatalogError("unsupported ID registry sections")
    lock["schemaVersion"]=SCHEMA_VERSION
    for kind in RANGES:lock["ids"].setdefault(kind,{})
    for kind,values in keys.items():
        ids=lock["ids"][kind];lo,hi=RANGES[kind]
        if not isinstance(ids,dict) or any(not isinstance(k,str) or not re.fullmatch(r"[a-z][A-Za-z0-9_]{0,63}",k) or type(v)is not int or not lo<=v<=hi for k,v in ids.items()) or len(set(ids.values()))!=len(ids):raise CatalogError("invalid ID registry "+kind)
        next_id=max(ids.values(),default=lo-1)+1
        for key in sorted(set(values)-set(ids)):
            if next_id>hi:raise CatalogError("ID registry exhausted: "+kind)
            ids[key]=next_id;next_id+=1
    return lock

def normalize(sources, lock):
    validate_sources(sources)
    if make_id_lock(sources,lock)!=lock:raise CatalogError("source keys missing from ID registry; explicit --update-id-lock required")
    ids=lock["ids"];balance=sources["balance"];edges=effective_prerequisites(sources)
    def stats(row):return sorted(({"StatId":ids["stats"][k],"Value":v} for k,v in row["stats"].items()),key=lambda x:x["StatId"])
    model={"schemaVersion":SCHEMA_VERSION,"idRegistry":lock,**{kind:[] for kind in RANGES}}
    line_races={r["id"]:r.get("race","") for r in sources["meta"]["linien"]}
    for row in sources["research"]:
        model["technologies"].append({"Id":ids["technologies"][row["id"]],"Key":row["id"],"Name":row["name"],"Description":row["desc"],
            "CategoryId":ids["categories"][row["cat"]],"LineId":ids["lines"][row["line"]],"Tier":row["tier"],"CostFP":research_cost(row["tier"],row["cat"],balance),
            "Prerequisites":sorted(ids["technologies"][x] for x in edges[row["id"]]),"Stats":stats(row),"RaceKey":line_races[row["line"]]})
    for row in sources["buildings"]:
        model["buildings"].append({"Id":ids["buildings"][row["id"]],"Key":row["id"],"Name":row["name"],"Description":row["desc"],"Scope":{"planet":"Planet","orbital":"Orbital","system":"System"}[row["cat"]],
            "Tier":row["tier"],"RequiredTechId":ids["technologies"][row["req"]],"Cost":balance["gebaeudeKosten"][row["tier"]-1],"Upkeep":balance["gebaeudeUnterhalt"][row["tier"]-1],"Stats":stats(row),"RaceKey":row.get("race","")})
    for row in sources["ships"]:
        model["hulls"].append({"Id":ids["hulls"][row["id"]],"Key":row["id"],"Name":row["name"],"Description":row["desc"],"Role":row["role"],
            "Tier":row["tier"],"RequiredTechId":ids["technologies"][row["req"]],"ModuleSlots":row["slots"],"Cost":row["cost"],"Speed":row["speed"],"RaceKey":row["race"],"Mass":row["masse"]})
    for key,row in sources["stats"].items():model["stats"].append({"Id":ids["stats"][key],"Key":key,"Name":row["label"],"Kind":{"abs":"Absolute","pct":"Percent","flag":"Flag"}[row["art"]],"AcrossLines":{"maximum":"Maximum","summe":"Sum"}[row["ueberLinien"]],"ClampMaximum":row.get("deckel",0),"bHasClampMaximum":"deckel" in row})
    for row in sources["meta"]["kategorien"]:model["categories"].append({"Id":ids["categories"][row["id"]],"Key":row["id"],"Name":row["titel"],"ShortName":row["kurz"]})
    for row in sources["meta"]["linien"]:model["lines"].append({"Id":ids["lines"][row["id"]],"Key":row["id"],"Name":row["titel"],"CategoryId":ids["categories"][row["cat"]],"RaceKey":row.get("race","")})
    for key,row in sources["budget"]["familien"].items():model["families"].append({"Id":ids["families"][key],"Key":key,"Profile":row["profil"],"DamageStatId":ids["stats"][row["schadensSchluessel"]],"DamageFactorPermille":_permille(row["faktor"]),"Range":row["reichweite"]})
    combat=sources["budget"]["kampf"]
    model["budget"]={"Version":sources["budget"].get("version",0),"TtkRounds":combat["ttkRunden"],"WeaponSlotPermille":_permille(combat["waffenAnteilDerSlots"]),"BaseHitPercent":combat["trefferquoteBasis"],
        "ArmourConstant":combat["panzerungKonstante"],"ShieldHullPermille":_permille(combat["schildAnteilDerHuelle"]),"ShieldRegenerationPercent":combat["schildRegenerationBasis"],"DotRounds":combat["nachschadenRunden"],
        "RangeBands":combat["reichweitenBaender"],"UnlimitedRange":combat["reichweiteUnbegrenzt"],"DamageByTier":[sources["budget"]["schadenProRunde"][str(t)] for t in range(1,balance["maxStufe"]+1)]}
    for row in sources["modules"]:model["modules"].append({"Id":ids["modules"][row["id"]],"Key":row["id"],"Name":row["name"],"Description":row["desc"],"Kind":row["art"],"Family":row["familie"],"Slots":row["slots"],"Cost":row["kosten"],"Mass":row["masse"]})
    for row in sources["races"]:model["races"].append({"Id":ids["races"][row["id"]],"Key":row["id"],"Name":row["name"],"ShortName":row["kurz"],"Description":row["beschreibung"],"Profile":row["profil"],"ResearchLineId":ids["lines"][row["zweig"]],"Stats":stats(row),"BalanceDeviationPermille":_signed_permille(row["balance"]["abweichung"]),"BalanceReason":row["balance"]["grund"]})
    model["roles"]=sources["meta"]["rollen"][:]
    model["modulePolicy"]={"CostGrowthPermille":_permille(balance["modulKostenWachstum"]),"UpkeepPermille":_permille(balance["unterhaltAnteil"]),"DamagePerCreditPermille":_permille(balance["modulRegel"]["schadenProCredit"]),"RangeWeightPermille":_permille(balance["modulRegel"]["reichweiteGewicht"]),"MassWeightPermille":_permille(balance["masseGewicht"])}
    reference=sources["budget"]["referenz"];racial=sources["budget"]["rassenBalance"]
    model["racialBudget"]={"ReferenceTier":reference["tier"],"ReferenceSlots":reference["slots"],"ReferenceWeaponSlotPermille":_permille(reference["waffenAnteil"]),"ReferenceHitPercent":reference["trefferquote"],"SlackPermille":_permille(racial["luft"]),"PathWeightPermille":_permille(racial["wege"]),"TtkTolerancePermille":_permille(racial["ttkToleranz"]),"Targets":[{"RaceKey":key,"TargetRounds":value} for key,value in sorted(sources["budget"]["rassenZielTtk"].items())]}
    source_types={"research":"technologies","buildings":"buildings","ships":"hulls","modules":"modules"}
    model["sourceIdOrder"]={key:[ids[source_types[key]][name] for name in values] for key,values in sources["source_ids"].items()}
    def canonical_original(value):
        if isinstance(value,dict):return {key:canonical_original(item) for key,item in value.items()}
        if isinstance(value,list):
            ordered=sorted(value,key=lambda row:row["id"]) if value and all(isinstance(row,dict) and "id" in row for row in value) else value
            return [canonical_original(item) for item in ordered]
        return value
    # Hash the complete original definitions too, including explicit validation/provenance metadata.
    # This payload is build-time-only; generated runtime code still contains no JSON loader.
    model["originalDefinitions"]=canonical_original(sources)
    for kind in RANGES:model[kind].sort(key=lambda row:row["Id"])
    return model

def catalog_hash(model):
    data=json.dumps(model,ensure_ascii=False,sort_keys=True,separators=(",",":"),allow_nan=False).encode("utf8")
    return hashlib.sha256(data).hexdigest()

def cpp_string(value):
    result='"'
    escapes={34:r'\"',92:r'\\',10:r'\n',13:r'\r',9:r'\t'}
    for byte in value.encode("utf8"):
        result+=escapes.get(byte,chr(byte) if 32<=byte<127 else "\\%03o"%byte)
    return result+'"'

def render_cpp(model):
    def integer_list(values):return "{"+",".join(str(x) for x in values)+"}"
    def int64(value):return "(-9223372036854775807LL - 1LL)" if value==-(2**63) else str(value)+"LL"
    def stat_list(values):return "{"+",".join("{%d,%s}"%(x["StatId"],int64(x["Value"])) for x in values)+"}"
    def row_cpp(row,fields):
        parts=[]
        for field in fields:
            value=row[field]
            if field=="Stats":parts.append(stat_list(value))
            elif field in ("Prerequisites","DamageByTier"):parts.append(integer_list(value))
            elif field=="Targets":parts.append("{"+",".join("{"+cpp_string(x["RaceKey"])+","+str(x["TargetRounds"])+"}" for x in value)+"}")
            elif field=="ClampMaximum":parts.append(int64(value))
            elif field in ("AcrossLines","Scope") or (field=="Kind" and "AcrossLines" in row):
                prefix={"Kind":"EPaxResearchStatKind","AcrossLines":"EPaxResearchAggregation","Scope":"EPaxResearchBuildingScope"}[field];parts.append(prefix+"::"+value)
            elif isinstance(value,str):parts.append(cpp_string(value))
            elif isinstance(value,bool):parts.append("true" if value else "false")
            else:parts.append(str(value))
        return "{"+",".join(parts)+"}"
    lists=[("Technologies","FPaxResearchTechDefinition","technologies","Id Key Name Description CategoryId LineId Tier CostFP Prerequisites Stats RaceKey"),
        ("Buildings","FPaxResearchBuildingDefinition","buildings","Id Key Name Description Scope Tier RequiredTechId Cost Upkeep Stats RaceKey"),
        ("Hulls","FPaxResearchHullDefinition","hulls","Id Key Name Description Role Tier RequiredTechId ModuleSlots Cost Speed RaceKey Mass"),
        ("Stats","FPaxResearchStatDefinition","stats","Id Key Name Kind AcrossLines ClampMaximum bHasClampMaximum"),("Categories","FPaxResearchCategoryDefinition","categories","Id Key Name ShortName"),
        ("Lines","FPaxResearchLineDefinition","lines","Id Key Name CategoryId RaceKey"),("WeaponFamilies","FPaxResearchWeaponFamilyDefinition","families","Id Key Profile DamageStatId DamageFactorPermille Range"),
        ("Modules","FPaxResearchModuleDefinition","modules","Id Key Name Description Kind Family Slots Cost Mass"),
        ("Races","FPaxResearchRaceDefinition","races","Id Key Name ShortName Description Profile ResearchLineId Stats BalanceDeviationPermille BalanceReason")]
    out=['#include "FPaxResearchCatalog.h"','', '// Generated by Tools/catalog/generate_research_catalog.py; do not hand-edit.', '#include <algorithm>','#include <map>','#include <set>','']
    for method,kind,key,fields in lists:
        out += [f'const std::vector<{kind}>& FPaxResearchCatalog::{method}()', '{',f'    static const std::vector<{kind}> Values = {{']
        out += ['        '+row_cpp(row,fields.split())+',' for row in model[key]]
        out += ['    };','    return Values;','}','']
    fields="Version TtkRounds WeaponSlotPermille BaseHitPercent ArmourConstant ShieldHullPermille ShieldRegenerationPercent DotRounds RangeBands UnlimitedRange DamageByTier".split()
    out += ['const FPaxResearchBudgetDefinition& FPaxResearchCatalog::CombatBudget()','{','    static const FPaxResearchBudgetDefinition Value = '+row_cpp(model['budget'],fields)+';','    return Value;','}',
            'const char* FPaxResearchCatalog::CatalogHash() { return '+cpp_string(catalog_hash(model))+'; }','']
    for method,kind,key,fields in (("ModulePolicy","FPaxResearchModulePolicyDefinition","modulePolicy","CostGrowthPermille UpkeepPermille DamagePerCreditPermille RangeWeightPermille MassWeightPermille"),("RacialBudget","FPaxResearchRacialBudgetDefinition","racialBudget","ReferenceTier ReferenceSlots ReferenceWeaponSlotPermille ReferenceHitPercent SlackPermille PathWeightPermille TtkTolerancePermille Targets")):
        out += [f'const {kind}& FPaxResearchCatalog::{method}()', '{',f'    static const {kind} Value = '+row_cpp(model[key],fields.split())+';','    return Value;','}']
    out += ['const std::vector<std::string>& FPaxResearchCatalog::Roles()','{','    static const std::vector<std::string> Values = {'+','.join(cpp_string(x) for x in model['roles'])+'};','    return Values;','}']
    out += ['const std::vector<int32_t>& FPaxResearchCatalog::SourceIdOrder(const std::string& Kind)','{']
    for kind,values in sorted(model["sourceIdOrder"].items()):out += ['    if (Kind == '+cpp_string(kind)+') { static const std::vector<int32_t> Values = '+integer_list(values)+'; return Values; }']
    out += ['    static const std::vector<int32_t> Empty; return Empty;','}']
    out.append(pathlib.Path(__file__).with_name("FPaxResearchCatalogRuntime.cpp.inc").read_text(encoding="utf8"))
    return '\n'.join(out).rstrip()+'\n'

def _permille(value):
    number=_signed_permille(value)
    if number<=0:raise CatalogError("budget factor must be positive permille")
    return number

def _signed_permille(value):
    if type(value)not in (int,float) or not math.isfinite(value):raise CatalogError("finite numeric ratio required")
    number=Fraction(str(value))*1000
    if number.denominator!=1 or not -2147483648<=number<=2147483647:raise CatalogError("ratio cannot be represented exactly as signed int32 permille")
    return int(number)

def verify_receipt(root):
    manifest=parse_json((root/"manifest.json").read_text(encoding="utf8"),"manifest.json")
    for name,record in manifest["files"].items():
        path=(root/name).resolve()
        if not path.is_relative_to(root.resolve()):raise CatalogError("receipt path escapes catalog directory")
        raw=path.read_bytes()
        if len(raw)!=record["bytes"] or hashlib.sha256(raw).hexdigest()!=record["sha256"]:raise CatalogError("source receipt mismatch: "+name)
    return manifest

def _write(path,text):
    if path.exists() and path.read_text(encoding="utf8")==text:return
    path.parent.mkdir(parents=True,exist_ok=True)
    temporary=path.with_name(path.name+".tmp")
    temporary.write_text(text,encoding="utf8",newline="\n");temporary.replace(path)

def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check",action="store_true",help="Read-only check of source receipts, lock and generated C++")
    parser.add_argument("--update-id-lock",action="store_true",help="Explicitly append new keys without reassigning any reserved ID")
    args=parser.parse_args(argv)
    if args.check and args.update_id_lock:parser.error("--check cannot update the ID lock")
    repo=pathlib.Path(__file__).resolve().parents[2];root=repo/"Data"/"ResearchCatalog"
    try:
        manifest=verify_receipt(root);sources=read_sources(root);validate_sources(sources)
        lock_path=root/"id-lock.json"
        existing=parse_json(lock_path.read_text(encoding="utf8"),"id-lock.json") if lock_path.exists() else None
        if existing is None and not args.update_id_lock:raise CatalogError("initial ID registry requires explicit --update-id-lock")
        lock=make_id_lock(sources,existing) if args.update_id_lock else existing
        model=normalize(sources,lock)
        actual={kind:len(model[kind]) for kind in RANGES}
        if actual!=manifest["expectedCounts"]:raise CatalogError("source counts differ from the reviewed manifest")
        targets={repo/"Source"/"PaxSim"/"FPaxResearchCatalog.h":pathlib.Path(__file__).with_name("FPaxResearchCatalog.h.template").read_text(encoding="utf8"),
                 repo/"Source"/"PaxSim"/"FPaxResearchCatalog.cpp":render_cpp(model)}
        if args.check:
            for path,text in targets.items():
                if not path.exists() or path.read_text(encoding="utf8")!=text:raise CatalogError("stale generated file: "+str(path.relative_to(repo)))
        else:
            if args.update_id_lock:_write(lock_path,json.dumps(lock,indent=2,ensure_ascii=False,sort_keys=True)+'\n')
            for path,text in targets.items():_write(path,text)
        print(json.dumps({"valid":True,"schemaVersion":SCHEMA_VERSION,"catalogHash":catalog_hash(model),"counts":actual,"effectivePrerequisites":sum(map(len,effective_prerequisites(sources).values())),"totalResearchFP":sum(x["CostFP"] for x in model["technologies"])},sort_keys=True))
        return 0
    except (CatalogError,OSError,KeyError,TypeError) as error:
        print("Catalog validation failed: "+str(error),file=sys.stderr);return 1

if __name__=="__main__":sys.exit(main())
