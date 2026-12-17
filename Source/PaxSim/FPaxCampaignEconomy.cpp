#include "FPaxCampaignInternal.h"
#include <set>
#include <map>
using namespace PaxCampaignInternal;

namespace
{
int32_t KeyTech(const char* Key){const auto* T=FPaxResearchCatalog::TechByKey(Key);return T?T->Id:0;}
int32_t KeyBuilding(const char* Key){const auto* B=FPaxResearchCatalog::BuildingByKey(Key);return B?B->Id:0;}
int32_t KeyHull(const char* Key){const auto* H=FPaxResearchCatalog::HullByKey(Key);return H?H->Id:0;}
void GrantClosure(FPaxCampaignEmpire& E,int32_t TechId)
{if(!TechId||Contains(E.CompletedTechIds,TechId))return;const auto* T=FPaxResearchCatalog::Tech(TechId);if(!T)return;for(int Id:T->Prerequisites)GrantClosure(E,Id);E.CompletedTechIds.push_back(TechId);}
void Deposit(int32_t& Stock,int64_t& Remainder,int64_t HundredthsPerMinute,int32_t Capacity=MaxStock)
{
    Remainder+=HundredthsPerMinute;
    // 10 Hz: 600 ticks per simulated minute, so 60000 = 1/100 credit per tick.
    const int64_t Whole=Remainder/60000;Remainder%=60000;
    const int64_t Next=static_cast<int64_t>(Stock)+Whole;
    const int32_t Limit=std::max(Stock,Capacity); // Destroyed warehouses stop new storage without deleting existing stock.
    Stock=static_cast<int32_t>(std::clamp<int64_t>(Next,0,Limit));
    if(Next<0 || Next>Limit)Remainder=0;
}
}
void FPaxCampaign::InitializeExpandedGame()
{
    State.CatalogHash=FPaxResearchCatalog::CatalogHash();
    for(auto& E:State.Empires)
    {
        E.VisualStyle=E.Id==State.PlayerEmpireId?State.Setup.VisualStyle:(State.Setup.VisualStyle+1)%3;
        E.Stock={500,800,300,0};
        for(const char* Key:{"energie_reaktor_1","antrieb_unterlicht_1","kon_huelle_1","kon_panzerung_1",
            "bio_bevoelkerung_1","soz_verwaltung_1","ind_logistik_1"})GrantClosure(E,KeyTech(Key));
        for(auto& P:State.Planets)if(P.OwnerEmpireId==E.Id)
            P.Buildings={{KeyBuilding("pb_kraft_1"),1},{KeyBuilding("pb_labor_1"),1}};
    }
    for(auto& D:State.Designs)
    {
        auto* E=Find(State.Empires,D.OwnerEmpireId);const int Style=E->VisualStyle;
        const char* CombatKeys[]={"sh_korvette","sh_org_kokon","sh_kri_prisma"};
        const char* ColonyKeys[]={"sh_kolonie","sh_org_samenkapsel","sh_kri_garten"};
        const char* WeaponKeys[]={"waf_kinetik_1","waf_plasma_1","waf_laser_1"};
        const auto* Hull=FPaxResearchCatalog::HullByKey(D.HullId==2?CombatKeys[Style]:ColonyKeys[Style]);
        GrantClosure(*E,Hull->RequiredTechId);GrantClosure(*E,KeyTech(WeaponKeys[Style]));
        const bool Combat=D.HullId==2;D.HullId=Hull->Id;D.CoreId=10000+KeyTech("energie_reaktor_1");D.ModuleIds.clear();
        // All three canonical starters carry a weapon and the common armour
        // package. Terran kinetic is heavier, so its corvette hull has one extra
        // mass point; without it the starter overloads and enters the campaign
        // without the defensive module every other race receives.
        if(Combat){D.ModuleIds={20000+KeyTech(WeaponKeys[Style]),20000+KeyTech("kon_panzerung_1")};}
    }
    InvalidateDerivedStats();
    for(auto& S:State.Ships){const auto* D=FindDesign(S.DesignId,S.DesignRevision);S.Hull=S.MaxHull=GetDesignHull(*D);S.Shield=S.MaxShield=GetDesignShield(*D);}
    State.Relations={{0,1,EPaxCampaignRelation::War}};
}
bool FPaxCampaign::HasShipyard(int32_t EmpireId,int32_t PlanetId) const
{
    const auto* P=FindPlanet(PlanetId);if(!P||P->OwnerEmpireId!=EmpireId||P->bDestroyed)return false;
    if(Level(*P,5)>0)return true;
    for(const auto& B:P->Buildings)if(const auto* Def=FPaxResearchCatalog::Building(B.TypeId))
        if(Def->Key.find("werft")!=std::string::npos || Def->Key=="sb_mobilwerft")return true;
    if(GetEffectiveStat(EmpireId,"feldwerft",PlanetId)>0)return true;
    const auto* FieldYard=FPaxResearchCatalog::StatByKey("feldwerft");
    for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==EmpireId&&Ship.Hull>0&&!Ship.TransitTicks&&!Ship.BattleId&&Ship.SystemId==P->SystemId)
    {
        const auto* Design=FindDesign(Ship.DesignId,Ship.DesignRevision);const auto* Hull=Design?FPaxCampaignCatalog::Hull(Design->HullId):nullptr;
        if(!Hull||Hull->Role!="Support")continue;
        for(int Id:Design->ModuleIds)if(const auto* M=FPaxCampaignCatalog::Module(Id))for(const auto& V:M->Stats)if(FieldYard&&V.StatId==FieldYard->Id&&V.Value>0)return true;
    }
    return false;
}
FPaxCampaignStock FPaxCampaign::GetBuildingCost(int32_t EmpireId,int32_t PlanetId,int32_t BuildingId) const
{
    const auto* D=FPaxCampaignCatalog::Building(BuildingId);const auto* P=FindPlanet(PlanetId);if(!D||!P)return {};
    auto Cost=ScaleCost(D->Cost,Level(*P,BuildingId)+1);
    if(State.Setup.bExpandedCatalog && BuildingId>=2000)
    {
        const int64_t Percent=100-std::clamp<int64_t>(GetEffectiveStat(EmpireId,"baukostenReduktion",PlanetId),0,95);
        Cost.Energy=static_cast<int32_t>((Cost.Energy*Percent+99)/100);
        Cost.Alloys=static_cast<int32_t>((Cost.Alloys*Percent+99)/100);
        Cost.Influence=static_cast<int32_t>((Cost.Influence*Percent+99)/100);
    }
    if(State.Setup.bExpandedCatalog && BuildingId>=2000) {
        if(GetEffectiveStat(EmpireId,"habitatfrei",PlanetId)>0 && (D->Key.find("pb_wohn_")==0||D->Key.find("ob_hab_")==0))Cost.Energy=Cost.Alloys=Cost.Influence=0;
        if(D->Scope!=EPaxResearchBuildingScope::Planet) {
            const int64_t Freight=100-std::clamp<int64_t>(GetEffectiveStat(EmpireId,"frachtkostenReduktion",PlanetId),0,100);
            Cost.Energy=static_cast<int32_t>((Cost.Energy*Freight+99)/100);
            if(GetEffectiveStat(EmpireId,"orbitalaufzug",PlanetId)>0)Cost.Energy=(Cost.Energy+1)/2;
            if(GetEffectiveStat(EmpireId,"materietransmitter",PlanetId)>0)Cost.Energy=0;
        }
    }
    return Cost;
}
void FPaxCampaign::AdvanceExpandedEconomy()
{
    for(auto& E:State.Empires)
    {
        int64_t Energy=0,Alloys=0,Credits=0;std::set<std::pair<int32_t,int32_t>> CountedSystem;
        for(auto& P:State.Planets)if(P.OwnerEmpireId==E.Id && !P.bDestroyed)
        {
            const auto Stat=[&](const char* K){return GetEffectiveStat(E.Id,K,P.Id);};
            const int64_t Economy=std::max<int64_t>(0,100+Modifier(E.Race,&FPaxCampaignTraitDefinition::EconomyPercent));
            int64_t Maintenance=0;
            for(const auto& B:P.Buildings)if(const auto* D=FPaxResearchCatalog::Building(B.TypeId))
            {
                if(D->Scope==EPaxResearchBuildingScope::System && !CountedSystem.insert({P.SystemId,B.TypeId}).second)continue;
                Maintenance+=static_cast<int64_t>(D->Upkeep)*B.Level;
            }
            Maintenance=Maintenance*(100-std::clamp<int64_t>(Stat("unterhaltReduktion"),0,100))/100;
            if(Stat("autark"))Maintenance/=2;
            const int64_t ClimateScale=Stat("klimaUnabhaengig")||Stat("biosphaere")?100:std::min(100,(P.TypeId==1?100:P.TypeId==0?75:40)+P.Climate*20);
            const int64_t Food=std::max<int64_t>(0,(5+Stat("nahrung"))*(100+Stat("nahrungBonus"))*ClimateScale/10000);
            const int64_t Water=std::max<int64_t>(0,5+Stat("wasser"));
            if(State.Tick%600==0)
            {
                const int64_t Need=Stat("grundgueterFrei")||Stat("biosphaere")?0:std::max(1,P.Population);
                P.FoodStore=static_cast<int32_t>(std::clamp<int64_t>(P.FoodStore+Food-Need,0,1000000));
                P.WaterStore=static_cast<int32_t>(std::clamp<int64_t>(P.WaterStore+Water-Need,0,1000000));
                const int64_t WorkerDemand=std::max<int64_t>(1,100-Stat("arbeiterReduktion"));
                const bool Clean=Stat("umweltneutral") || Stat("abraumfrei");
                P.Ecology=std::clamp(P.Ecology+(Clean?-2:static_cast<int32_t>(Stat("erz")/100)),0,100);
                P.Unrest=static_cast<int32_t>(std::clamp<int64_t>(P.Ecology/4+(P.FoodStore==0?25:0)+(P.WaterStore==0?25:0)
                    +std::max<int64_t>(0,WorkerDemand-100)/5+Stat("unruhe")-Stat("moral")/2,0,100));
                if(P.Occupation>0)P.Occupation=std::max(0,P.Occupation-(Stat("integration")?20:1));
            }
            const int64_t Morale=std::clamp<int64_t>(100-P.Unrest+Stat("moral"),0,200);
            const int64_t Corruption=std::max<int64_t>(0,10*(100+Stat("korruption"))/100);
            Energy+=(8+Stat("energie"))*Economy;
            int64_t Ore=(5+Stat("erz")+(Stat("asteroidenZugang")?20:0))*(100+Stat("bergbau")+Stat("veredelung"))/100;
            if(Stat("tiefenlager"))Ore=Ore*150/100;
            if(!Stat("unerschoepflich")) {
                Ore=std::min<int64_t>(Ore,P.OreReserve);
                if(State.Tick%600==0)P.OreReserve=std::max(0,P.OreReserve-static_cast<int32_t>(Ore));
            }
            const int64_t WorkerDemand=std::max<int64_t>(1,100-Stat("arbeiterReduktion"));
            const int64_t Staffing=std::min<int64_t>(100,P.Population*2000/WorkerDemand);
            Alloys+=(Ore+Stat("produktion")/2)*Economy*Morale*Staffing/10000;
            const int64_t Administration=std::max<int64_t>(1,1+GetEffectiveStat(E.Id,"verwaltung"));
            const int64_t Colonies=std::count_if(State.Planets.begin(),State.Planets.end(),[&](const auto& Other){return Other.OwnerEmpireId==E.Id&&!Other.bDestroyed;});
            const int64_t Overhead=std::min<int64_t>(75,std::max<int64_t>(0,Colonies-Administration)*10);
            Credits+=(5+P.Population/2+Stat("credits")+Stat("handelsrouten")*5)*(100+Stat("handel")+Stat("steuern")+Stat("einnahmen"))*std::max<int64_t>(0,100-Corruption-Overhead)/100-Maintenance*100;
            Credits-=std::max<int64_t>(0,Stat("forschungsetat"))*10;
            const int64_t Capacity=Stat("wohnraumUnabhaengig")?1000000:std::max<int64_t>(5,5+Stat("wohnraum"));
            if(P.Population<Capacity && P.FoodStore>0 && P.WaterStore>0)
            {
                P.GrowthWork+=std::max<int64_t>(0,100+Stat("wachstum"));
                if(P.GrowthWork>=600000){const int64_t Grown=P.GrowthWork/600000;P.GrowthWork%=600000;P.Population=static_cast<int32_t>(std::min<int64_t>(Capacity,P.Population+Grown));}
            }
            // Losses are deterministic and bounded; medicine and biospheres remove them.
            const int64_t DiseaseRisk=std::clamp<int64_t>(100+Stat("seuchenrisikoReduktion"),0,100);
            const int64_t Vulnerability=100-std::clamp<int64_t>(Stat("bevoelkerungsverlusteReduktion"),0,100);
            const uint64_t LossPeriod=DiseaseRisk&&Vulnerability?static_cast<uint64_t>(6000*10000/(DiseaseRisk*Vulnerability)):1000000000000ull;
            if(State.Tick%LossPeriod==0 && P.Population>1 && (P.FoodStore==0 || P.WaterStore==0)
                && !Stat("seuchenfrei") && DiseaseRisk>0)--P.Population;
            // Aging is deliberately much slower than short-term starvation; immortality removes only this loss.
            if(State.Tick%360000==0 && P.Population>1 && !Stat("unsterblich"))--P.Population;
        }
        for(const auto& S:State.Ships)if(S.OwnerEmpireId==E.Id&&S.Hull>0)if(const auto* D=FindDesign(S.DesignId,S.DesignRevision))Credits-=GetDesignUpkeepPerMinute(*D);
        const int Capacity=GetStockCapacity(E.Id);
        Deposit(E.Stock.Energy,E.EnergyWork,Energy,Capacity);Deposit(E.Stock.Alloys,E.AlloyWork,Alloys,Capacity);Deposit(E.Stock.Influence,E.InfluenceWork,Credits);
    }
    if(State.Tick%10==0)for(auto& S:State.Ships)if(S.Hull>0&&!S.TransitTicks&&!S.BattleId&&IsShipSupplied(S.Id))
    {
        if(State.Setup.FreeTravelVersion==0)
        {
            int PlanetId=-1;for(const auto& P:State.Planets)if(P.OwnerEmpireId==S.OwnerEmpireId&&P.SystemId==S.SystemId&&!P.bDestroyed){PlanetId=P.Id;break;}
            S.MaxFuel=100+GetCargoCapacity(S.Id)/2;S.Fuel=std::min(S.Fuel,S.MaxFuel);
            const int64_t Rate=10+GetEffectiveStat(S.OwnerEmpireId,"treibstoff",PlanetId);
            S.SupplyFuelWork+=Rate*400;const int Fuel=static_cast<int>(S.SupplyFuelWork/24000);S.SupplyFuelWork%=24000;
            S.Fuel=std::min(S.MaxFuel,S.Fuel+Fuel);
        }
        S.SupplyAmmoWork+=4000;const int Ammo=static_cast<int>(S.SupplyAmmoWork/24000);S.SupplyAmmoWork%=24000;S.Ammo=std::min(100,S.Ammo+Ammo);
    }
}
void FPaxCampaign::AdvanceExpandedAI()
{
    const bool UseBorderStrategy=State.Setup.FreeTravelVersion==1 || State.Setup.FrontierSectorVersion==1;
    for(auto& E:State.Empires)if(E.bAI)
    {
        if(!E.ResearchTechId) {
            const FPaxResearchTechDefinition* Choice=nullptr;
            for(const auto& T:FPaxResearchCatalog::Technologies())if(CanResearch(E.Id,T.Id)&&(!Choice||T.CostFP<Choice->CostFP))Choice=&T;
            if(Choice)DoResearch(E.Id,Choice->Id);
        }
        int32_t Home=0;int64_t BestInfrastructure=-1;
        for(const auto& P:State.Planets)if(P.OwnerEmpireId==E.Id&&!P.bDestroyed) {
            const int64_t Infrastructure=GetEffectiveStat(E.Id,"forschung",P.Id)*100+GetEffectiveStat(E.Id,"maxSlots",P.Id);
            if(Infrastructure>BestInfrastructure){Home=P.Id;BestInfrastructure=Infrastructure;}
        }
        if(!Home)continue;
        if(UseBorderStrategy) { AdvanceAiBorderStrategy(E.Id); }
        for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==E.Id&&Ship.Hull>0&&!Ship.TransitTicks&&!Ship.BattleId)
        {
            const auto* D=FindDesign(Ship.DesignId,Ship.DesignRevision);const auto* H=FPaxCampaignCatalog::Hull(D->HullId);
            const bool bColonyHull=D->HullId==1||H->Key=="sh_kolonie"||H->Key=="sh_org_samenkapsel"||H->Key=="sh_kri_garten";
            if(!bColonyHull)continue;
            bool Colonized=false;
            for(const auto& P:State.Planets)if(CanColonize(E.Id,P.Id,Ship.Id)){DoColonize(E.Id,P.Id,Ship.Id);Colonized=true;break;}
            if(!Colonized)for(const auto& P:State.Planets)if(P.OwnerEmpireId<0&&!P.bDestroyed&&GetColonyClassRequirement(P.Id)<=GetEffectiveStat(E.Id,"kolonieKlasse",-1)
                && P.SystemId!=Ship.SystemId && CanMove(E.Id,Ship.Id,P.SystemId)){DoNavigate(E.Id,Ship.Id,0,0,P.Id,P.SystemId);if(UseBorderStrategy) { AiEscortColonyMove(E.Id,Ship.SystemId,P.SystemId); }break;}
        }
        if(!HasShipyard(E.Id,Home)){const int Id=KeyBuilding("pb_werft_1");if(CanBuilding(E.Id,Home,Id))DoBuilding(E.Id,Home,Id);continue;}
        if(State.Tick%600==0)
        {
            for(const auto& B:FPaxResearchCatalog::Buildings())if((B.Key.find("labor")!=std::string::npos||B.Key.find("mine")!=std::string::npos||B.Key.find("kraft")!=std::string::npos)
                &&CanBuilding(E.Id,Home,B.Id)){DoBuilding(E.Id,Home,B.Id);break;}
        }
        bool NeedsColonyHull=UseBorderStrategy;
        if(NeedsColonyHull)for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==E.Id&&Ship.Hull>0)
        {
            const auto* D=FindDesign(Ship.DesignId,Ship.DesignRevision);const auto* H=D?FPaxCampaignCatalog::Hull(D->HullId):nullptr;
            if(D&&(D->HullId==1||(H&&(H->Key=="sh_kolonie"||H->Key=="sh_org_samenkapsel"||H->Key=="sh_kri_garten")))){NeedsColonyHull=false;break;}
        }
        if(NeedsColonyHull)for(const auto& Job:State.Jobs)if(Job.OwnerEmpireId==E.Id&&Job.Kind==EPaxCampaignJobKind::Ship)
        {
            const auto* D=FindDesign(Job.DesignId,Job.DesignRevision);const auto* H=D?FPaxCampaignCatalog::Hull(D->HullId):nullptr;
            if(D&&(D->HullId==1||(H&&(H->Key=="sh_kolonie"||H->Key=="sh_org_samenkapsel"||H->Key=="sh_kri_garten")))){NeedsColonyHull=false;break;}
        }
        // While no ark exists, the frontier strategy collects the paid colony
        // job first; discretionary warship construction must not spend it away.
        if(!NeedsColonyHull) {
        const FPaxCampaignHullDefinition* Best=nullptr;const FPaxCampaignCoreDefinition* Core=nullptr;const FPaxCampaignModuleDefinition* Weapon=nullptr;
        for(const auto& H:FPaxCampaignCatalog::Hulls(State.Setup.CombatBalanceVersion))if(H.Id>=3000 && H.ModuleSlots>0 && H.Role!="Zivil" && (H.RaceKey.empty()||H.RaceKey==GetEmpireRaceKey(E.Id)) && HasTech(E.Id,H.RequiredTechId)
            && GetShipyardMaxHullSlots(E.Id,Home)>=H.ModuleSlots &&(!Best||H.Tier>Best->Tier))Best=&H;
        for(const auto& C:FPaxCampaignCatalog::Cores())if(C.Id>=10000&&HasTech(E.Id,C.RequiredTechId)&&(!Core||C.PowerOutput>Core->PowerOutput))Core=&C;
        for(const auto& M:FPaxCampaignCatalog::Modules(State.Setup.CombatBalanceVersion))if(M.Id>=20000&&M.Kind==EPaxCampaignModuleKind::Weapon&&M.Family!="bombardement"&&HasTech(E.Id,M.RequiredTechId)&&(!Weapon||M.Damage>Weapon->Damage))Weapon=&M;
        if(Best&&Core&&Weapon) {
        std::vector<int32_t> Modules;
        const int DesiredWeapons=std::max(1,Best->ModuleSlots/2/std::max(1,Weapon->Slots));
        for(int N=0;N<DesiredWeapons;++N){auto Test=Modules;Test.push_back(Weapon->Id);if(!CanDesign(E.Id,"KI-Flottenentwurf",Best->Id,Core->Id,Test))break;Modules=std::move(Test);}
        for(const auto Kind:{EPaxCampaignModuleKind::Shield,EPaxCampaignModuleKind::Armour,EPaxCampaignModuleKind::Engine,EPaxCampaignModuleKind::Sensor})
        {
            const FPaxCampaignModuleDefinition* Optional=nullptr;
            for(const auto& M:FPaxCampaignCatalog::Modules())if(M.Id>=20000&&M.Kind==Kind&&HasTech(E.Id,M.RequiredTechId)&&(!Optional||M.RequiredTechId>Optional->RequiredTechId))Optional=&M;
            if(Optional){auto Test=Modules;Test.push_back(Optional->Id);if(CanDesign(E.Id,"KI-Flottenentwurf",Best->Id,Core->Id,Test))Modules=std::move(Test);}
        }
        int32_t DesignId=0;for(const auto& D:State.Designs)if(D.OwnerEmpireId==E.Id&&!D.bCaptured&&D.HullId==Best->Id&&D.CoreId==Core->Id&&D.ModuleIds==Modules){DesignId=D.Id;break;}
        if(!DesignId && CanDesign(E.Id,"KI-Flottenentwurf",Best->Id,Core->Id,Modules)){const auto R=DoDesign(E.Id,"KI-Flottenentwurf",Best->Id,Core->Id,Modules);DesignId=R.EntityId;}
        if(DesignId) {
            bool Refitting=false;
            for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==E.Id&&Ship.Hull>0&&Ship.SystemId==FindPlanet(Home)->SystemId&&FindDesign(Ship.DesignId,Ship.DesignRevision)->HullId==Best->Id
                &&CanRefit(E.Id,Home,Ship.Id,DesignId)){DoRefit(E.Id,Home,Ship.Id,DesignId);Refitting=true;break;}
            if(!Refitting&&CanShip(E.Id,Home,DesignId))DoShip(E.Id,Home,DesignId);
        }
        if(!UseBorderStrategy) { AdvanceLegacyAiAttack(E.Id); }
        }
        }
    }
}
FPaxCampaignEconomyBreakdown FPaxCampaign::GetEconomyBreakdown(int32_t EmpireId) const
{
    FPaxCampaignEconomyBreakdown Result;
    const auto* E=FindEmpire(EmpireId); if(!E) return Result;
    if(!State.Setup.bExpandedCatalog)
    {
        for(const auto& P:State.Planets) if(P.OwnerEmpireId==EmpireId && !P.bDestroyed)
        {
            for(const auto& B:P.Buildings)
            {
                const auto* D=FPaxCampaignCatalog::Building(B.TypeId); if(!D) continue;
                Result.EnergyPerMinute += static_cast<int64_t>(D->Income.Energy)*B.Level;
                Result.AlloysPerMinute += static_cast<int64_t>(D->Income.Alloys)*B.Level;
                Result.CreditsIncomePerMinute += static_cast<int64_t>(D->Income.Influence)*B.Level;
                Result.ResearchFPPerMinute += static_cast<int64_t>(D->Income.Research)*B.Level;
            }
        }
        int64_t ShipUpkeep=0;
        for(const auto& S:State.Ships) if(S.OwnerEmpireId==EmpireId && S.Hull>0)
            if(const auto* D=FindDesign(S.DesignId,S.DesignRevision)) ShipUpkeep += GetDesignUpkeepPerMinute(*D);
        Result.CreditsShipUpkeepPerMinute = ShipUpkeep / 100;
        Result.CreditsNetPerMinute = Result.CreditsIncomePerMinute - Result.CreditsShipUpkeepPerMinute;
        if(Result.ResearchFPPerMinute==0) Result.ResearchFPPerMinute = 240;
        return Result;
    }
    const auto Stat=[&](const char* K,int32_t PlanetId=0){return GetEffectiveStat(EmpireId,K,PlanetId);};
    const int64_t Economy=std::max<int64_t>(0,100+Modifier(E->Race,&FPaxCampaignTraitDefinition::EconomyPercent));
    int64_t MaintenanceTotal=0;
    int64_t Colonies=0;
    for(const auto& P:State.Planets) if(P.OwnerEmpireId==EmpireId && !P.bDestroyed) ++Colonies;
    const int64_t Administration=std::max<int64_t>(1,1+Stat("verwaltung"));
    const int64_t OverheadBase=std::min<int64_t>(75,std::max<int64_t>(0,(Colonies-Administration)*10));
    int64_t Energy=0,Alloys=0,GrossCredits=0,ResearchBudget=0;
    for(const auto& P:State.Planets) if(P.OwnerEmpireId==EmpireId && !P.bDestroyed)
    {
        int64_t Maintenance=0;
        std::set<std::pair<int32_t,int32_t>> CountedSystem;
        for(const auto& B:P.Buildings) if(const auto* D=FPaxResearchCatalog::Building(B.TypeId))
        {
            if(D->Scope==EPaxResearchBuildingScope::System && !CountedSystem.insert({P.SystemId,B.TypeId}).second) continue;
            Maintenance += static_cast<int64_t>(D->Upkeep)*B.Level;
        }
        Maintenance=Maintenance*(100-std::clamp<int64_t>(Stat("unterhaltReduktion",P.Id),0,100))/100;
        if(Stat("autark",P.Id)) Maintenance/=2;
        MaintenanceTotal += Maintenance;
        const int64_t ClimateScale=Stat("klimaUnabhaengig",P.Id)||Stat("biosphaere",P.Id)?100:std::min<int64_t>(100,(P.TypeId==1?100:P.TypeId==0?75:40)+P.Climate*20);
        const int64_t Morale=std::clamp<int64_t>(100-P.Unrest+Stat("moral",P.Id),0,200);
        const int64_t WorkerDemand=std::max<int64_t>(1,100-Stat("arbeiterReduktion",P.Id));
        const int64_t Staffing=std::min<int64_t>(100,P.Population*2000/WorkerDemand);
        Energy += (8+Stat("energie",P.Id))*Economy;
        int64_t Ore=(5+Stat("erz",P.Id)+(Stat("asteroidenZugang",P.Id)?20:0))*(100+Stat("bergbau",P.Id)+Stat("veredelung",P.Id))/100;
        if(Stat("tiefenlager",P.Id)) Ore=Ore*150/100;
        Alloys += (Ore+Stat("produktion",P.Id)/2)*Economy*Morale*Staffing/10000;
        const int64_t Corruption=std::max<int64_t>(0,10*(100+Stat("korruption",P.Id))/100);
        const int64_t Overhead=OverheadBase;
        const int64_t PlanetCredits=(5+P.Population/2+Stat("credits",P.Id)+Stat("handelsrouten",P.Id)*5)
            *(100+Stat("handel",P.Id)+Stat("steuern",P.Id)+Stat("einnahmen",P.Id))*std::max<int64_t>(0,100-Corruption-Overhead)/100;
        GrossCredits += PlanetCredits;
        ResearchBudget += std::max<int64_t>(0,Stat("forschungsetat",P.Id))*10;
    }
    int64_t ShipUpkeep=0;
    for(const auto& S:State.Ships) if(S.OwnerEmpireId==EmpireId && S.Hull>0)
        if(const auto* D=FindDesign(S.DesignId,S.DesignRevision)) ShipUpkeep += GetDesignUpkeepPerMinute(*D);
    Result.EnergyPerMinute = Energy / 100;
    Result.AlloysPerMinute = Alloys / 100;
    Result.CreditsIncomePerMinute = GrossCredits / 100;
    Result.CreditsMaintenancePerMinute = MaintenanceTotal;
    Result.CreditsShipUpkeepPerMinute = ShipUpkeep / 100;
    Result.CreditsResearchPerMinute = ResearchBudget / 100;
    Result.CreditsNetPerMinute = (GrossCredits - MaintenanceTotal*100 - ResearchBudget - ShipUpkeep) / 100;
    Result.ResearchFPPerMinute = GetResearchRateFPPerMinute(EmpireId) / 100;
    return Result;
}
