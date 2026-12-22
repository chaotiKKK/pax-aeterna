#include "FPaxCampaignInternal.h"
#include "FPaxCombatBalance.h"
#include <set>
#include <map>
using namespace PaxCampaignInternal;

const std::vector<FPaxCampaignTechDefinition>& LegacyTechnologies()
{
    static const std::vector<FPaxCampaignTechDefinition> Values = {
        {1,"Industrie","Legierungswerk, Handel, Werft und Habitat.",12,{}},
        {2,"Angewandte Energie","Ionenwaffen und Sensoren.",16,{}},
        {3,"Raketensteuerung","Raketenbucht mit hoher Reichweite.",20,{2}},
        {4,"Feldtheorie","Regenerierende Schiffsschilde.",20,{2}},
        {5,"Kreuzerbau","Vier Modulplaetze fuer eigene Kreuzer.",28,{1}},
        {6,"Fortgeschrittene Reaktoren","Reaktor II erzeugt 12 Leistung.",24,{2}},
        {7,"Linienschiffbau","Schwere Schiffe mit sechs Modulplaetzen.",36,{5,6}},
        {8,"Kommandodoktrin","Flaggschiffe, Fuehrungsmodul und Kommandokern.",48,{7,4}},
        {9,"Ionenantrieb","Zusatzantrieb fuer schnellere Flotten.",18,{1}}
    }; return Values;
}
const std::vector<FPaxCampaignBuildingDefinition>& LegacyBuildings()
{
    static const std::vector<FPaxCampaignBuildingDefinition> Values = {
        {1,"Energieanlage","Erzeugt Energie pro Wirtschaftszyklus.",0,{12,8,0,0},16,{12,0,0,0}},
        {2,"Legierungswerk","Erzeugt Legierungen fuer Flotten und Ausbau.",1,{15,16,0,0},24,{0,6,0,0}},
        {3,"Handelsstation","Erzeugt Einfluss.",1,{12,12,4,0},20,{0,0,4,0}},
        {4,"Forschungslabor","Erzeugt Forschungspunkte.",0,{16,14,0,0},24,{0,0,0,6}},
        {5,"Werft","Baut und modernisiert eigene Schiffe.",1,{20,25,0,0},24,{0,0,0,0}},
        {6,"Habitat","Erweitert die bewohnte Kolonie.",1,{20,20,8,0},28,{2,1,0,0}}
    }; return Values;
}
const std::vector<FPaxCampaignHullDefinition>& LegacyHulls()
{
    static const std::vector<FPaxCampaignHullDefinition> Values = {
        {1,"Arche","Kolonisiert einen freien Planeten; wird dabei verbraucht.",0,0,260,24,{20,40,0,0},32},
        {2,"Korvette","Leichtes Schiff mit zwei Modulen.",0,2,150,16,{10,30,0,0},24},
        {3,"Kreuzer","Vier Module und robuste Huelle.",5,4,780,20,{25,80,0,0},40},
        {4,"Linienschiff","Sechs Module fuer schwere Gefechte.",7,6,1500,24,{40,140,0,0},56},
        {5,"Flaggschiff","Kommandoschiff; Fuehrungsbonus stapelt nicht.",8,8,2000,28,{50,180,15,0},64}
    }; return Values;
}
const std::vector<FPaxCampaignCoreDefinition>& LegacyCores()
{
    static const std::vector<FPaxCampaignCoreDefinition> Values = {
        {6,"Reaktor I","Eigener Kernplatz; erzeugt sechs Leistung.",0,6,{4,8,0,0}},
        {10,"Reaktor II","Erzeugt zwoelf Leistung.",6,12,{8,18,0,0}},
        {11,"Kommandokern","Erzeugt zwanzig Leistung fuer schwere Flotten.",8,20,{15,30,4,0}}
    }; return Values;
}
const std::vector<FPaxCampaignModuleDefinition>& LegacyModules()
{
    static const std::vector<FPaxCampaignModuleDefinition> Values = {
        {1,"Kinetikbatterie","Mittlere Reichweite und kurze Feuerpause.",EPaxCampaignModuleKind::Weapon,0,2,14,6000,8,{2,6,0,0}},
        {2,"Ionenlanze","Starker Schaden im Nahbereich.",EPaxCampaignModuleKind::Weapon,2,3,24,4000,10,{3,9,0,0}},
        {3,"Raketenbucht","Grosse Reichweite mit langsamer Feuerfolge.",EPaxCampaignModuleKind::Weapon,3,2,20,10000,14,{3,10,0,0}},
        {4,"Schildemitter","80 Schildpunkte und langsame Regeneration.",EPaxCampaignModuleKind::Shield,4,2,0,0,0,{3,12,0,0}},
        {5,"Panzerung","Verringert eingehenden Huellenschaden.",EPaxCampaignModuleKind::Armour,0,1,0,0,0,{2,6,0,0}},
        {7,"Fuehrungsmodul","Nur Flaggschiff: maximal zehn Prozent Flottenbonus.",EPaxCampaignModuleKind::Command,8,3,0,0,0,{5,20,3,0}},
        {8,"Zielsensor","Erhoeht die Waffenreichweite um 25 Prozent.",EPaxCampaignModuleKind::Sensor,2,1,0,0,0,{2,6,0,0}},
        {9,"Ionenantrieb","Erhoeht die Bewegungsgeschwindigkeit um 25 Prozent.",EPaxCampaignModuleKind::Engine,9,2,0,0,0,{3,8,0,0}}
    }; return Values;
}
const std::vector<FPaxCampaignTraitDefinition>& FPaxCampaignCatalog::Traits()
{
    static const std::vector<FPaxCampaignTraitDefinition> Values = {
        {1,"Industriell","15 Prozent mehr Wirtschaftsertrag.",3,15,0,0,0,0},
        {2,"Wissenschaftlich","20 Prozent mehr Forschung.",3,0,20,0,0,0},
        {3,"Kriegerisch","15 Prozent mehr Waffenschaden.",3,0,0,0,15,0},
        {4,"Widerstandsfaehig","15 Prozent mehr Huellenpunkte.",3,0,0,15,0,0},
        {5,"Zerbrechlich","20 Prozent weniger Huellenpunkte.",-2,0,0,-20,0,0},
        {6,"Traege","20 Prozent langsamere Bewegung.",-2,0,0,0,0,-20},
        {7,"Navigatoren","20 Prozent schnellere Bewegung.",3,0,0,0,0,20},
        {8,"Sparsam","10 Prozent mehr Wirtschaftsertrag.",2,10,0,0,0,0}
    }; return Values;
}
const std::vector<FPaxCampaignRace>& FPaxCampaignCatalog::Races()
{
    static const std::vector<FPaxCampaignRace> Values = {{0,"Concordia",{1,2}}, {1,"Korrath",{3,4}}}; return Values;
}
const std::vector<FPaxCampaignRace>& FPaxCampaignCatalog::ExpandedRaces()
{
    static const std::vector<FPaxCampaignRace> Values=[]
    {
        std::vector<FPaxCampaignRace> Profiles;
        for(const char* Key:{"terran","organisch","kristallin"})
            if(const auto* Source=FPaxResearchCatalog::RaceByKey(Key))
                Profiles.push_back({2+static_cast<int32_t>(Profiles.size()),Source->Name,{}});
        return Profiles;
    }();
    return Values;
}
const FPaxCampaignRace* FPaxCampaignCatalog::RacePreset(int32_t Id)
{
    for(const auto& Race:Races())if(Race.PresetId==Id)return &Race;
    for(const auto& Race:ExpandedRaces())if(Race.PresetId==Id)return &Race;
    return nullptr;
}

namespace {
int64_t RawStat(const std::vector<FPaxResearchStatValue>& Stats,const char* Key,int64_t Default=0)
{ const auto* D=FPaxResearchCatalog::StatByKey(Key);if(!D)return Default;for(const auto& V:Stats)if(V.StatId==D->Id)return V.Value;return Default; }
int32_t ModulePrice(const FPaxResearchModuleDefinition* M,int32_t Tier)
{
 if(!M)return 0;const auto& Policy=FPaxResearchCatalog::ModulePolicy();
 const double Growth=Policy.CostGrowthPermille/1000.0;
 return static_cast<int32_t>(std::clamp<double>(std::round(M->Cost*std::pow(Growth,std::max(0,Tier-1))/5.0)*5.0,0,100000000));
}
std::vector<FPaxResearchStatValue> LineStats(const FPaxResearchTechDefinition& Tech)
{
 std::map<int32_t,std::pair<int32_t,int64_t>> Chosen;
 for(const auto& T:FPaxResearchCatalog::Technologies())if(T.LineId==Tech.LineId&&T.Tier<=Tech.Tier)
  for(const auto& S:T.Stats) {
   auto& C=Chosen[S.StatId];const auto* D=FPaxResearchCatalog::Stat(S.StatId);
   if(D&&D->Kind==EPaxResearchStatKind::Flag){C.second=std::max(C.second,S.Value);C.first=std::max(C.first,T.Tier);}
   else if(T.Tier>=C.first)C={T.Tier,S.Value};
  }
 std::vector<FPaxResearchStatValue> Out;for(const auto& C:Chosen)Out.push_back({C.first,C.second.second});return Out;
}
void SetStat(std::vector<FPaxResearchStatValue>& Stats,const char* Key,int64_t Value)
{
 const auto* Definition=FPaxResearchCatalog::StatByKey(Key);if(!Definition)return;
 for(auto& Entry:Stats)if(Entry.StatId==Definition->Id){Entry.Value=Value;return;}
 Stats.push_back({Definition->Id,Value});
}

}
const std::vector<FPaxCampaignTechDefinition>& FPaxCampaignCatalog::Technologies()
{
 static const auto Values=[] {auto V=LegacyTechnologies();for(const auto& T:FPaxResearchCatalog::Technologies())V.push_back({T.Id,T.Name,T.Description,T.CostFP,T.Prerequisites});return V;}();return Values;
}
const std::vector<FPaxCampaignBuildingDefinition>& FPaxCampaignCatalog::Buildings()
{
 static const auto Values=[] {auto V=LegacyBuildings();for(const auto& T:FPaxResearchCatalog::Buildings()) {
 FPaxCampaignBuildingDefinition D{T.Id,T.Name,T.Description,T.RequiredTechId,{T.Cost/4,T.Cost,0,0},std::max(24,T.Cost*2),{}};
 D.Key=T.Key;D.Scope=T.Scope;D.Upkeep=T.Upkeep;D.MaxLevel=1;D.RaceKey=T.RaceKey;
 if(D.RaceKey.empty())if(const auto* Required=FPaxResearchCatalog::Tech(T.RequiredTechId))D.RaceKey=Required->RaceKey;
 V.push_back(D);}return V;}();return Values;
}
const std::vector<FPaxCampaignHullDefinition>& FPaxCampaignCatalog::Hulls(int32_t CombatBalanceVersion)
{
 static const auto Original=[] {auto V=LegacyHulls();for(const auto& T:FPaxResearchCatalog::Hulls()) {
 std::vector<FPaxResearchStatValue> Template;
 for(const auto& Tech:FPaxResearchCatalog::Technologies())if(Tech.Tier==T.Tier)if(const auto* Line=Find(FPaxResearchCatalog::Lines(),Tech.LineId))if(Line->Key=="huelle"){Template=Tech.Stats;break;}
 // Every canonical hull has explicit slots; zero is a valid override, not a missing value.
 const int Slots=T.ModuleSlots;
 const int HP=static_cast<int>(RawStat(Template,"huelle",100));
 FPaxCampaignHullDefinition D{T.Id,T.Name,T.Description,T.RequiredTechId,Slots,HP,std::max(8,80/std::max(1,T.Speed)),{T.Cost/4,T.Cost,0,0},std::max(24,T.Cost)};
 D.Key=T.Key;D.Role=T.Role;D.Tier=T.Tier;D.RaceKey=T.RaceKey;D.Mass=T.Mass;
 V.push_back(D);}return V;}();
 if(CombatBalanceVersion!=1)return Original;
 static const auto Balanced=[]
 {
     auto Values=Original;
     for(auto& D:Values)if(const auto* Balance=FPaxCombatBalance::Hull(D.Key))
     {
         D.Hull=Balance->Hull;D.Shield=Balance->Shield;D.Armour=Balance->Armour;
         D.EvasionPercent=Balance->EvasionPercent;D.BattleSpeed=Balance->BattleSpeed;D.Initiative=Balance->Initiative;
         // The current small bomber must carry its researched two-slot bomb bay.
         // Preserve the captured catalogue and legacy-rule hull capacities.
         if(D.Key=="sh_bomber")D.ModuleSlots=std::max(2,D.ModuleSlots);
     }
     return Values;
 }();
 return Balanced;
}
const std::vector<FPaxCampaignCoreDefinition>& FPaxCampaignCatalog::Cores()
{
 static const auto Values=[] {auto V=LegacyCores();for(const auto& T:FPaxResearchCatalog::Technologies()) {
 const auto* L=FPaxResearchCatalog::Lines().empty()?nullptr:Find(FPaxResearchCatalog::Lines(),T.LineId);
 if(!L || L->Key!="reaktoren")continue;
 const auto* Raw=FPaxResearchCatalog::ModuleByKey("mod_reaktor");const int Price=ModulePrice(Raw,T.Tier);
 FPaxCampaignCoreDefinition D{10000+T.Id,T.Name,T.Description,T.Id,static_cast<int32_t>(RawStat(T.Stats,"energie",1)*20),{Price/4,Price,0,0}};
 D.Key=T.Key;D.Mass=Raw?Raw->Mass:0;V.push_back(D);}return V;}();return Values;
}
const std::vector<FPaxCampaignModuleDefinition>& FPaxCampaignCatalog::Modules(int32_t CombatBalanceVersion)
{
 static const auto Original=[] {auto V=LegacyModules();for(const auto& T:FPaxResearchCatalog::Technologies()) {
 const auto* L=Find(FPaxResearchCatalog::Lines(),T.LineId);if(!L)continue;
 EPaxCampaignModuleKind Kind;std::string Family=L->Key;int Damage=0,Range=0,Salvos=1;const auto Effective=LineStats(T);
 if(L->CategoryId==0)continue;
 const auto* C=Find(FPaxResearchCatalog::Categories(),T.CategoryId);if(!C)continue;
 if(C->Key=="waffen") {
 Kind=EPaxCampaignModuleKind::Weapon;Family=L->Key;
 std::string DamageKey=L->Key+"Schaden",RangeKey=L->Key+"Reichweite";
 if(L->Key=="bombardement")DamageKey="planetenschaden";
 Damage=static_cast<int>(RawStat(Effective,DamageKey.c_str(),0));
 // Fighter tiers may introduce bomber damage instead of repeating the earlier fighter value.
 if(L->Key=="jaeger") {
  const bool Bomber=RawStat(T.Stats,"bomberSchaden",0)>0;Family=Bomber?"bomber":"jaeger";
  Damage=static_cast<int>(RawStat(Effective,Bomber?"bomberSchaden":"jaegerSchaden",0));
 }
 if(Damage<=0 && L->Key!="bombardement")continue;
 Range=static_cast<int>(RawStat(Effective,RangeKey.c_str(),2))*2500;
 if(Range>=99*2500)Range=100000;Salvos=static_cast<int>(RawStat(Effective,"torpedoSalven",1));
 }
 else if(L->Key=="deflektor")Kind=EPaxCampaignModuleKind::Shield;
 else if(L->Key=="panzerung")Kind=EPaxCampaignModuleKind::Armour;
 else if(L->Key=="unterlicht" || L->Key=="ueberlicht" || L->Key=="manoever")Kind=EPaxCampaignModuleKind::Engine;
 else if(L->Key=="kommunikation")Kind=EPaxCampaignModuleKind::Command;
 else if(L->Key=="sensoren" || L->Key=="feuerleitung" || L->Key=="ecm" || L->Key=="tarnung" || L->Key=="punktverteidigung" || L->Key=="militaer" || L->Key=="module" || L->Key=="logistik")Kind=EPaxCampaignModuleKind::Sensor;
 else continue;
 std::string RawKey=Kind==EPaxCampaignModuleKind::Weapon ? "mod_"+Family:
  (Kind==EPaxCampaignModuleKind::Shield?"mod_deflektor":Kind==EPaxCampaignModuleKind::Armour?"mod_panzerung":
   Kind==EPaxCampaignModuleKind::Engine?"mod_antrieb":L->Key=="sensoren"?"mod_sensor":"mod_spezial");
 const auto* Raw=FPaxResearchCatalog::ModuleByKey(RawKey);if(!Raw)Raw=FPaxResearchCatalog::ModuleByKey("mod_spezial");const int Price=ModulePrice(Raw,T.Tier);
 FPaxCampaignModuleDefinition D{20000+T.Id,T.Name,T.Description,Kind,T.Id,Kind==EPaxCampaignModuleKind::Weapon?2:1,Damage,Range,8,{Price/4,Price,0,0}};
 D.Key=T.Key;D.Family=Family;D.Salvos=std::clamp(Salvos,1,16);D.Stats=Effective;
 D.Slots=Raw?Raw->Slots:1;D.Mass=Raw?Raw->Mass:1;V.push_back(D);
 }
 // The mobile yard is a support outfit, retaining the building's exact source unlock.
 if(const auto* FieldYard=FPaxResearchCatalog::StatByKey("feldwerft"))for(const auto& B:FPaxResearchCatalog::Buildings())
     for(const auto& Value:B.Stats)if(Value.StatId==FieldYard->Id&&Value.Value>0) {
         const auto* Raw=FPaxResearchCatalog::ModuleByKey("mod_spezial");const int Price=ModulePrice(Raw,B.Tier);
         FPaxCampaignModuleDefinition D{20000+B.Id,B.Name,B.Description,EPaxCampaignModuleKind::Sensor,B.RequiredTechId,1,0,0,8,{Price/4,Price,0,0}};
         D.Key=B.Key;D.Family="feldwerft";D.Stats={Value};D.Slots=Raw?Raw->Slots:1;D.Mass=Raw?Raw->Mass:1;V.push_back(D);
     }
 return V;}();
 if(CombatBalanceVersion!=1)return Original;
 static const auto Balanced=[]
 {
     auto Values=Original;
     for(auto& D:Values)if(const auto* Balance=FPaxCombatBalance::Module(D.Key))
     {
         if(D.Kind==EPaxCampaignModuleKind::Weapon && Balance->Damage>0)
         {
             // The current campaign profile gives players time to issue orders
             // between volleys. Apply the same displayed and simulated value to
             // all ship weapons; planetary bombardment keeps its own pacing.
             // Kinetic weapons lack the laser accuracy bonus; compensating for
             // armour rounding keeps the longer exchange fair to Terran ships.
             const int32_t DamagePercent=D.Family=="kinetik"?49:D.Family=="plasma"?46:45;
             D.Damage=D.Family=="bombardement" ? Balance->Damage : std::max(1,(Balance->Damage*DamagePercent+50)/100);
             // Longer exchanges create more stacking burn applications and more
             // burn rounds. Reduce that secondary effect separately so plasma
             // does not gain a compounding advantage over other weapon families.
             if(D.Family=="plasma")
             {
                 const int64_t Burn=RawStat(D.Stats,"plasmaNachschaden",0);
                 if(Burn>0)SetStat(D.Stats,"plasmaNachschaden",std::max<int64_t>(1,(Burn*18+50)/100));
             }
             D.Range=Balance->Range;D.CooldownTicks=Balance->CooldownTicks;D.Salvos=Balance->Salvos;
         }
         if(Balance->ShieldStrength>=0)SetStat(D.Stats,"schildStaerke",Balance->ShieldStrength);
         if(Balance->ArmourStrength>=0)SetStat(D.Stats,"panzerung",Balance->ArmourStrength);
     }
     return Values;
 }();
 return Balanced;
}

#define LOOKUP(Name,Type,List) const Type* FPaxCampaignCatalog::Name(int32_t Id) { return Find(List(),Id); }
LOOKUP(Tech,FPaxCampaignTechDefinition,Technologies)
LOOKUP(Building,FPaxCampaignBuildingDefinition,Buildings)
LOOKUP(Core,FPaxCampaignCoreDefinition,Cores)
LOOKUP(Trait,FPaxCampaignTraitDefinition,Traits)
#undef LOOKUP

const FPaxCampaignHullDefinition* FPaxCampaignCatalog::Hull(int32_t Id, int32_t CombatBalanceVersion)
{ return Find(Hulls(CombatBalanceVersion),Id); }
const FPaxCampaignModuleDefinition* FPaxCampaignCatalog::Module(int32_t Id, int32_t CombatBalanceVersion)
{ return Find(Modules(CombatBalanceVersion),Id); }
FPaxCampaignResult FPaxCampaignCatalog::ValidateRace(const FPaxCampaignRace& Race)
{
    if (RacePreset(Race.PresetId)) return {};
    if (Race.PresetId!=-1 || Race.Name.empty() || Race.Name.size()>64 || Race.Name.find_first_not_of(" \t\r\n")==std::string::npos
        || std::any_of(Race.Name.begin(),Race.Name.end(),[](unsigned char C){return C<32 || C==127;}))
        return Fail(EPaxCampaignError::InvalidSetup,"Spezies braucht einen Namen mit 1 bis 64 Bytes.");
    if (Race.TraitIds.size()>6) return Fail(EPaxCampaignError::InvalidSetup,"Zu viele Speziesmerkmale.");
    int32_t Points=0; std::set<int32_t> Seen;
    for (int32_t Id : Race.TraitIds)
    {
        const auto* Value=Trait(Id);
        if (!Value || !Seen.insert(Id).second) return Fail(EPaxCampaignError::InvalidSetup,"Unbekanntes oder doppeltes Merkmal.");
        Points+=Value->Points;
    }
    if (Points>CustomTraitBudget) return Fail(EPaxCampaignError::InvalidSetup,"Das Merkmalsbudget ist ueberschritten.");
    return {};
}
