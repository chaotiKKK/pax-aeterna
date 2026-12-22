#include "FPaxCampaignAbilities.h"
#include "FPaxCampaign.h"
#include "FPaxCampaignInternal.h"
#include "FPaxResearchCatalog.h"
#include <set>
using namespace PaxCampaignInternal;

const std::vector<FPaxCampaignAbilityDefinition>& FPaxCampaignAbilityCatalog::Definitions()
{
    static const std::vector<FPaxCampaignAbilityDefinition> Values={
        {8000,"analyse","Planet analysieren","Erkundet Zustand, Klima und Verteidigung des Planeten.","planetenanalyse",1,EPaxAbilityTarget::AnyPlanet,5,0,0,4},
        {8001,"terraform","Terraforming","Verbessert das Klima einer eigenen Welt um eine erforschte Stufe.","klima",1,EPaxAbilityTarget::OwnPlanet,60,40,10,240},
        {8002,"planetbau","Planet rekonstruieren","Formt einen zerstörten Planeten zu einer bewohnbaren Welt.","planetenkonstruktion",1,EPaxAbilityTarget::AnyPlanet,500,500,100,1200},
        {8003,"sabotage","Gebäude sabotieren","Beschädigt einen Bau auf einem fremden Planeten.","sabotage",1,EPaxAbilityTarget::EnemyPlanet,20,0,30,240},
        {8004,"diebstahl","Technologie stehlen","Stiehlt ein erreichbares Forschungsprojekt des Zielreichs.","technologiediebstahl",1,EPaxAbilityTarget::Empire,25,0,40,480},
        {8005,"flottensabotage","Schiff sabotieren","Deaktiviert ein gegnerisches Schiff vorübergehend.","flottensabotage",1,EPaxAbilityTarget::EnemyShip,30,0,50,320},
        {8006,"gedankenkontrolle","Schiff übernehmen","Übernimmt ein nicht gegen Kapern geschütztes gegnerisches Schiff.","gedankenkontrolle",1,EPaxAbilityTarget::EnemyShip,80,40,100,960},
        {8007,"bombardement","Planet bombardieren","Ein ausgerüstetes Bombardementschiff greift die planetare Verteidigung an.","planetenschaden",1,EPaxAbilityTarget::EnemyPlanet,10,5,0,16,true},
        {8008,"planetvernichtung","Planet zerstören","Eine ausgerüstete Superwaffe zerstört die Zielwelt.","planetZerstoerung",1,EPaxAbilityTarget::EnemyPlanet,300,100,50,480,true},
        {8009,"kontakt","Kontakt anbieten","Eröffnet diplomatische Beziehungen. Der Gegner stimmt ab Beziehungswert 20 zu, sonst lehnt er ab (-4).","diplomatieOptionen",1,EPaxAbilityTarget::Empire,0,0,5,0},
        {8010,"handelsvertrag","Handelsvertrag anbieten","Bietet einen Handelsvertrag an (setzt Kontakt voraus). Zustimmung ab Beziehungswert 35, sonst Ablehnung (-4).","diplomatieOptionen",3,EPaxAbilityTarget::Empire,0,0,15,0},
        {8011,"buendnis","Bündnis anbieten","Bietet ein Bündnis an (setzt Handelsvertrag voraus). Zustimmung ab Beziehungswert 55, sonst Ablehnung (-4).","buendnisflotten",1,EPaxAbilityTarget::Empire,0,0,30,0},
        {8012,"foederation","Föderation anbieten","Bietet eine Föderation an (setzt Bündnis voraus). Zustimmung ab Beziehungswert 75, sonst Ablehnung (-4).","technologieTeilen",1,EPaxAbilityTarget::Empire,0,0,50,0},
        {8013,"annehmen","Diplomatieangebot annehmen","Nimmt ein noch gültiges Angebot des Zielreichs an.","",0,EPaxAbilityTarget::Empire,0,0,0,0},
        {8014,"krieg","Krieg erklären","Beendet Verträge mit dem Zielreich und erlaubt offene Angriffe.","",0,EPaxAbilityTarget::Empire,0,0,0,0},
        {8015,"technologieteilung","Technologie teilen","Überträgt einem Föderationspartner ein erreichbares Projekt.","technologieTeilen",1,EPaxAbilityTarget::Empire,0,0,10,40},
        {8016,"rohstoffhandel","Rohstoffe handeln","Tauscht Einfluss gegen Legierungen bei einem Handelspartner.","rohstoffhandel",1,EPaxAbilityTarget::Empire,0,0,5,20},
        {8017,"feldreparatur","Feldreparatur","Repariert ein eigenes Schiff auch außerhalb einer Werft.","feldreparatur",1,EPaxAbilityTarget::OwnShip,20,15,0,80},
        {8018,"versorgung","Schiff versorgen","Ergänzt Treibstoff und Munition eines eigenen Schiffes.","systemversorgung",1,EPaxAbilityTarget::OwnShip,10,10,0,40},
        {8019,"invasion","Planet einnehmen","Landungstruppen übernehmen eine geschwächte feindliche Kolonie.","truppentransport",1,EPaxAbilityTarget::EnemyPlanet,30,20,10,120,true},
        {8020,"integration","Kolonie integrieren","Beseitigt Besatzungsunruhe auf einer eroberten eigenen Kolonie.","integration",1,EPaxAbilityTarget::OwnPlanet,10,0,20,80},
        {8021,"geschenk","Geschenk senden","Übermittelt 25 Einfluss als Geste und hebt den Beziehungswert um 12.","",1,EPaxAbilityTarget::Empire,0,0,25,240}
    };
    return Values;
}
const FPaxCampaignAbilityDefinition* FPaxCampaignAbilityCatalog::Find(int32_t Id)
{
    const auto& Values=Definitions();
    for(const auto& Value:Values) if(Value.Id==Id) return &Value;
    return nullptr;
}
namespace
{
int64_t InstalledStat(const FPaxCampaignDesign& Design,const std::string& Key)
{
    const auto* Stat=FPaxResearchCatalog::StatByKey(Key); if(!Stat) return 0;
    int64_t Value=0;
    for(int32_t Id:Design.ModuleIds) if(const auto* Module=FPaxCampaignCatalog::Module(Id))
        for(const auto& Entry:Module->Stats) if(Entry.StatId==Stat->Id) Value+=Entry.Value;
    return Value;
}
FPaxCampaignStock AbilityCost(const FPaxCampaignAbilityDefinition& D) { return {D.EnergyCost,D.AlloyCost,D.InfluenceCost,0}; }
bool HasPlanetAssaultOrder(const FPaxCampaignShip& Ship,int32_t PlanetId)
{
    return PlanetId>0 && Ship.NavigationPlanetId==PlanetId && (Ship.bSiegeOrder || Ship.PlanetLandingCompleteTick!=0);
}
bool DiplomaticOffer(int32_t Id) { return Id>=8009 && Id<=8012; }
EPaxCampaignRelation OfferedLevel(int32_t Id)
{
    return Id==8009 ? EPaxCampaignRelation::Contact:Id==8010 ? EPaxCampaignRelation::Trade:
        Id==8011 ? EPaxCampaignRelation::Alliance:EPaxCampaignRelation::Federation;
}
EPaxCampaignDiplomacyReason OfferReason(EPaxCampaignRelation Level,bool bAccepted)
{
    if(bAccepted) switch(Level)
    {
    case EPaxCampaignRelation::Contact: return EPaxCampaignDiplomacyReason::ContactAccepted;
    case EPaxCampaignRelation::Trade: return EPaxCampaignDiplomacyReason::TradeAccepted;
    case EPaxCampaignRelation::Alliance: return EPaxCampaignDiplomacyReason::AllianceAccepted;
    case EPaxCampaignRelation::Federation: return EPaxCampaignDiplomacyReason::FederationAccepted;
    default: return EPaxCampaignDiplomacyReason::None;
    }
    switch(Level)
    {
    case EPaxCampaignRelation::Contact: return EPaxCampaignDiplomacyReason::ContactDeclined;
    case EPaxCampaignRelation::Trade: return EPaxCampaignDiplomacyReason::TradeDeclined;
    case EPaxCampaignRelation::Alliance: return EPaxCampaignDiplomacyReason::AllianceDeclined;
    case EPaxCampaignRelation::Federation: return EPaxCampaignDiplomacyReason::FederationDeclined;
    default: return EPaxCampaignDiplomacyReason::None;
    }
}
void ApplyDiplomacyChange(FPaxCampaignRelation& Relation,int32_t Delta,EPaxCampaignDiplomacyReason Reason,uint64_t Tick)
{
    const int32_t Before=Relation.Value;
    Relation.Value=std::clamp(Before+Delta,0,FPaxCampaign::DiplomacyMaxValue);
    Relation.LastDelta=Relation.Value-Before;
    Relation.LastReason=Reason;
    Relation.LastChangeTick=Tick;
}
FPaxCampaignRelation* FindRelationEntry(std::vector<FPaxCampaignRelation>& Relations,int32_t EmpireA,int32_t EmpireB)
{
    for(auto& R:Relations) if((R.EmpireA==EmpireA&&R.EmpireB==EmpireB)||(R.EmpireA==EmpireB&&R.EmpireB==EmpireA))return &R;
    return nullptr;
}
int32_t AbilityTargetEmpire(const FPaxCampaign& Game,const FPaxCampaignCommand& C,const FPaxCampaignAbilityDefinition& D)
{
    if(D.Target==EPaxAbilityTarget::Empire) return C.X;
    if(D.Target==EPaxAbilityTarget::OwnShip || D.Target==EPaxAbilityTarget::EnemyShip)
    { const auto* Ship=Game.FindShip(C.TargetShipId); return Ship ? Ship->OwnerEmpireId:-1; }
    const auto* Planet=Game.FindPlanet(C.PlanetId); return Planet ? Planet->OwnerEmpireId:-1;
}
bool CanReceiveTech(const FPaxCampaign& Game,int32_t Owner,int32_t TechId)
{
    const auto* Tech=FPaxResearchCatalog::Tech(TechId);
    if(!Tech || Game.HasTech(Owner,TechId)) return false;
    if(!Tech->RaceKey.empty() && Tech->RaceKey!=Game.GetEmpireRaceKey(Owner))return false;
    for(int32_t Required:Tech->Prerequisites) if(!Game.HasTech(Owner,Required)) return false;
    return true;
}
int64_t LocalStat(const FPaxCampaign& Game,int32_t Owner,int32_t System,const char* Key)
{
    int32_t PlanetId=-1;
    for(const auto& Planet:Game.GetState().Planets)if(Planet.OwnerEmpireId==Owner && Planet.SystemId==System && !Planet.bDestroyed){PlanetId=Planet.Id;break;}
    return Game.GetEffectiveStat(Owner,Key,PlanetId);
}
int32_t ChooseStolenTech(const FPaxCampaign& Game,int32_t Owner,int32_t Target)
{
    for(const auto& Tech:FPaxResearchCatalog::Technologies())
        if(Game.HasTech(Target,Tech.Id) && CanReceiveTech(Game,Owner,Tech.Id)) return Tech.Id;
    return 0;
}
}

FPaxCampaignResult FPaxCampaign::CanAbility(const FPaxCampaignCommand& C) const
{
    auto Active=ActiveEmpire(*this,C.EmpireId); if(!Active) return Active;
    if(!State.Setup.bExpandedCatalog) return Fail(EPaxCampaignError::Locked,"Diese Fähigkeit gehört zum erweiterten Forschungsprofil.");
    const auto* D=FPaxCampaignAbilityCatalog::Find(C.DefinitionId);
    if(!D) return Fail(EPaxCampaignError::UnknownDefinition,"Unbekannte Fähigkeit.");
    const auto* Empire=FindEmpire(C.EmpireId);
    const auto* LocalTarget=FindShip(C.TargetShipId);
    const bool LocalSupport=C.DefinitionId==8017 || C.DefinitionId==8018;
    const int64_t Requirement=LocalSupport && LocalTarget ? LocalStat(*this,C.EmpireId,LocalTarget->SystemId,D->RequiredStatKey.c_str()):GetEffectiveStat(C.EmpireId,D->RequiredStatKey);
    if(!D->RequiredStatKey.empty() && Requirement<D->RequiredValue)
        return Fail(EPaxCampaignError::Locked,"Die erforderliche Forschung oder Fähigkeit fehlt.");
    const bool LocalAssault=State.Setup.FreeTravelVersion==1 && State.Setup.ResearchPacingVersion==1
        && (C.DefinitionId==8007 || C.DefinitionId==8019);
    if(!LocalAssault && D->CooldownTicks && State.Tick<Empire->AbilityReadyTick)
        return Fail(EPaxCampaignError::Busy,"Die nächste strategische Aktion ist noch in Vorbereitung.");
    if(!Affordable(Empire->Stock,AbilityCost(*D))) return Fail(EPaxCampaignError::InsufficientResources,"Die Mittel für diese Aktion fehlen.");
    const auto* Planet=FindPlanet(C.PlanetId);
    const auto* TargetShip=FindShip(C.TargetShipId);
    const auto* Source=FindShip(C.ShipId);
    const auto* SourceDesign=Source ? FindDesign(Source->DesignId,Source->DesignRevision):nullptr;
    if(D->Target==EPaxAbilityTarget::AnyPlanet || D->Target==EPaxAbilityTarget::OwnPlanet || D->Target==EPaxAbilityTarget::EnemyPlanet)
    {
        if(!Planet || (Planet->bDestroyed && C.DefinitionId!=8002)) return Fail(EPaxCampaignError::InvalidTarget,"Kein geeigneter Planet.");
        if(D->Target==EPaxAbilityTarget::OwnPlanet && Planet->OwnerEmpireId!=C.EmpireId) return Fail(EPaxCampaignError::NotOwner,"Eine eigene Kolonie auswählen.");
        if(D->Target==EPaxAbilityTarget::EnemyPlanet && (Planet->OwnerEmpireId<0 || !IsHostile(C.EmpireId,Planet->OwnerEmpireId)))
            return Fail(EPaxCampaignError::InvalidTarget,"Das Ziel muss eine feindliche Kolonie sein.");
    }
    if(D->Target==EPaxAbilityTarget::OwnShip || D->Target==EPaxAbilityTarget::EnemyShip)
    {
        if(!TargetShip || TargetShip->Hull<=0 || TargetShip->TransitTicks) return Fail(EPaxCampaignError::InvalidTarget,"Kein erreichbares lebendes Zielschiff.");
        if(D->Target==EPaxAbilityTarget::OwnShip && TargetShip->OwnerEmpireId!=C.EmpireId) return Fail(EPaxCampaignError::NotOwner,"Ein eigenes Schiff auswählen.");
        if(D->Target==EPaxAbilityTarget::EnemyShip && !IsHostile(C.EmpireId,TargetShip->OwnerEmpireId)) return Fail(EPaxCampaignError::InvalidTarget,"Das Zielschiff ist nicht feindlich.");
    }
    if(D->Target==EPaxAbilityTarget::Empire && (!FindEmpire(C.X) || C.X==C.EmpireId)) return Fail(EPaxCampaignError::InvalidTarget,"Ein anderes bekanntes Reich auswählen.");
    if(D->RequiresSourceShip && (!Source || Source->OwnerEmpireId!=C.EmpireId || Source->Hull<=0 || Source->TransitTicks || Source->BattleId || !SourceDesign || Source->SystemId!=Planet->SystemId))
        return Fail(EPaxCampaignError::InvalidTarget,"Ein eigenes einsatzbereites Schiff im Zielsystem auswählen.");
    if(State.Setup.ResearchPacingVersion==1 && (C.DefinitionId==8007 || C.DefinitionId==8019)
        && (Source->NavigationPlanetId!=C.PlanetId || !Source->bNavigationArrived))
        return Fail(EPaxCampaignError::InvalidTarget,"Das Schiff muss den Zielorbit erreichen.");
    if(LocalAssault && Source->PlanetLandingCompleteTick)
        return Fail(EPaxCampaignError::Busy,"Die Landung dieses Schiffs läuft.");
    if(LocalAssault && C.DefinitionId==8007 && State.Tick<Source->PlanetFireReadyTick)
        return Fail(EPaxCampaignError::Busy,"Die Orbitalwaffen dieses Schiffs laden nach.");
    if(C.DefinitionId==8000 && (Planet->AnalysisMask&(1u<<C.EmpireId))) return Fail(EPaxCampaignError::Locked,"Der Planet wurde bereits analysiert.");
    if(C.DefinitionId==8001 && Planet->Climate>=GetEffectiveStat(C.EmpireId,"klima")) return Fail(EPaxCampaignError::Locked,"Das Klima erreicht bereits die erforschte Terraformingstufe.");
    if(C.DefinitionId==8002 && !Planet->bDestroyed) return Fail(EPaxCampaignError::InvalidTarget,"Planetenkonstruktion benötigt eine zerstörte Welt.");
    if(C.DefinitionId==8003 && Planet->Buildings.empty()) return Fail(EPaxCampaignError::InvalidTarget,"Die Zielkolonie besitzt kein sabotierbares Gebäude.");
    if(C.DefinitionId==8004 && !ChooseStolenTech(*this,C.EmpireId,C.X)) return Fail(EPaxCampaignError::Locked,"Beim Zielreich ist kein erreichbares neues Projekt verfügbar.");
    if(C.DefinitionId==8006)
    {
        const auto* Design=FindDesign(TargetShip->DesignId,TargetShip->DesignRevision);
        const auto* Hull=Design ? FPaxCampaignCatalog::Hull(Design->HullId):nullptr;
        const auto* Core=Design ? FPaxCampaignCatalog::Core(Design->CoreId):nullptr;
        if((Hull && Hull->Tier==10) || (Design && InstalledStat(*Design,"kapernImmun"))) return Fail(EPaxCampaignError::Locked,"Das Ziel ist gegen Übernahme geschützt.");
        if(!Design || !Hull || !Core) return Fail(EPaxCampaignError::InvalidDesign,"Der Zielentwurf ist nicht vollständig lesbar.");
        if(State.Designs.size()>=1024 || State.NextDesignId>=MaxId) return Fail(EPaxCampaignError::LimitExceeded,"Kein weiterer Beuteentwurf möglich.");
    }
    if((C.DefinitionId==8007 || C.DefinitionId==8008) && InstalledStat(*SourceDesign,C.DefinitionId==8007 ? "planetenschaden":"planetZerstoerung")<=0)
        return Fail(EPaxCampaignError::InvalidDesign,"Das Schiff benötigt die passende ausgerüstete Bombardementwaffe.");
    if(DiplomaticOffer(C.DefinitionId))
    {
        const EPaxCampaignRelation Offered=OfferedLevel(C.DefinitionId);
        const EPaxCampaignRelation Current=GetRelation(C.EmpireId,C.X);
        if(Current>=Offered) return Fail(EPaxCampaignError::Locked,"Dieser Vertrag besteht bereits.");
        if(static_cast<int32_t>(Offered)>static_cast<int32_t>(Current)+1)
            return Fail(EPaxCampaignError::Locked,"Zuerst die vorherige Stufe anbieten: Kontakt, Handelsvertrag, Bündnis, Föderation.");
    }
    if(C.DefinitionId==8013)
    {
        const auto R=std::find_if(State.Relations.begin(),State.Relations.end(),[&](const FPaxCampaignRelation& Value){return ((Value.EmpireA==C.EmpireId && Value.EmpireB==C.X)||(Value.EmpireB==C.EmpireId && Value.EmpireA==C.X)) && Value.PendingFromEmpireId==C.X && Value.OfferExpiresTick>State.Tick;});
        if(R==State.Relations.end()) return Fail(EPaxCampaignError::InvalidTarget,"Kein gültiges Angebot dieses Reichs.");
    }
    if(C.DefinitionId==8014 && GetRelation(C.EmpireId,C.X)==EPaxCampaignRelation::War) return Fail(EPaxCampaignError::Locked,"Mit diesem Reich besteht bereits Krieg.");
    if(C.DefinitionId==8021 && GetRelationValue(C.EmpireId,C.X)>=DiplomacyMaxValue) return Fail(EPaxCampaignError::Locked,"Die Beziehung ist bereits am Höchstwert.");
    if(C.DefinitionId==8015 && (GetRelation(C.EmpireId,C.X)!=EPaxCampaignRelation::Federation || !HasTech(C.EmpireId,C.Y) || !CanReceiveTech(*this,C.X,C.Y)))
        return Fail(EPaxCampaignError::InvalidTarget,"Ein erreichbares eigenes Projekt und einen Föderationspartner wählen.");
    if(C.DefinitionId==8016 && (GetRelation(C.EmpireId,C.X)<EPaxCampaignRelation::Trade || C.Y<1 || C.Y>10000 || FindEmpire(C.X)->Stock.Alloys<C.Y || Empire->Stock.Influence<D->InfluenceCost+C.Y || Empire->Stock.Alloys>MaxStock-C.Y || FindEmpire(C.X)->Stock.Influence>MaxStock-C.Y))
        return Fail(EPaxCampaignError::InsufficientResources,"Handel benötigt einen Vertrag sowie passende Mittel beider Reiche.");
    if(C.DefinitionId==8017 && TargetShip->Hull==TargetShip->MaxHull) return Fail(EPaxCampaignError::InvalidTarget,"Die Hülle ist bereits vollständig repariert.");
    if(C.DefinitionId==8018 && TargetShip->Ammo>=100
        && (State.Setup.FreeTravelVersion==1 || TargetShip->Fuel>=TargetShip->MaxFuel))
        return Fail(EPaxCampaignError::InvalidTarget,"Das Schiff ist bereits versorgt.");
    if(C.DefinitionId==8019)
    {
        const int64_t Transport=InstalledStat(*SourceDesign,"truppentransport");
        if(Transport<=0 || Source->Crew<=0)
            return Fail(EPaxCampaignError::InvalidDesign,"Das Schiff braucht ein Truppentransportmodul und eine einsatzfähige Besatzung.");
        const int64_t Troops=(GetEffectiveStat(C.EmpireId,"truppen")+Transport*20)*(100+GetEffectiveStat(C.EmpireId,"truppenBonus"))/100;
        if(Troops<Planet->Defense && (!LocalAssault || (Planet->AnalysisMask & (1u<<C.EmpireId))))
            return Fail(EPaxCampaignError::InsufficientLandingForces,"Die Landungstruppen reichen gegen diese Verteidigung nicht aus.");
    }
    if(C.DefinitionId==8020 && Planet->Occupation==0 && Planet->Unrest==0) return Fail(EPaxCampaignError::InvalidTarget,"Diese Kolonie ist bereits integriert.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoAbility(const FPaxCampaignCommand& C)
{
    return ExecuteAbility(C,false);
}

FPaxCampaignResult FPaxCampaign::ExecuteAbility(const FPaxCampaignCommand& C,bool bResolveLanding)
{
    auto Result=CanAbility(C); if(!Result) return Result;
    const auto& D=*FPaxCampaignAbilityCatalog::Find(C.DefinitionId);
    auto* Empire=Find(State.Empires,C.EmpireId);
    const int32_t TargetEmpire=AbilityTargetEmpire(*this,C,D);
    auto* Planet=Find(State.Planets,C.PlanetId);
    auto* TargetShip=Find(State.Ships,C.TargetShipId);
    auto* Source=Find(State.Ships,C.ShipId);
    const bool LocalAssault=State.Setup.FreeTravelVersion==1 && State.Setup.ResearchPacingVersion==1
        && (C.DefinitionId==8007 || C.DefinitionId==8019);
    if(LocalAssault && C.DefinitionId==8019 && bResolveLanding)
    {
        const auto* Design=FindDesign(Source->DesignId,Source->DesignRevision);
        const int64_t Troops=(GetEffectiveStat(C.EmpireId,"truppen")+InstalledStat(*Design,"truppentransport")*20)
            *(100+GetEffectiveStat(C.EmpireId,"truppenBonus"))/100;
        if(Troops<Planet->Defense)
            return Fail(EPaxCampaignError::InsufficientLandingForces,"Die Landung konnte nicht durchbrechen.");
    }
    if(LocalAssault && C.DefinitionId==8019 && !bResolveLanding)
    {
        Source->PlanetLandingCompleteTick=State.Tick+PlanetLandingTicks;
        return {EPaxCampaignError::None,"Landung eingeleitet."};
    }
    Pay(Empire->Stock,AbilityCost(D));
    if(LocalAssault && C.DefinitionId==8007) Source->PlanetFireReadyTick=State.Tick+PlanetBombardmentCooldown;
    if(!LocalAssault && D.CooldownTicks>0) Empire->AbilityReadyTick=State.Tick+D.CooldownTicks;
    bool Failed=false;
    if(C.DefinitionId>=8003 && C.DefinitionId<=8006)
    {
        const int64_t Chance=std::clamp<int64_t>(60+GetEffectiveStat(C.EmpireId,"agenten")*10+GetEffectiveStat(C.EmpireId,"aufklaerung")/5-GetEffectiveStat(TargetEmpire,"spionagekapazitaet")*5,10,95);
        Failed=(State.Tick+static_cast<uint64_t>(C.EmpireId*17+TargetEmpire*31))%100>=static_cast<uint64_t>(Chance);
    }
    if(!Failed) switch(static_cast<EPaxCampaignAbility>(C.DefinitionId))
    {
    case EPaxCampaignAbility::AnalyzePlanet: Planet->AnalysisMask|=1u<<C.EmpireId; break;
    case EPaxCampaignAbility::Terraform: ++Planet->Climate; Planet->Ecology=std::max(0,Planet->Ecology-20); Planet->Unrest=std::max(0,Planet->Unrest-5); break;
    case EPaxCampaignAbility::ConstructPlanet: Planet->bDestroyed=false; Planet->TypeId=0; Planet->Climate=4; Planet->OwnerEmpireId=C.EmpireId; Planet->Population=1; Planet->AnalysisMask|=1u<<C.EmpireId; break;
    case EPaxCampaignAbility::Sabotage:
        if(Planet->Buildings.back().Level>1) --Planet->Buildings.back().Level; else Planet->Buildings.pop_back();
        State.Jobs.erase(std::remove_if(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==Planet->Id;}),State.Jobs.end()); break;
    case EPaxCampaignAbility::StealTechnology:
    {
        const int32_t Tech=ChooseStolenTech(*this,C.EmpireId,C.X);
        Empire->CompletedTechIds.push_back(Tech);
        if(Empire->ResearchGoalTechId || !Empire->ResearchGoalQueue.empty())
        {
            if(Empire->ResearchGoalQueue.empty() && Empire->ResearchGoalTechId)Empire->ResearchGoalQueue.push_back(Empire->ResearchGoalTechId);
            Empire->ResearchGoalQueue.erase(std::remove(Empire->ResearchGoalQueue.begin(),Empire->ResearchGoalQueue.end(),Tech),Empire->ResearchGoalQueue.end());
            while(!Empire->ResearchGoalQueue.empty() && HasTech(Empire->Id,Empire->ResearchGoalQueue.front()))Empire->ResearchGoalQueue.erase(Empire->ResearchGoalQueue.begin());
            Empire->ResearchGoalTechId=Empire->ResearchGoalQueue.empty()?0:Empire->ResearchGoalQueue.front();
        }
        if(Empire->ResearchTechId==Tech) {Empire->ResearchTechId=Empire->ResearchProgress=0; Empire->bResearchPaused=false;}
        Empire->ResearchProjects.erase(std::remove_if(Empire->ResearchProjects.begin(),Empire->ResearchProjects.end(),[&](const auto& P){return P.TechId==Tech;}),Empire->ResearchProjects.end());
        Emit(EPaxCampaignEventKind::ResearchCompleted,C.EmpireId,Tech); break;
    }
    case EPaxCampaignAbility::FleetSabotage:
    {
        const bool bShieldWasOnline=TargetShip->ShieldOfflineUntilTick<=State.Tick;
        TargetShip->DisabledUntilTick=State.Tick+40; TargetShip->ShieldOfflineUntilTick=State.Tick+20;
        if(bShieldWasOnline&&TargetShip->MaxShield>0&&TargetShip->BattleId)RecordCombatShieldOffline(TargetShip->BattleId,TargetShip->Id);
        break;
    }
    case EPaxCampaignAbility::MindControl:
    {
        RecordCombatDeparture(*TargetShip,EPaxCampaignBattleEndReason::Capture);
        FPaxCampaignDesign Design=*FindDesign(TargetShip->DesignId,TargetShip->DesignRevision);
        Design.Id=State.NextDesignId++; Design.Revision=1; Design.OwnerEmpireId=C.EmpireId;Design.bCaptured=true;
        const int32_t PriorMaxHull=std::max(1,TargetShip->MaxHull),PriorMaxShield=std::max(1,TargetShip->MaxShield);
        State.Designs.push_back(Design); TargetShip->OwnerEmpireId=C.EmpireId; TargetShip->DesignId=Design.Id; TargetShip->DesignRevision=1;
        TargetShip->MaxHull=GetDesignHull(Design); TargetShip->MaxShield=GetDesignShield(Design);
        TargetShip->Hull=static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(TargetShip->Hull)*TargetShip->MaxHull/PriorMaxHull,1,TargetShip->MaxHull));
        TargetShip->Shield=static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(TargetShip->Shield)*TargetShip->MaxShield/PriorMaxShield,0,TargetShip->MaxShield));
        TargetShip->BattleId=TargetShip->TargetShipId=0; TargetShip->bRetreating=false; TargetShip->RetreatTicks=0; TargetShip->DefensePlanetId=0; ClearNavigation(*TargetShip);
        State.Jobs.erase(std::remove_if(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.ShipId==TargetShip->Id;}),State.Jobs.end());break;
    }
    case EPaxCampaignAbility::BombardPlanet:
    {
        const auto* Design=FindDesign(Source->DesignId,Source->DesignRevision);
        int64_t Damage=InstalledStat(*Design,"planetenschaden")*(100+GetEffectiveStat(C.EmpireId,"orbitalSchaden"))/100;
        const int64_t Protection=std::clamp<int64_t>(GetEffectiveStat(TargetEmpire,"planetarSchild",Planet->Id)+GetEffectiveStat(TargetEmpire,"systemSchild",Planet->Id)+GetEffectiveStat(TargetEmpire,"orbitalSchutz",Planet->Id),0,100);
        Damage=Damage*(100-Protection)/100;
        if(GetEffectiveStat(TargetEmpire,"reflexion",Planet->Id)>0)
        {
            Source->Hull=std::max<int32_t>(0,Source->Hull-static_cast<int32_t>(std::min<int64_t>(Damage,Source->Hull))); Damage=0;
            if(Source->Hull==0) {ClearNavigation(*Source);Source->DefensePlanetId=0;Emit(EPaxCampaignEventKind::ShipDestroyed,C.EmpireId,Source->Id,Source->SystemId);}
        }
        Planet->Defense=std::max<int32_t>(0,Planet->Defense-static_cast<int32_t>(std::min<int64_t>(Damage,Planet->Defense)));
        if(!Planet->Defense && Damage>0)
        {
            const int64_t RawLoss=std::max<int64_t>(1,Planet->Population*InstalledStat(*Design,"bevoelkerungToetung")/100);
            const int64_t Loss=std::max<int64_t>(1,RawLoss*(100-std::clamp<int64_t>(GetEffectiveStat(TargetEmpire,"bevoelkerungsverlusteReduktion",Planet->Id),0,100))/100);
            Planet->Population=std::max<int32_t>(1,Planet->Population-static_cast<int32_t>(std::min<int64_t>(Loss,Planet->Population)));
            if(InstalledStat(*Design,"gebaeudeschaden")>0 && !Planet->Buildings.empty()) Planet->Buildings.pop_back();
        }
        break;
    }
    case EPaxCampaignAbility::DestroyPlanet:
        Planet->bDestroyed=true; Planet->OwnerEmpireId=-1; Planet->Population=0; Planet->Buildings.clear(); Planet->Defense=Planet->Occupation=0;
        State.Jobs.erase(std::remove_if(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==Planet->Id;}),State.Jobs.end()); break;
    case EPaxCampaignAbility::OfferContact: case EPaxCampaignAbility::OfferTrade:
    case EPaxCampaignAbility::OfferAlliance: case EPaxCampaignAbility::OfferFederation:
    case EPaxCampaignAbility::AcceptDiplomacy: case EPaxCampaignAbility::DeclareWar:
    case EPaxCampaignAbility::SendGift:
    {
        auto It=std::find_if(State.Relations.begin(),State.Relations.end(),[&](const auto& R){return (R.EmpireA==C.EmpireId && R.EmpireB==C.X)||(R.EmpireB==C.EmpireId && R.EmpireA==C.X);});
        if(It==State.Relations.end()) {FPaxCampaignRelation R;R.EmpireA=std::min(C.EmpireId,C.X);R.EmpireB=std::max(C.EmpireId,C.X);State.Relations.push_back(R);It=State.Relations.end()-1;}
        if(C.DefinitionId==8014)
        {
            for(auto& Ship:State.Ships)if(Ship.OwnerEmpireId==C.EmpireId&&Ship.Hull>0)Ship.Morale=static_cast<int32_t>(std::clamp<int64_t>(Ship.Morale+GetEffectiveStat(C.EmpireId,"kriegsmoral",-1),0,100));
            It->Level=EPaxCampaignRelation::War;It->PendingFromEmpireId=-1;It->PendingLevel=0;It->OfferExpiresTick=0;
            ApplyDiplomacyChange(*It,DiplomacyWarDelta,EPaxCampaignDiplomacyReason::WarDeclared,State.Tick);
        }
        else if(C.DefinitionId==8021)
            ApplyDiplomacyChange(*It,DiplomacyGiftDelta,EPaxCampaignDiplomacyReason::Gift,State.Tick);
        else if(C.DefinitionId==8013)
        {
            const EPaxCampaignRelation Level=static_cast<EPaxCampaignRelation>(It->PendingLevel);
            const int32_t Sender=It->PendingFromEmpireId;
            It->Level=Level;It->PendingFromEmpireId=-1;It->PendingLevel=0;It->OfferExpiresTick=0;
            ApplyDiplomacyChange(*It,DiplomacyAcceptDeltaFor(Level),EPaxCampaignDiplomacyReason::OfferAccepted,State.Tick);
            auto& AcceptorUsage=DiplomacyUsageFor(C.EmpireId);++AcceptorUsage.Accepted;++AcceptorUsage.Treaties;
            if(Sender>=0 && Sender!=C.EmpireId) { ++DiplomacyUsageFor(Sender).Treaties; }
        }
        else if(FindEmpire(C.X)->bAI)
        {
            // The rival AI answers every offer by fixed rules: accept at or above the
            // level threshold, otherwise decline and lose relation value.
            const EPaxCampaignRelation Offered=OfferedLevel(C.DefinitionId);
            if(It->Value>=DiplomacyThresholdFor(Offered))
            {
                It->Level=Offered;It->PendingFromEmpireId=-1;It->PendingLevel=0;It->OfferExpiresTick=0;
                ApplyDiplomacyChange(*It,DiplomacyAcceptDeltaFor(Offered),OfferReason(Offered,true),State.Tick);
                ++DiplomacyUsageFor(C.EmpireId).Treaties;
                // Both treaty partners count the treaty, like an explicit accept (8013).
                if(C.X>=0 && C.X!=C.EmpireId) ++DiplomacyUsageFor(C.X).Treaties;
            }
            else
                ApplyDiplomacyChange(*It,DiplomacyDeclineDelta,OfferReason(Offered,false),State.Tick);
        }
        else {It->PendingFromEmpireId=C.EmpireId;It->PendingLevel=static_cast<int32_t>(OfferedLevel(C.DefinitionId));It->OfferExpiresTick=State.Tick+1200;}
        {
            auto& Usage=DiplomacyUsageFor(C.EmpireId);++Usage.Actions;
            if(C.DefinitionId==8014) ++Usage.Wars;
            else if(C.DefinitionId==8021) ++Usage.Gifts;
            else if(C.DefinitionId==8016) ++Usage.Deals;
            else if(C.DefinitionId>=8009 && C.DefinitionId<=8012) ++Usage.Offers;
        }
        Emit(EPaxCampaignEventKind::DiplomacyChanged,C.EmpireId,C.X+1); break;
    }
    case EPaxCampaignAbility::ShareTechnology:
    {
        auto* Other=Find(State.Empires,C.X); Other->CompletedTechIds.push_back(C.Y);
        if(Other->ResearchGoalTechId || !Other->ResearchGoalQueue.empty())
        {
            if(Other->ResearchGoalQueue.empty() && Other->ResearchGoalTechId)Other->ResearchGoalQueue.push_back(Other->ResearchGoalTechId);
            Other->ResearchGoalQueue.erase(std::remove(Other->ResearchGoalQueue.begin(),Other->ResearchGoalQueue.end(),C.Y),Other->ResearchGoalQueue.end());
            while(!Other->ResearchGoalQueue.empty() && HasTech(Other->Id,Other->ResearchGoalQueue.front()))Other->ResearchGoalQueue.erase(Other->ResearchGoalQueue.begin());
            Other->ResearchGoalTechId=Other->ResearchGoalQueue.empty()?0:Other->ResearchGoalQueue.front();
        }
        if(Other->ResearchTechId==C.Y) {Other->ResearchTechId=Other->ResearchProgress=0;Other->bResearchPaused=false;}
        Other->ResearchProjects.erase(std::remove_if(Other->ResearchProjects.begin(),Other->ResearchProjects.end(),[&](const auto& P){return P.TechId==C.Y;}),Other->ResearchProjects.end());
        if(auto* Relation=FindRelationEntry(State.Relations,C.EmpireId,C.X)) {ApplyDiplomacyChange(*Relation,DiplomacyDealDelta,EPaxCampaignDiplomacyReason::TechShare,State.Tick);Emit(EPaxCampaignEventKind::DiplomacyChanged,C.EmpireId,C.X+1);}
        Emit(EPaxCampaignEventKind::ResearchCompleted,C.X,C.Y); break;
    }
    case EPaxCampaignAbility::ResourceTrade:
    {
        { auto& Usage=DiplomacyUsageFor(C.EmpireId); ++Usage.Actions; ++Usage.Deals; }
        auto* Other=Find(State.Empires,C.X); Empire->Stock.Influence-=C.Y;Empire->Stock.Alloys+=C.Y;Other->Stock.Influence+=C.Y;Other->Stock.Alloys-=C.Y;
        if(auto* Relation=FindRelationEntry(State.Relations,C.EmpireId,C.X)) {ApplyDiplomacyChange(*Relation,DiplomacyDealDelta,EPaxCampaignDiplomacyReason::TradeDeal,State.Tick);Emit(EPaxCampaignEventKind::DiplomacyChanged,C.EmpireId,C.X+1);}
        break;
    }
    case EPaxCampaignAbility::FieldRepair: TargetShip->Hull=std::min(TargetShip->MaxHull,TargetShip->Hull+std::max(1,TargetShip->MaxHull/3)); TargetShip->DotDamage=0;TargetShip->DotUntilTick=0;break;
    case EPaxCampaignAbility::Resupply:
        if(State.Setup.FreeTravelVersion==0)TargetShip->Fuel=TargetShip->MaxFuel;
        TargetShip->Ammo=100;
        break;
    case EPaxCampaignAbility::InvadePlanet:
        Planet->OwnerEmpireId=C.EmpireId;Planet->Occupation=50;Planet->Unrest=40;Planet->Defense=0;Planet->AnalysisMask|=1u<<C.EmpireId;
        Planet->Buildings.erase(std::remove_if(Planet->Buildings.begin(),Planet->Buildings.end(),[&](const auto& B)
        {
            const auto* Definition=FPaxCampaignCatalog::Building(B.TypeId);
            return !Definition || !HasTech(C.EmpireId,Definition->RequiredTechId)
                || (!Definition->RaceKey.empty() && Definition->RaceKey!=GetEmpireRaceKey(C.EmpireId));
        }),Planet->Buildings.end());
        State.Jobs.erase(std::remove_if(State.Jobs.begin(),State.Jobs.end(),[&](const auto& J){return J.PlanetId==Planet->Id;}),State.Jobs.end());
        for(auto& Ship:State.Ships)
            if(Ship.NavigationPlanetId==Planet->Id && !IsHostile(Ship.OwnerEmpireId,Planet->OwnerEmpireId))
            {
                Ship.bSiegeOrder=false;
                Ship.PlanetLandingCompleteTick=0;
            }
        Source->Crew=std::max<int32_t>(1,Source->Crew-static_cast<int32_t>(20*(100-std::clamp<int64_t>(GetEffectiveStat(C.EmpireId,"invasionVerlusteReduktion")+GetEffectiveStat(C.EmpireId,"landungsverlusteReduktion"),0,100))/100)); break;
    case EPaxCampaignAbility::IntegratePlanet: Planet->Occupation=Planet->Unrest=0;break;
    }
    for(auto& Ship:State.Ships)
    {
        if(Ship.DefensePlanetId)
        {
            const auto* P=FindPlanet(Ship.DefensePlanetId);
            if(!P || P->bDestroyed || P->OwnerEmpireId!=Ship.OwnerEmpireId)Ship.DefensePlanetId=0;
        }
        if(Ship.NavigationPlanetId)
        {
            const auto* P=FindPlanet(Ship.NavigationPlanetId);if(!P || P->bDestroyed)ClearNavigation(Ship);
        }
        if(Ship.TargetShipId)
        {
            const auto* Target=FindShip(Ship.TargetShipId);
            if(!Target || Target->Hull<=0 || Target->BattleId!=Ship.BattleId || !IsHostile(Ship.OwnerEmpireId,Target->OwnerEmpireId))Ship.TargetShipId=0;
        }
        if(Ship.AttackTargetShipId)
        {
            const auto* Target=FindShip(Ship.AttackTargetShipId);
            if(!Target || Target->Hull<=0 || !IsHostile(Ship.OwnerEmpireId,Target->OwnerEmpireId))ClearNavigation(Ship);
        }
    }
    AdvanceFleets();
    for(auto& Battle:State.Battles)if(Battle.bActive)
    {
        std::set<int32_t> Sides;
        for(int32_t Id:Battle.ShipIds)if(const auto* Ship=FindShip(Id))if(Ship->Hull>0 && Ship->BattleId==Battle.Id)Sides.insert(Ship->OwnerEmpireId);
        bool Hostile=false;for(int32_t A:Sides)for(int32_t B:Sides)if(IsHostile(A,B))Hostile=true;
        if(Sides.size()<2 || !Hostile)
        {
            Battle.bActive=false;Battle.WinnerEmpireId=Sides.size()==1 ? *Sides.begin():-1;
            FinishCombatFeedback(Battle,!Failed&&C.DefinitionId==8006?EPaxCampaignBattleEndReason::Capture:EPaxCampaignBattleEndReason::Diplomacy);
            for(int32_t Id:Battle.ShipIds)if(auto* Ship=Find(State.Ships,Id))if(Ship->BattleId==Battle.Id)
            {Ship->BattleId=Ship->TargetShipId=0;Ship->bRetreating=false;Ship->RetreatTicks=0;Ship->bManualBattleMove=false;}
            Emit(EPaxCampaignEventKind::BattleEnded,Battle.WinnerEmpireId,Battle.Id,Battle.SystemId);
        }
    }
    PruneEscortOrders();
    InvalidateDerivedStats();
    Emit(Failed ? EPaxCampaignEventKind::AbilityFailed:EPaxCampaignEventKind::AbilityExecuted,C.EmpireId,C.DefinitionId,Planet ? Planet->SystemId:Source ? Source->SystemId:0);
    return {EPaxCampaignError::None,Failed ? "Die Mission wurde abgewehrt.":"Die Aktion wurde ausgeführt."};
}

void FPaxCampaign::AdvanceAbilities()
{
    if(!State.Setup.bExpandedCatalog) return;
    for(auto& Relation:State.Relations) if(Relation.PendingFromEmpireId>=0 && Relation.OfferExpiresTick<=State.Tick)
    {Relation.PendingFromEmpireId=-1;Relation.PendingLevel=0;Relation.OfferExpiresTick=0;}
    if(State.Tick%50) return;
    for(auto& Ship:State.Ships)
    {
        if(Ship.Hull<=0 || Ship.TransitTicks) continue;
        const int32_t Owner=Ship.OwnerEmpireId;
        if(!Ship.BattleId && (LocalStat(*this,Owner,Ship.SystemId,"selbstreparatur") || LocalStat(*this,Owner,Ship.SystemId,"feldreparatur")))
            Ship.Hull=std::min(Ship.MaxHull,Ship.Hull+std::max(1,Ship.MaxHull/100));
        if(LocalStat(*this,Owner,Ship.SystemId,"munitionNachschub") || LocalStat(*this,Owner,Ship.SystemId,"systemversorgung")) Ship.Ammo=std::min(100,Ship.Ammo+10);
        if(State.Setup.FreeTravelVersion==0 && (LocalStat(*this,Owner,Ship.SystemId,"brennstofflos") ||
            LocalStat(*this,Owner,Ship.SystemId,"autark") || LocalStat(*this,Owner,Ship.SystemId,"systemversorgung")))
            Ship.Fuel=std::min(Ship.MaxFuel,Ship.Fuel+10);
        if(LocalStat(*this,Owner,Ship.SystemId,"heilung") || LocalStat(*this,Owner,Ship.SystemId,"unsterblich")) Ship.Crew=std::min(100,Ship.Crew+static_cast<int32_t>(std::max<int64_t>(LocalStat(*this,Owner,Ship.SystemId,"heilung"),LocalStat(*this,Owner,Ship.SystemId,"unsterblich")?5:0)));
        Ship.Morale=std::clamp<int32_t>(Ship.Morale+(LocalStat(*this,Owner,Ship.SystemId,"moralDistanz") ? 3:1),1,100);
    }
}

FPaxCampaignResult FPaxCampaign::CanSiegePlanet(int32_t EmpireId,int32_t ShipId,int32_t PlanetId) const
{
    if(State.Setup.ResearchPacingVersion!=1)
        return Fail(EPaxCampaignError::Locked,"Die automatische Belagerung gehört zum neuen Kampagnenprofil.");
    const auto* Planet=FindPlanet(PlanetId);
    if(!Planet || Planet->bDestroyed || Planet->OwnerEmpireId<0 || !IsHostile(EmpireId,Planet->OwnerEmpireId))
        return Fail(EPaxCampaignError::InvalidTarget,"Eine feindliche Kolonie im Krieg auswählen.");
    const auto* Ship=FindShip(ShipId);
    if(State.Setup.RangeTacticsVersion==1 && Ship && Ship->OwnerEmpireId==EmpireId && Ship->Hull>0 && HasPlanetAssaultOrder(*Ship,PlanetId))
        return ActiveEmpire(*this,EmpireId);
    if(const auto Move=CanNavigate(EmpireId,ShipId,0,0,PlanetId,Planet->SystemId);!Move){return Move;}
    const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
    if(!Design || ((InstalledStat(*Design,"planetenschaden")<=0 || GetEffectiveStat(EmpireId,"planetenschaden")<=0)
        && (InstalledStat(*Design,"truppentransport")<=0 || GetEffectiveStat(EmpireId,"truppentransport")<=0)))
        return Fail(EPaxCampaignError::InvalidDesign,"Mindestens ein Schiff mit Bombardementwaffe oder Landungstruppen auswählen.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoSiegePlanet(int32_t EmpireId,int32_t ShipId,int32_t PlanetId)
{
    if(const auto Gate=CanSiegePlanet(EmpireId,ShipId,PlanetId);!Gate){return Gate;}
    if(State.Setup.RangeTacticsVersion==1 && HasPlanetAssaultOrder(*FindShip(ShipId),PlanetId))
        return {EPaxCampaignError::None,{},ShipId};
    const auto Move=DoNavigate(EmpireId,ShipId,0,0,PlanetId,FindPlanet(PlanetId)->SystemId);
    if(Move){Find(State.Ships,ShipId)->bSiegeOrder=true;}
    return Move;
}

FPaxCampaignResult FPaxCampaign::CanCeasePlanetAssault(int32_t EmpireId,int32_t ShipId,int32_t PlanetId) const
{
    const auto Active=ActiveEmpire(*this,EmpireId);
    if(!Active) return Active;
    if(State.Setup.FreeTravelVersion!=1 || State.Setup.RangeTacticsVersion!=1)
        return Fail(EPaxCampaignError::Locked,"Diese Befehlsoption ist im aktuellen Gefechtsprofil nicht verfügbar.");
    const auto* Ship=FindShip(ShipId);
    if(!Ship || Ship->OwnerEmpireId!=EmpireId)
        return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff.");
    if(Ship->Hull<=0 || !HasPlanetAssaultOrder(*Ship,PlanetId))
        return Fail(EPaxCampaignError::InvalidTarget,"Dieses Schiff führt an diesem Planeten keinen Angriff aus.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoCeasePlanetAssault(int32_t EmpireId,int32_t ShipId,int32_t PlanetId)
{
    const auto Gate=CanCeasePlanetAssault(EmpireId,ShipId,PlanetId);
    if(!Gate) return Gate;
    auto* Ship=Find(State.Ships,ShipId);
    Ship->bSiegeOrder=false;
    Ship->PlanetLandingCompleteTick=0;
    return {EPaxCampaignError::None,{},ShipId};
}

void FPaxCampaign::AdvancePlanetSieges()
{
    const bool Realtime=State.Setup.FreeTravelVersion==1;
    std::set<int32_t> DefensesFired;
    for(auto& Ship:State.Ships)
    {
        const bool CanDrawCounterfire=State.Setup.RangeTacticsVersion==1 && State.Tick<Ship.PlanetFireReadyTick;
        if(!Ship.bSiegeOrder && !Ship.PlanetLandingCompleteTick && !CanDrawCounterfire){continue;}
        const auto* Planet=FindPlanet(Ship.NavigationPlanetId);
        if(!Planet || Planet->bDestroyed || Planet->OwnerEmpireId<0 || !IsHostile(Ship.OwnerEmpireId,Planet->OwnerEmpireId))
        {
            Ship.bSiegeOrder=false;
            Ship.PlanetLandingCompleteTick=0;
            continue;
        }
        if(Ship.Hull<=0 || Ship.BattleId || Ship.TransitTicks || !Ship.bNavigationArrived){continue;}
        // Each surviving defense network fires once per cycle, regardless of
        // how many attackers are in the orbit. A retreat breaks contact.
        if(Realtime && Planet->Defense>0 && (State.Tick+Planet->Id)%OrbitalCounterfireInterval==0
            && DefensesFired.insert(Planet->Id).second)
        {
            const int32_t Salvo=std::clamp(4+Planet->Defense/40,4,32);
            const int32_t Absorbed=std::min(Ship.Shield,Salvo);
            Ship.Shield-=Absorbed;
            Ship.Hull=std::max(0,Ship.Hull-(Salvo-Absorbed));
            if(Ship.Hull==0)
            {
                ClearNavigation(Ship);
                Emit(EPaxCampaignEventKind::ShipDestroyed,Ship.OwnerEmpireId,Ship.Id,Ship.SystemId);
                continue;
            }
        }
        FPaxCampaignCommand Action;
        Action.Kind=EPaxCampaignCommandKind::Ability;
        Action.EmpireId=Ship.OwnerEmpireId;
        Action.ShipId=Ship.Id;
        Action.PlanetId=Planet->Id;
        Action.DefinitionId=8019;
        if(Ship.PlanetLandingCompleteTick)
        {
            if(State.Tick>=Ship.PlanetLandingCompleteTick)
            {
                Ship.PlanetLandingCompleteTick=0;
                if(!ExecuteAbility(Action,true))
                    Emit(EPaxCampaignEventKind::AbilityFailed,Ship.OwnerEmpireId,8019,Planet->SystemId);
            }
            continue;
        }
        if(!Ship.bSiegeOrder){continue;}
        // The assault order advances from bombardment to landing when the orbit is clear.
        if(Planet->Defense==0 && CanAbility(Action))
        {
            DoAbility(Action);
            continue;
        }
        if(Planet->Defense==0 && Planet->Population<=1 && Planet->Buildings.empty()) {continue;}
        Action.DefinitionId=8007;
        if(CanAbility(Action)){DoAbility(Action);}
    }
}

FPaxCampaignDiplomacyUsage& FPaxCampaign::DiplomacyUsageFor(int32_t EmpireId)
{
    if(EmpireId<0) EmpireId=0;
    if(static_cast<size_t>(EmpireId)>=DiplomacyUsage.size()) DiplomacyUsage.resize(static_cast<size_t>(EmpireId)+1);
    return DiplomacyUsage[static_cast<size_t>(EmpireId)];
}

FPaxCampaignDiplomacyUsage FPaxCampaign::GetDiplomacyUsage(int32_t EmpireId) const
{
    if(EmpireId<0 || static_cast<size_t>(EmpireId)>=DiplomacyUsage.size()) return {};
    return DiplomacyUsage[static_cast<size_t>(EmpireId)];
}

void FPaxCampaign::AdvanceAiDiplomacy(int32_t EmpireId)
{
    const auto* Empire=FindEmpire(EmpireId);
    if(!Empire || !Empire->bAI || !State.Setup.bExpandedCatalog) return;
    // The rival uses the same fixed diplomacy commands as the player: raise the next treaty
    // when the value meets its threshold, trade a limited surplus from a trade treaty on, and
    // send gifts otherwise. The rival never declares war on its own.
    for(const auto& Other:State.Empires)
    {
        if(Other.Id==EmpireId) continue;
        auto* Relation=FindRelationEntry(State.Relations,EmpireId,Other.Id);
        if(!Relation)
        {
            FPaxCampaignRelation Fresh;Fresh.EmpireA=std::min(EmpireId,Other.Id);Fresh.EmpireB=std::max(EmpireId,Other.Id);
            State.Relations.push_back(Fresh);Relation=&State.Relations.back();
        }
        // An open own offer waits for the answer (or its countdown): no second action meanwhile.
        if(Relation->PendingFromEmpireId==EmpireId) continue;
        auto Try=[&](int32_t AbilityId,int32_t Amount=0)
        {
            FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=EmpireId;C.DefinitionId=AbilityId;C.X=Other.Id;C.Y=Amount;
            if(!CanAbility(C).Ok()) return false;
            return ExecuteAbility(C,false).Ok();
        };
        const int32_t Level=static_cast<int32_t>(Relation->Level);
        if(Level<static_cast<int32_t>(EPaxCampaignRelation::Federation))
        {
            const EPaxCampaignRelation Next=static_cast<EPaxCampaignRelation>(Level+1);
            const int32_t OfferId=Level==0?8009:Level==1?8010:Level==2?8011:8012;
            if(Relation->Value>=DiplomacyThresholdFor(Next) && Try(OfferId)) continue;
        }
        // Resource trade needs a trade treaty; it trades at most 100 surplus alloys for
        // influence only while influence clearly exceeds alloys, keeping a 50 influence reserve.
        // The rival checks once per minute so the deal stays a deliberate action, not a loop.
        if(Relation->Level>=EPaxCampaignRelation::Trade && Empire->Stock.Influence>Empire->Stock.Alloys+60
            && State.Tick%600==0 && State.Tick>=Empire->AbilityReadyTick)
        {
            const int64_t MaxAmount=std::min<int64_t>({100,Other.Stock.Alloys,Empire->Stock.Influence-5-50,
                static_cast<int64_t>(MaxStock)-Empire->Stock.Alloys,static_cast<int64_t>(MaxStock)-Other.Stock.Influence});
            if(MaxAmount>=10 && Try(8016,static_cast<int32_t>(MaxAmount))) continue;
        }
        // Gifts follow the difficulty cadence (120/60/24 s); the ability cooldown still applies.
        if(Relation->Value<DiplomacyMaxValue && Empire->Stock.Influence>=50 && State.Tick>=Empire->AbilityReadyTick
            && IsAiDecisionTick(State.Tick,AiGoalGiftIntervalFor(GetAiDifficultyFor(EmpireId))))
        {
            if(Try(8021)) continue;
        }
    }
}
