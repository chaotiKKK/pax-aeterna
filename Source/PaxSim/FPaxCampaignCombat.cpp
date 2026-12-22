#include "FPaxCampaign.h"
#include "FPaxCampaignInternal.h"
#include "FPaxTacticBalance.h"
#include <limits>
#include <set>
using namespace PaxCampaignInternal;

namespace
{
FPaxCampaignResult BattleShip(const FPaxCampaign& Game,int32_t EmpireId,int32_t ShipId)
{
    auto Result=ActiveEmpire(Game,EmpireId); if (!Result) return Result;
    const auto* Ship=Game.FindShip(ShipId);
    if (!Ship || Ship->OwnerEmpireId!=EmpireId) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff.");
    const auto* Battle=Game.FindBattle(Ship->BattleId);
    if (Ship->Hull<=0 || !Battle || !Battle->bActive) return Fail(EPaxCampaignError::InvalidTarget,"Dieses Schiff ist in keinem laufenden Gefecht.");
    if (Game.GetState().Setup.FreeTravelVersion==1 && Ship->bRetreating)
        return Fail(EPaxCampaignError::Busy,"Der Rückzug läuft bereits.");
    return {};
}
int64_t DistanceSq(const FPaxCampaignShip& A,const FPaxCampaignShip& B)
{ const int64_t X=A.BattleX-B.BattleX,Y=A.BattleY-B.BattleY; return X*X+Y*Y; }
void MoveToward(FPaxCampaignShip& Ship,int32_t X,int32_t Y,int32_t Speed)
{
    const double DX=X-Ship.BattleX,DY=Y-Ship.BattleY,Length=std::hypot(DX,DY);
    if (Length<=Speed) { Ship.BattleX=X; Ship.BattleY=Y; }
    else { Ship.BattleX+=static_cast<int32_t>(std::llround(DX*Speed/Length)); Ship.BattleY+=static_cast<int32_t>(std::llround(DY*Speed/Length)); }
    Ship.BattleX=std::clamp(Ship.BattleX,-12000,12000); Ship.BattleY=std::clamp(Ship.BattleY,-12000,12000);
}
}
bool FPaxCampaign::IsEscortAssignmentValid(const FPaxCampaignShip& Escort,const FPaxCampaignShip& Target) const
{
    if(State.Setup.EscortVersion!=1 || !IsLiveEscortPair(Escort,Target) || GetEscortPointDefencePercent(Escort)<=0)
        return false;
    const auto* Battle=FindBattle(Escort.BattleId);
    if(!Battle || !Battle->bActive) return false;
    const auto* Current=&Target;
    for(size_t Remaining=State.Ships.size();Current && Remaining;--Remaining)
    {
        if(Current->Id==Escort.Id) return false;
        if(!Current->EscortTargetShipId) return true;
        Current=FindShip(Current->EscortTargetShipId);
    }
    return false;
}

FPaxCampaignResult FPaxCampaign::CanEscortShip(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId,int32_t ExpectedBattleId) const
{
    if(State.Setup.EscortVersion!=1)
        return Fail(EPaxCampaignError::Locked,"Geleitschutz ist in diesem Gefechtsprofil nicht verfügbar.");
    if(const auto Result=BattleShip(*this,EmpireId,ShipId);!Result) return Result;
    const auto* Escort=FindShip(ShipId);
    if(Escort->BattleId!=ExpectedBattleId)
        return Fail(EPaxCampaignError::InvalidTarget,"Der Geleitschutzbefehl gehört zu einem anderen Gefecht.");
    if(!TargetShipId) return {};
    if(GetEscortPointDefencePercent(*Escort)<=0)
        return Fail(EPaxCampaignError::InvalidDesign,"Geleitschutz benötigt eingebaute Punktverteidigung.");
    const auto* Target=FindShip(TargetShipId);
    if(!Target || !IsEscortAssignmentValid(*Escort,*Target))
        return Fail(EPaxCampaignError::InvalidTarget,"Als Schutzziel ein anderes eigenes Schiff im selben Gefecht auswählen. Kreisförmige Zuweisungen sind nicht möglich.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoEscortShip(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId,int32_t ExpectedBattleId)
{
    if(const auto Result=CanEscortShip(EmpireId,ShipId,TargetShipId,ExpectedBattleId);!Result) return Result;
    auto* Escort=Find(State.Ships,ShipId);
    if(TargetShipId)
    {
        ClearNavigation(*Escort);
        Escort->bManualBattleMove=false;
    }
    Escort->EscortTargetShipId=TargetShipId;
    return {EPaxCampaignError::None,{},ShipId};
}

void FPaxCampaign::PruneEscortOrders()
{
    if(State.Setup.EscortVersion!=1) return;
    for(auto& Escort:State.Ships)
    {
        if(!Escort.EscortTargetShipId) continue;
        const auto* Target=FindShip(Escort.EscortTargetShipId);
        const auto* Battle=FindBattle(Escort.BattleId);
        if(!Target || !Battle || !Battle->bActive || !IsLiveEscortPair(Escort,*Target))
            Escort.EscortTargetShipId=0;
    }
}

FPaxCampaignResult FPaxCampaign::DoTactic(int32_t EmpireId,int32_t ShipId,EPaxCampaignTactic Tactic)
{
    auto Result=BattleShip(*this,EmpireId,ShipId); if (!Result) return Result;
    if (Tactic<EPaxCampaignTactic::Hold || Tactic>EPaxCampaignTactic::KeepRange) return Fail(EPaxCampaignError::InvalidTarget,"Unbekannte Taktik.");
    auto* Ship=Find(State.Ships,ShipId);
    if (Tactic==EPaxCampaignTactic::KeepRange)
    {
        if (State.Setup.RangeTacticsVersion!=1)
            return Fail(EPaxCampaignError::Locked,"Distanzhalten ist in diesem Gefechtsprofil nicht verfuegbar.");
        if (GetStandoffWeaponRange(*Ship)<=0)
            return Fail(EPaxCampaignError::InvalidDesign,"Distanzhalten benoetigt eine einsatzbereite Waffe mit begrenzter Reichweite.");
    }
    Ship->EscortTargetShipId=0;
    Ship->Tactic=Tactic;
    Ship->bManualBattleMove=State.Setup.FreeTravelVersion==1 && Tactic==EPaxCampaignTactic::Hold;
    if(Ship->bManualBattleMove)
    {
        Ship->MoveTargetX=Ship->BattleX;
        Ship->MoveTargetY=Ship->BattleY;
        if(State.Setup.RangeTacticsVersion==1)
        {
            const auto CanTrack=[&](const FPaxCampaignShip* Contact)
            {
                return Contact && Contact->Hull>0 && Contact->BattleId==Ship->BattleId
                    && IsHostile(Ship->OwnerEmpireId,Contact->OwnerEmpireId) && CanDetectBattleShip(*Ship,*Contact);
            };
            const int32_t Range=GetStandoffWeaponRange(*Ship);
            if(Range>0)
            {
                const auto* Target=FindShip(Ship->TargetShipId);
                if(!CanTrack(Target))
                {
                    Target=nullptr;
                    int64_t NearestDistance=std::numeric_limits<int64_t>::max();
                    for(const auto Id:FindBattle(Ship->BattleId)->ShipIds)
                    {
                        const auto* Contact=FindShip(Id);
                        if(!CanTrack(Contact))continue;
                        const auto Distance=DistanceSq(*Ship,*Contact);
                        if(!Target || Distance<NearestDistance || (Distance==NearestDistance && Contact->Id<Target->Id))
                        {Target=Contact;NearestDistance=Distance;}
                    }
                }
                if(Target && DistanceSq(*Ship,*Target)>static_cast<int64_t>(Range)*Range)
                {
                    // Set one firing position for this order, rather than recalculating it
                    // every tick and sending the ship back to its starting point.
                    const double DX=Target->BattleX-Ship->BattleX,DY=Target->BattleY-Ship->BattleY;
                    const double Advance=1.-Range*(FPaxTacticBalance().HoldFiringPointPercent/100.0)/std::hypot(DX,DY);
                    Ship->MoveTargetX=Ship->BattleX+static_cast<int32_t>(std::llround(DX*Advance));
                    Ship->MoveTargetY=Ship->BattleY+static_cast<int32_t>(std::llround(DY*Advance));
                }
            }
        }
        ClearNavigation(*Ship);
    }
    return {};
}
FPaxCampaignResult FPaxCampaign::DoTarget(int32_t EmpireId,int32_t ShipId,int32_t TargetShipId)
{
    auto Result=BattleShip(*this,EmpireId,ShipId); if (!Result) return Result;
    auto* Ship=Find(State.Ships,ShipId); const auto* Target=FindShip(TargetShipId);
    if (!Target || Target->Hull<=0 || Target->OwnerEmpireId==EmpireId || Target->BattleId!=Ship->BattleId
        || (State.Setup.bExpandedCatalog && !IsHostile(EmpireId,Target->OwnerEmpireId)))
        return Fail(EPaxCampaignError::InvalidTarget,"Das Ziel muss ein lebender Gegner im selben Gefecht sein.");
    Ship->TargetShipId=TargetShipId;
    if(State.Setup.FreeTravelVersion==1)
    {
        Ship->bManualBattleMove=false;
        ClearNavigation(*Ship);
        Ship->OrderKind=EPaxCampaignOrderKind::Attack;
    }
    if(Ship->OrderKind==EPaxCampaignOrderKind::Attack) Ship->AttackTargetShipId=TargetShipId;
    return {};
}
FPaxCampaignResult FPaxCampaign::DoBattleMove(int32_t EmpireId,int32_t ShipId,int32_t X,int32_t Y)
{
    auto Result=BattleShip(*this,EmpireId,ShipId); if (!Result) return Result;
    if (X<-12000 || X>12000 || Y<-12000 || Y>12000) return Fail(EPaxCampaignError::InvalidTarget,"Bewegungsziel liegt ausserhalb des Gefechts.");
    auto* Ship=Find(State.Ships,ShipId); Ship->MoveTargetX=X; Ship->MoveTargetY=Y; Ship->bManualBattleMove=true; ClearNavigation(*Ship); return {};
}
FPaxCampaignResult FPaxCampaign::DoRetreat(int32_t EmpireId,int32_t ShipId)
{
    auto Result=BattleShip(*this,EmpireId,ShipId); if (!Result) return Result;
    auto* Ship=Find(State.Ships,ShipId);
    if (Ship->bRetreating) return Fail(EPaxCampaignError::Busy,"Rueckzug laeuft bereits.");
    Ship->bRetreating=true; Ship->RetreatTicks=12; Ship->bManualBattleMove=false; ClearNavigation(*Ship);
    PruneEscortOrders();
    return {};
}
int32_t FPaxCampaign::CommandBonusPercent(int32_t EmpireId,int32_t BattleId) const
{
    if (!BattleId) return 0;
    for (const auto& Ship : State.Ships) if (Ship.OwnerEmpireId==EmpireId && Ship.Hull>0 && Ship.BattleId==BattleId && !Ship.bRetreating)
    {
        const auto* Design=FindDesign(Ship.DesignId,Ship.DesignRevision);
        if (Design && Design->HullId==5 && Contains(Design->ModuleIds,7)) return 10;
        if(State.Setup.bExpandedCatalog && Design)
        {
            const auto* Hull=FPaxCampaignCatalog::Hull(Design->HullId);
            if(Hull && (Hull->Tier>=7 || Hull->Role=="Flaggschiff" || Hull->Key=="sh_kommandoschiff"))
                for(int32_t Id:Design->ModuleIds)if(const auto* Module=FPaxCampaignCatalog::Module(Id))
                    if(Module->Kind==EPaxCampaignModuleKind::Command)return 10;
        }
    }
    return 0;
}
void FPaxCampaign::DetectBattles()
{
    for (const auto& System : State.Systems)
    {
        std::vector<int32_t> Waiting; std::set<int32_t> Sides;
        auto Existing=std::find_if(State.Battles.begin(),State.Battles.end(),[&](const FPaxCampaignBattle& B){return B.bActive && B.SystemId==System.Id;});
        for (const auto& Ship : State.Ships) if (Ship.SystemId==System.Id && IsShipPresent(Ship))
        {
            Sides.insert(Ship.OwnerEmpireId); if (!Ship.BattleId) Waiting.push_back(Ship.Id);
        }
        if (Sides.size()<2 || Waiting.empty()) continue;
        if(State.Setup.bExpandedCatalog)
        {
            bool HostilePair=false;for(int32_t A:Sides)for(int32_t B:Sides)if(IsHostile(A,B))HostilePair=true;
            if(!HostilePair)continue;
        }
        if (Existing==State.Battles.end() && State.NextBattleId>=MaxId) continue;
        size_t Participants=0;
        for (const auto& B : State.Battles) Participants+=B.ShipIds.size();
        while (Participants+Waiting.size()>MaxHistoricalParticipants)
        {
            const auto Old=std::find_if(State.Battles.begin(),State.Battles.end(),[](const FPaxCampaignBattle& B){return !B.bActive;});
            if (Old==State.Battles.end()) break;
            Participants-=Old->ShipIds.size(); State.Battles.erase(Old);
        }
        Existing=std::find_if(State.Battles.begin(),State.Battles.end(),[&](const FPaxCampaignBattle& B){return B.bActive && B.SystemId==System.Id;});
        bool Started=false;
        if (Existing==State.Battles.end())
        {
            if (State.Battles.size()>=512)
            {
                const auto Old=std::find_if(State.Battles.begin(),State.Battles.end(),[](const FPaxCampaignBattle& B){return !B.bActive;});
                if (Old==State.Battles.end()) continue;
                State.Battles.erase(Old);
            }
            FPaxCampaignBattle Battle; Battle.Id=State.NextBattleId++; Battle.SystemId=System.Id; Battle.StartedTick=State.Tick;
            State.Battles.push_back(Battle); Existing=State.Battles.end()-1; Started=true;
            StartCombatFeedback(*Existing);
        }
        for (int32_t Id : Waiting)
        {
            auto* Ship=Find(State.Ships,Id); const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
            int32_t Row=0;
            for (int32_t Member : Existing->ShipIds) if (FindShip(Member)->OwnerEmpireId==Ship->OwnerEmpireId) ++Row;
            Existing->ShipIds.push_back(Id); Ship->BattleId=Existing->Id;Ship->ShieldAdaptationPercent=0;
            Ship->BattleX=Ship->OwnerEmpireId==0 ? -5000:5000;
            Ship->BattleY=Row==0 ? 0:std::clamp(((Row+1)/2)*(Row%2 ? 1200:-1200),-11000,11000);
            Ship->MoveTargetX=Ship->BattleX; Ship->MoveTargetY=Ship->BattleY;
            if(Ship->OrderKind==EPaxCampaignOrderKind::Navigate) ClearNavigation(*Ship);
            const auto* OrderedTarget=FindShip(Ship->AttackTargetShipId);
            Ship->TargetShipId=OrderedTarget && OrderedTarget->Hull>0 && OrderedTarget->SystemId==System.Id && !OrderedTarget->TransitTicks ? OrderedTarget->Id:0;
            Ship->CooldownTicks=State.Setup.bExpandedCatalog&&!GetEffectiveStat(Ship->OwnerEmpireId,"vorwarnung",-1)?2:0; Ship->bManualBattleMove=false;
            Ship->bRetreating=Design->HullId==1;
            if(State.Setup.bExpandedCatalog) {
                const auto* Hull=FPaxCampaignCatalog::Hull(Design->HullId);
                const bool Armed=std::any_of(Design->ModuleIds.begin(),Design->ModuleIds.end(),[this](int Id){const auto* M=GetModuleDefinition(Id);return M&&M->Kind==EPaxCampaignModuleKind::Weapon&&M->Family!="bombardement"&&M->Damage>0;});
                if(Hull&&Hull->Role=="Zivil"&&!Armed)Ship->bRetreating=true;
            }
            Ship->RetreatTicks=Ship->bRetreating ? 12:0;
            if(Ship->bRetreating) ClearNavigation(*Ship);
            RecordCombatParticipant(*Existing,*Ship);
        }
        if (Started) Emit(EPaxCampaignEventKind::BattleStarted,-1,Existing->Id,System.Id);
    }
}
void FPaxCampaign::AdvanceBattles()
{
    if(State.Setup.bExpandedCatalog){AdvanceExpandedBattles();return;}
    for (auto& Battle : State.Battles)
    {
        if (!Battle.bActive) continue;
        // Stable ship order, then simultaneous damage: caller tick chunking cannot change initiative.
        for (int32_t Id : Battle.ShipIds)
        {
            auto* Ship=Find(State.Ships,Id);
            if (!Ship || Ship->Hull<=0 || Ship->BattleId!=Battle.Id) continue;
            if (Ship->CooldownTicks>0) --Ship->CooldownTicks;
            if (Ship->bRetreating)
            {
                MoveToward(*Ship,Ship->OwnerEmpireId==0 ? -12000:12000,Ship->BattleY,400);
                if (--Ship->RetreatTicks<=0)
                {
                    int32_t Destination=0;
                    for (const auto& Planet : State.Planets) if (Planet.OwnerEmpireId==Ship->OwnerEmpireId && Planet.SystemId!=Battle.SystemId) { Destination=Planet.SystemId; break; }
                    if (!Destination) for (const auto& System : State.Systems)
                    {
                        if (System.Id==Battle.SystemId) continue;
                        bool Hostile=false;
                        for (const auto& Planet : State.Planets) if (Planet.SystemId==System.Id && Planet.OwnerEmpireId>=0 && Planet.OwnerEmpireId!=Ship->OwnerEmpireId) Hostile=true;
                        for (const auto& Other : State.Ships) if (Other.SystemId==System.Id && Other.Hull>0 && !Other.TransitTicks && Other.OwnerEmpireId!=Ship->OwnerEmpireId) Hostile=true;
                        if (!Hostile) { Destination=System.Id; break; }
                    }
                    if (!Destination) for (const auto& System : State.Systems) if (System.Id!=Battle.SystemId) { Destination=System.Id; break; }
                    RecordCombatDeparture(*Ship,EPaxCampaignBattleEndReason::Retreat);
                    Ship->BattleId=0; Ship->TargetShipId=0; Ship->bRetreating=false; Ship->RetreatTicks=0;
                    Ship->LocalX=Ship->BattleX;Ship->LocalY=Ship->BattleY;ClearNavigation(*Ship);
                    Ship->DestinationSystemId=Destination; Ship->TransitTicks=Ship->TransitTotalTicks=8;
                }
                continue;
            }
            auto* Target=Find(State.Ships,Ship->TargetShipId);
            if (!Target || Target->Hull<=0 || Target->BattleId!=Battle.Id || Target->OwnerEmpireId==Ship->OwnerEmpireId)
            {
                Target=nullptr; int64_t Best=std::numeric_limits<int64_t>::max();
                for (int32_t OtherId : Battle.ShipIds)
                {
                    auto* Other=Find(State.Ships,OtherId);
                    if (!Other || Other->Hull<=0 || Other->BattleId!=Battle.Id || Other->OwnerEmpireId==Ship->OwnerEmpireId) continue;
                    const int64_t Distance=DistanceSq(*Ship,*Other);
                    if (Distance<Best) { Target=Other; Best=Distance; }
                }
                Ship->TargetShipId=Target ? Target->Id:0;
            }
            const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
            int32_t Speed=Ship->Tactic==EPaxCampaignTactic::Breakthrough ? 300 : Ship->Tactic==EPaxCampaignTactic::Shield ? 150:200;
            Speed=Speed*(100+Modifier(FindEmpire(Ship->OwnerEmpireId)->Race,&FPaxCampaignTraitDefinition::SpeedPercent)+(Contains(Design->ModuleIds,9)?25:0))/100;
            if (Ship->bManualBattleMove) MoveToward(*Ship,Ship->MoveTargetX,Ship->MoveTargetY,Speed);
            else if (Target)
            {
                int32_t Range=0;
                for (int32_t ModuleId : Design->ModuleIds) if (const auto* Module=FPaxCampaignCatalog::Module(ModuleId)) Range=std::max(Range,Module->Range);
                if (Contains(Design->ModuleIds,8)) Range=Range*125/100;
                const int32_t Desired=Ship->Tactic==EPaxCampaignTactic::Breakthrough ? Range/2:Range*9/10;
                if (Range>0 && DistanceSq(*Ship,*Target)>static_cast<int64_t>(Desired)*Desired) MoveToward(*Ship,Target->BattleX,Target->BattleY,Speed);
            }
            if (Ship->MaxShield>0 && State.Tick%8==0)
                Ship->Shield=std::min(Ship->MaxShield,Ship->Shield+(Ship->Tactic==EPaxCampaignTactic::Shield ? 6:3));
        }
        std::vector<int32_t> Damage(State.Ships.size(),0);
        struct FRecordedLegacyShot {FPaxCampaignShotRecord Shot;int32_t RawDamage=0;};
        std::vector<FRecordedLegacyShot> Recorded;
        for (int32_t Id : Battle.ShipIds)
        {
            auto* Ship=Find(State.Ships,Id);
            if (!Ship || Ship->Hull<=0 || Ship->BattleId!=Battle.Id || Ship->bRetreating || Ship->CooldownTicks) continue;
            const auto* Target=FindShip(Ship->TargetShipId);
            if (!Target || Target->Hull<=0 || Target->BattleId!=Battle.Id) continue;
            const auto* Design=FindDesign(Ship->DesignId,Ship->DesignRevision);
            int32_t Total=0,Cooldown=0;
            const size_t FirstRecorded=Recorded.size();
            for (size_t Slot=0;Slot<Design->ModuleIds.size();++Slot)
            {
                const int32_t ModuleId=Design->ModuleIds[Slot];
                const auto* Module=FPaxCampaignCatalog::Module(ModuleId); if (Module->Kind!=EPaxCampaignModuleKind::Weapon) continue;
                const int32_t Range=Module->Range*(Contains(Design->ModuleIds,8)?125:100)/100;
                if (DistanceSq(*Ship,*Target)<=static_cast<int64_t>(Range)*Range) {
                    Total+=Module->Damage; Cooldown=std::max(Cooldown,Module->CooldownTicks);
                    if(State.Setup.CombatFeedbackVersion==1&&Module->Damage>0){FPaxCampaignShotRecord R;R.BattleId=Battle.Id;R.SourceShipId=Ship->Id;R.SourceEmpireId=Ship->OwnerEmpireId;R.TargetShipId=Target->Id;R.TargetEmpireId=Target->OwnerEmpireId;R.WeaponModuleId=ModuleId;R.SlotIndex=static_cast<int32_t>(Slot);R.SourceX=Ship->BattleX;R.SourceY=Ship->BattleY;R.TargetX=Target->BattleX;R.TargetY=Target->BattleY;R.bHit=true;Recorded.push_back({R,Module->Damage});}
                }
            }
            if (!Total) continue;
            int32_t Bonus=Modifier(FindEmpire(Ship->OwnerEmpireId)->Race,&FPaxCampaignTraitDefinition::AttackPercent)+CommandBonusPercent(Ship->OwnerEmpireId,Battle.Id);
            Bonus+=Ship->Tactic==EPaxCampaignTactic::Breakthrough ? 20:Ship->Tactic==EPaxCampaignTactic::Shield ? -20:0;
            const int32_t RawTotal=Total;Total=std::max(1,Total*(100+Bonus)/100); Ship->CooldownTicks=Cooldown;
            int64_t Prefix=0,Prior=0;
            for(size_t N=FirstRecorded;N<Recorded.size();++N){Prefix+=Recorded[N].RawDamage;const int64_t Portion=Prefix*Total/RawTotal;Recorded[N].RawDamage=static_cast<int32_t>(Portion-Prior);Prior=Portion;}
            const size_t Index=static_cast<size_t>(Target-State.Ships.data()); Damage[Index]+=Total;
        }
        for (size_t I=0; I<State.Ships.size(); ++I)
        {
            auto& Ship=State.Ships[I]; if (!Damage[I] || Ship.Hull<=0) continue;
            int32_t Remaining=Damage[I]; const int32_t Absorbed=std::min(Ship.Shield,Remaining); Ship.Shield-=Absorbed; Remaining-=Absorbed;
            const auto* Design=FindDesign(Ship.DesignId,Ship.DesignRevision);
            const int32_t Armour=std::min(50,static_cast<int32_t>(std::count(Design->ModuleIds.begin(),Design->ModuleIds.end(),5))*20);
            if(State.Setup.CombatFeedbackVersion==1)
            {
                int64_t Prefix=0,PriorShield=0,PriorHull=0;
                for(auto& Entry:Recorded)if(Entry.Shot.TargetShipId==Ship.Id)
                {
                    Prefix+=Entry.RawDamage;const int64_t ShieldNow=std::min<int64_t>(Ship.Shield+Absorbed,Prefix);
                    const int64_t HullNow=std::min<int64_t>(Ship.Hull,std::max<int64_t>(0,Prefix-(Ship.Shield+Absorbed))*(100-Armour)/100);
                    Entry.Shot.ShieldDamage=static_cast<int32_t>(ShieldNow-PriorShield);Entry.Shot.HullDamage=static_cast<int32_t>(HullNow-PriorHull);
                    RecordCombatShot(Entry.Shot);PriorShield=ShieldNow;PriorHull=HullNow;
                }
            }
            Ship.Hull=std::max(0,Ship.Hull-Remaining*(100-Armour)/100);
            if (Ship.Hull==0)
            {
                RecordCombatDeparture(Ship,EPaxCampaignBattleEndReason::Destruction);
                Ship.BattleId=0; Ship.TargetShipId=0; Ship.bRetreating=false; Ship.RetreatTicks=0;
                ClearNavigation(Ship);
                Emit(EPaxCampaignEventKind::ShipDestroyed,Ship.OwnerEmpireId,Ship.Id,Battle.SystemId);
                if (Design->HullId==5) Emit(EPaxCampaignEventKind::FlagshipLost,Ship.OwnerEmpireId,Ship.Id,Battle.SystemId);
            }
        }
        std::set<int32_t> Sides;
        for(int32_t Id:Battle.ShipIds) if(auto* Ship=Find(State.Ships,Id)) if(Ship->BattleId==Battle.Id && Ship->Hull>0)
            {Ship->LocalX=Ship->BattleX;Ship->LocalY=Ship->BattleY;}
        for (int32_t Id : Battle.ShipIds) if (const auto* Ship=FindShip(Id)) if (Ship->Hull>0 && Ship->BattleId==Battle.Id) Sides.insert(Ship->OwnerEmpireId);
        if (Sides.size()<=1)
        {
            Battle.bActive=false; Battle.WinnerEmpireId=Sides.empty() ? -1:*Sides.begin();
            FinishCombatFeedback(Battle);
            for (int32_t Id : Battle.ShipIds) if (auto* Ship=Find(State.Ships,Id)) if (Ship->BattleId==Battle.Id)
                { Ship->BattleId=0; Ship->TargetShipId=0; Ship->bManualBattleMove=false; Ship->bRetreating=false; Ship->RetreatTicks=0; }
            Emit(EPaxCampaignEventKind::BattleEnded,Battle.WinnerEmpireId,Battle.Id,Battle.SystemId);
        }
        if(Battle.bActive && State.Tick>=Battle.StartedTick
            && State.Tick-Battle.StartedTick>=MaxBattleDurationTicks)
        { EndBattleByTimeout(Battle); }
    }
}
