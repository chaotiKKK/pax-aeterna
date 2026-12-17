#pragma once
#include "FPaxCampaign.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace PaxCampaignInternal
{
constexpr int32_t MaxStock = 100000000;
constexpr int32_t MaxId = 1000000000;
constexpr size_t MaxHistoricalParticipants = 65536;
constexpr uint64_t PlanetLandingTicks = FPaxCampaign::PlanetLandingDurationTicks;
constexpr uint64_t OrbitalCounterfireInterval = 30; // 3 simulated seconds at 10 Hz.
constexpr uint64_t PlanetBombardmentCooldown = 40; // 4 simulated seconds at 10 Hz.
inline bool IsShipPresent(const FPaxCampaignShip& Ship)
{ return Ship.Hull > 0 && Ship.TransitTicks == 0; }
inline bool IsFleetRouteCommand(EPaxCampaignCommandKind Kind)
{
    return Kind == EPaxCampaignCommandKind::FleetRouteSet || Kind == EPaxCampaignCommandKind::FleetRouteResume ||
           Kind == EPaxCampaignCommandKind::FleetRouteCancel;
}
inline bool IsLiveEscortPair(const FPaxCampaignShip& Escort,const FPaxCampaignShip& Target)
{
    return Escort.Id!=Target.Id && Escort.BattleId>0 && Escort.BattleId==Target.BattleId
        && Escort.OwnerEmpireId==Target.OwnerEmpireId && Escort.Hull>0 && Target.Hull>0
        && !Escort.bRetreating && !Target.bRetreating;
}
inline void ClearNavigation(FPaxCampaignShip& Ship)
{
    Ship.OrderKind=EPaxCampaignOrderKind::None; Ship.NavigationPlanetId=Ship.AttackTargetShipId=0;
    Ship.NavigationTargetX=Ship.NavigationTargetY=0; Ship.bNavigationArrived=false;
    Ship.bSiegeOrder=false;
    Ship.PlanetLandingCompleteTick=0;
    Ship.EscortTargetShipId=0;
}
inline void InitializeLocalPosition(FPaxCampaignShip& Ship)
{
    const double Angle=(Ship.Id%11)*(2.0*3.14159265358979323846/11.0)+Ship.OwnerEmpireId*.35;
    const double Radius=4400.0+((Ship.Id/11)%3)*1800.0;
    Ship.LocalX=static_cast<int32_t>(std::llround(std::cos(Angle)*Radius));
    Ship.LocalY=static_cast<int32_t>(std::llround(std::sin(Angle)*Radius));
}
inline FPaxCampaignResult Fail(EPaxCampaignError Error, const char* Message) { return {Error, Message}; }
template<class T> const T* Find(const std::vector<T>& Values, int32_t Id)
{ for (const auto& Value : Values) if (Value.Id == Id) return &Value; return nullptr; }
template<class T> T* Find(std::vector<T>& Values, int32_t Id)
{ for (auto& Value : Values) if (Value.Id == Id) return &Value; return nullptr; }
inline bool Contains(const std::vector<int32_t>& Values, int32_t Id)
{ return std::find(Values.begin(), Values.end(), Id) != Values.end(); }
inline bool Affordable(const FPaxCampaignStock& Have, const FPaxCampaignStock& Cost)
{ return Have.Energy >= Cost.Energy && Have.Alloys >= Cost.Alloys && Have.Influence >= Cost.Influence && Have.Research >= Cost.Research; }
inline FPaxCampaignStock ScaleCost(const FPaxCampaignStock& Cost, int32_t Scale)
{ return {Cost.Energy*Scale, Cost.Alloys*Scale, Cost.Influence*Scale, Cost.Research*Scale}; }
inline void Pay(FPaxCampaignStock& Stock, const FPaxCampaignStock& Cost)
{ Stock.Energy-=Cost.Energy; Stock.Alloys-=Cost.Alloys; Stock.Influence-=Cost.Influence; Stock.Research-=Cost.Research; }
inline void Add(FPaxCampaignStock& Stock, const FPaxCampaignStock& Income)
{
    Stock.Energy=static_cast<int32_t>(std::min<int64_t>(MaxStock, static_cast<int64_t>(Stock.Energy)+Income.Energy));
    Stock.Alloys=static_cast<int32_t>(std::min<int64_t>(MaxStock, static_cast<int64_t>(Stock.Alloys)+Income.Alloys));
    Stock.Influence=static_cast<int32_t>(std::min<int64_t>(MaxStock, static_cast<int64_t>(Stock.Influence)+Income.Influence));
    Stock.Research=static_cast<int32_t>(std::min<int64_t>(MaxStock, static_cast<int64_t>(Stock.Research)+Income.Research));
}
inline bool Busy(const FPaxCampaignState& State, int32_t PlanetId)
{ for (const auto& Job : State.Jobs) if (Job.PlanetId == PlanetId) return true; return false; }
inline int32_t Level(const FPaxCampaignPlanet& Planet, int32_t BuildingId)
{ for (const auto& Building : Planet.Buildings) if (Building.TypeId == BuildingId) return Building.Level; return 0; }
inline std::string BuildingFamily(const std::string& Key)
{const auto Position=Key.find_last_of('_');return Position==std::string::npos?Key:Key.substr(0,Position);}
inline int32_t Modifier(const FPaxCampaignRace& Race, int32_t FPaxCampaignTraitDefinition::* Field)
{
    int32_t Result=0;
    for (int32_t Id : Race.TraitIds) if (const auto* Trait=FPaxCampaignCatalog::Trait(Id)) Result+=Trait->*Field;
    return Result;
}
inline FPaxCampaignResult ActiveEmpire(const FPaxCampaign& Game, int32_t EmpireId)
{
    if (!Game.GetState().bActive) return Fail(EPaxCampaignError::Inactive,"Keine aktive Partie.");
    if (!Game.FindEmpire(EmpireId)) return Fail(EPaxCampaignError::UnknownEmpire,"Unbekanntes Reich.");
    return {};
}
inline FPaxCampaignStock RefitCost(FPaxCampaignStock Cost)
{
    Cost.Energy=(Cost.Energy*3+9)/10; Cost.Alloys=(Cost.Alloys*3+9)/10;
    Cost.Influence=(Cost.Influence*3+9)/10; Cost.Research=0; return Cost;
}
inline int32_t ShieldFor(const FPaxCampaignDesign& Design)
{ return static_cast<int32_t>(std::count(Design.ModuleIds.begin(),Design.ModuleIds.end(),4))*80; }
}
