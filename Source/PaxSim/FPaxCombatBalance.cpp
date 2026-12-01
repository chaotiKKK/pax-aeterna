#include "FPaxCombatBalance.h"
#include <algorithm>
#include <set>

namespace
{
template<typename T> const T* FindKey(const std::vector<T>& Values, const std::string& Key)
{
    const auto Found = std::find_if(Values.begin(), Values.end(), [&Key](const T& Value) { return Value.Key == Key; });
    return Found != Values.end() ? &*Found : nullptr;
}
const std::vector<FPaxCombatBalance::FHull>& HullData()
{
    static const std::vector<FPaxCombatBalance::FHull> Values = {
        {"sh_sonde", 60, 0, 0, 22, 380, 18},
        {"sh_jaeger", 75, 0, 0, 18, 320, 16},
        {"sh_bomber", 135, 0, 0, 18, 320, 16},
        {"sh_korvette", 95, 11, 40, 10, 260, 12},
        {"sh_fregatte", 171, 21, 40, 10, 260, 12},
        {"sh_zerstoerer", 352, 70, 90, 5, 210, 10},
        {"sh_kreuzer", 616, 123, 90, 5, 210, 10},
        {"sh_schwerer_kreuzer", 1045, 209, 90, 5, 210, 10},
        {"sh_traeger", 950, 143, 60, 3, 190, 8},
        {"sh_schlachtschiff", 2080, 624, 160, 0, 150, 6},
        {"sh_titan", 3380, 1014, 160, 0, 150, 6},
        {"sh_leviathan", 5460, 1638, 160, 0, 150, 6},
        {"sh_dreadnought", 8840, 2652, 160, 0, 150, 6},
        {"sh_festung", 15950, 4785, 160, 0, 150, 6},
        {"sh_kolonie", 50, 0, 0, 2, 180, 4},
        {"sh_transporter", 50, 0, 0, 2, 180, 4},
        {"sh_grossfrachter", 160, 0, 0, 2, 180, 4},
        {"sh_tanker", 90, 0, 0, 2, 180, 4},
        {"sh_versorger", 208, 17, 30, 6, 200, 8},
        {"sh_reparatur", 364, 29, 30, 6, 200, 8},
        {"sh_minenleger", 153, 12, 60, 4, 200, 8},
        {"sh_spaeher", 392, 0, 0, 26, 340, 18},
        {"sh_kommandoschiff", 208, 17, 30, 6, 200, 8},
        {"sh_belagerung", 272, 22, 60, 4, 200, 8},
        {"sh_superwaffe", 6800, 544, 60, 4, 130, 8},
        {"sh_landungsschiff", 192, 0, 0, 2, 180, 4},
        {"sh_org_spore", 70, 0, 0, 22, 340, 18},
        {"sh_org_schwarm", 75, 0, 0, 18, 320, 16},
        {"sh_org_verdauer", 135, 0, 0, 18, 320, 16},
        {"sh_org_kokon", 95, 13, 40, 10, 260, 12},
        {"sh_org_ranke", 171, 21, 40, 10, 260, 12},
        {"sh_org_brut", 352, 70, 90, 5, 210, 10},
        {"sh_org_symbiose", 616, 123, 90, 5, 210, 10},
        {"sh_org_herz", 1045, 209, 90, 5, 210, 10},
        {"sh_org_mutter", 950, 143, 60, 3, 190, 8},
        {"sh_org_lebensraum", 2080, 624, 160, 0, 150, 6},
        {"sh_org_weltkoerper", 5460, 1638, 160, 0, 150, 6},
        {"sh_org_samenkapsel", 50, 0, 0, 2, 180, 4},
        {"sh_org_fresser", 90, 0, 0, 2, 180, 4},
        {"sh_org_regenerator", 364, 29, 30, 6, 200, 8},
        {"sh_org_saeure", 272, 22, 60, 4, 200, 8},
        {"sh_org_weltfresser", 7480, 598, 60, 4, 200, 8},
        {"sh_kri_splitter", 70, 0, 0, 22, 340, 18},
        {"sh_kri_nadel", 75, 0, 0, 18, 320, 16},
        {"sh_kri_speer", 135, 0, 0, 18, 320, 16},
        {"sh_kri_prisma", 95, 11, 40, 11, 260, 12},
        {"sh_kri_facette", 171, 21, 40, 10, 260, 12},
        {"sh_kri_achat", 352, 70, 90, 5, 210, 10},
        {"sh_kri_druse", 616, 123, 90, 5, 210, 10},
        {"sh_kri_schwarmkuppel", 950, 143, 60, 3, 190, 8},
        {"sh_kri_kathedrale", 2080, 624, 160, 0, 150, 6},
        {"sh_kri_monolith", 5460, 1638, 160, 0, 150, 6},
        {"sh_kri_urkristall", 16500, 4950, 160, 0, 150, 6},
        {"sh_kri_garten", 50, 0, 0, 2, 180, 4},
        {"sh_kri_ader", 90, 0, 0, 2, 180, 4},
        {"sh_kri_resonanz", 208, 17, 30, 6, 200, 8},
        {"sh_kri_singular", 5780, 462, 60, 4, 200, 8},
    };
    return Values;
}
const std::vector<FPaxCombatBalance::FModule>& ModuleData()
{
    static const std::vector<FPaxCombatBalance::FModule> Values = {
        {"kon_panzerung_1", 0, 0, 0, 0, 0, 0, 0, -1, 110},
        {"kon_panzerung_2", 0, 0, 0, 0, 0, 0, 0, -1, 154},
        {"kon_panzerung_3", 0, 0, 0, 0, 0, 0, 0, -1, 198},
        {"kon_panzerung_4", 0, 0, 0, 0, 0, 0, 0, -1, 253},
        {"kon_panzerung_5", 0, 0, 0, 0, 0, 0, 0, -1, 319},
        {"kon_panzerung_6", 0, 0, 0, 0, 0, 0, 0, -1, 407},
        {"kon_panzerung_7", 0, 0, 0, 0, 0, 0, 0, -1, 506},
        {"kon_panzerung_8", 0, 0, 0, 0, 0, 0, 0, -1, 638},
        {"waf_laser_1", 40, 2500, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_2", 46, 5000, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_3", 55, 7500, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_4", 67, 7500, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_5", 81, 7500, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_6", 99, 10000, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_7", 121, 10000, 7, 1, 14, 0, 0, -1, -1},
        {"waf_laser_8", 148, 10000, 7, 1, 14, 0, 0, -1, -1},
        {"waf_maser_1", 31, 5000, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_2", 35, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_3", 42, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_4", 51, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_5", 62, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_6", 76, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_maser_7", 93, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_kinetik_1", 51, 2500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_2", 58, 2500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_3", 69, 2500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_4", 85, 2500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_5", 102, 7500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_6", 125, 7500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_7", 153, 7500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_kinetik_8", 187, 7500, 8, 1, 0, 0, 5, -1, -1},
        {"waf_torpedo_1", 26, 7500, 10, 2, -4, 0, 0, -1, -1},
        {"waf_torpedo_2", 30, 7500, 10, 2, -4, 0, 0, -1, -1},
        {"waf_torpedo_3", 24, 7500, 10, 3, -4, 0, 0, -1, -1},
        {"waf_torpedo_4", 29, 7500, 10, 3, -4, 0, 0, -1, -1},
        {"waf_torpedo_5", 26, 7500, 10, 4, -4, 0, 0, -1, -1},
        {"waf_torpedo_6", 32, 7500, 10, 4, -4, 0, 0, -1, -1},
        {"waf_torpedo_7", 26, 7500, 10, 6, -4, 0, 0, -1, -1},
        {"waf_torpedo_8", 32, 7500, 10, 6, -4, 0, 0, -1, -1},
        {"waf_plasma_1", 35, 2500, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_2", 40, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_3", 49, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_4", 59, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_5", 72, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_6", 87, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_7", 107, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_ion_1", 6, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_2", 6, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_3", 8, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_4", 9, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_5", 11, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_6", 14, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_graviton_5", 126, 5000, 10, 1, 2, 0, 0, -1, -1},
        {"waf_graviton_6", 155, 5000, 10, 1, 2, 0, 0, -1, -1},
        {"waf_graviton_7", 189, 100000, 10, 1, 2, 0, 0, -1, -1},
        {"waf_graviton_8", 231, 100000, 10, 1, 2, 0, 0, -1, -1},
        {"waf_graviton_9", 285, 100000, 10, 1, 2, 0, 0, -1, -1},
        {"waf_jaeger_1", 29, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_bomber_2", 76, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_jaeger_3", 40, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_jaeger_4", 40, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_jaeger_5", 40, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_jaeger_6", 40, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"sch_deflektor_1", 0, 0, 0, 0, 0, 0, 0, 44, -1},
        {"sch_deflektor_2", 0, 0, 0, 0, 0, 0, 0, 77, -1},
        {"sch_deflektor_3", 0, 0, 0, 0, 0, 0, 0, 138, -1},
        {"sch_deflektor_4", 0, 0, 0, 0, 0, 0, 0, 242, -1},
        {"sch_deflektor_5", 0, 0, 0, 0, 0, 0, 0, 407, -1},
        {"sch_deflektor_6", 0, 0, 0, 0, 0, 0, 0, 682, -1},
        {"sch_deflektor_7", 0, 0, 0, 0, 0, 0, 0, 1100, -1},
        {"sch_deflektor_8", 0, 0, 0, 0, 0, 0, 0, 1760, -1},
        {"waf_bomber_3", 91, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_bomber_4", 111, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_bomber_5", 134, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_bomber_6", 164, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_bomber_7", 200, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_bomber_8", 244, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_plasma_8", 130, 5000, 8, 1, 2, 0, 0, -1, -1},
        {"waf_ion_7", 17, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_ion_8", 21, 5000, 6, 1, 4, 0, 0, -1, -1},
        {"waf_jaeger_7", 87, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_jaeger_8", 106, 5000, 7, 1, 6, 0, 0, -1, -1},
        {"waf_bomber_1", 66, 5000, 9, 1, 2, 0, 0, -1, -1},
        {"waf_maser_8", 113, 7500, 7, 1, 8, 0, 0, -1, -1},
        {"waf_jaeger_2", 33, 5000, 7, 1, 6, 0, 0, -1, -1},
    };
    return Values;
}
const std::vector<FPaxCombatBalance::FFamily>& FamilyData()
{
    static const std::vector<FPaxCombatBalance::FFamily> Values = {
        {"laser", "Laser", "Reichweite und Genauigkeit, keine Durchdringung.", 1000, 1000, 12, 7, 0, 0, 0},
        {"maser", "Maser", "Etwas schw\303\244cher, daf\303\274r genauer und systemst\303\266rend.", 900, 1000, 14, 7, 0, 0, 0},
        {"kinetik", "Kinetik", "Harter Treffer auf kurze Distanz, hohe Panzerdurchdringung.", 1100, 1000, 0, 8, 0, 0, 5},
        {"plasma", "Plasma", "Grundschaden plus Nachschaden \303\274ber zwei Runden.", 950, 1000, 2, 8, 0, 0, 0},
        {"ion", "Ion", "Schwacher Schaden, Wirkung \303\274ber Systemausfall und Schildabschaltung.", 400, 1000, 4, 6, 0, 0, 0},
        {"graviton", "Graviton", "Ignoriert Panzerung vollst\303\244ndig, langsam und erst ab Stufe 5 verf\303\274gbar.", 1250, 1000, 2, 10, 0, 0, 0},
        {"torpedo", "Torpedo", "Mehrere Treffer pro Runde, anf\303\244llig f\303\274r Punktverteidigung.", 1000, 1000, -4, 10, 0, 0, 0},
        {"jaeger", "J\303\244ger", "Staffelwaffe gegen alles Kleine, abh\303\244ngig vom Tr\303\244ger.", 900, 1000, 6, 7, 0, 0, 0},
        {"bomber", "Bomber", "Staffel gegen Gro\303\237schiffe, wird von Punktverteidigung abgefangen.", 1100, 1000, 2, 9, 0, 0, 0},
        {"bombardement", "Bombardement", "Planetare Bombardierung, nicht im Schiff-zu-Schiff-Gefecht.", 1000, 1000, 0, 12, 0, 0, 0},
    };
    return Values;
}
const FPaxCombatBalance::FBudget& BudgetData()
{
    static const FPaxCombatBalance::FBudget Value = {6, 76, 1000, 390, 5, 2};
    return Value;
}
const char Hash[] = "2c240b26c3989efa18459c580fb103db099938f692adeb5797f8eb8852421b1c";
}

namespace FPaxCombatBalance
{
const std::vector<FHull>& Hulls() { return HullData(); }
const FHull* Hull(const std::string& Key) { return FindKey(HullData(), Key); }
const std::vector<FModule>& Modules() { return ModuleData(); }
const FModule* Module(const std::string& Key) { return FindKey(ModuleData(), Key); }
const std::vector<FFamily>& Families() { return FamilyData(); }
const FFamily* Family(const std::string& Key) { return FindKey(FamilyData(), Key); }
const FBudget& Budget() { return BudgetData(); }
const char* BalanceHash() { return Hash; }

bool Validate(std::string* Error)
{
    const auto Fail = [&](const char* Text) { if (Error) *Error = Text; return false; };
    if (Hulls().empty() || Modules().empty() || Families().empty()) return Fail("Leere Balance-Ebene.");
    std::set<std::string> Keys;
    for (const auto& Value : Hulls())
    {
        if (Value.Key.empty() || !Keys.insert(Value.Key).second || Value.Hull <= 0 || Value.Shield < 0
            || Value.Armour < 0 || Value.EvasionPercent < 0 || Value.EvasionPercent > 90
            || Value.BattleSpeed < 30 || Value.BattleSpeed > 1000 || Value.Initiative < 0 || Value.Initiative > 100)
            return Fail("Ungueltiger Rumpfwert in der Balance-Ebene.");
    }
    Keys.clear();
    for (const auto& Value : Modules())
    {
        if (Value.Key.empty() || !Keys.insert(Value.Key).second || Value.Damage < 0 || Value.Range < 0
            || Value.CooldownTicks < 0 || Value.CooldownTicks > 60 || Value.Salvos < 0 || Value.Salvos > 16
            || Value.ShieldStrength < -1 || Value.ArmourStrength < -1
            || (Value.Damage > 0 && (Value.CooldownTicks < 1 || Value.Salvos < 1)))
            return Fail("Ungueltiger Modulwert in der Balance-Ebene.");
    }
    Keys.clear();
    for (const auto& Value : Families())
    {
        if (Value.Key.empty() || Value.Name.empty() || Value.Profile.empty() || !Keys.insert(Value.Key).second
            || Value.DamagePermille <= 0 || Value.RangePermille <= 0 || Value.CooldownTicks < 1 || Value.CooldownTicks > 60)
            return Fail("Ungueltige Waffenfamilie in der Balance-Ebene.");
    }
    const auto& B = Budget();
    if (B.TtkRounds < 3 || B.TtkRounds > 20 || B.BaseHitPercent < 40 || B.BaseHitPercent > 95
        || B.ArmourConstant < 100 || B.ShieldHullPermille < 0 || B.ShieldHullPermille > 1000
        || B.ShieldRegenerationPercent < 0 || B.ShieldRegenerationPercent > 50 || B.DotRounds < 0 || B.DotRounds > 10)
        return Fail("Ungueltiges Kampfbudget in der Balance-Ebene.");
    return true;
}
}
