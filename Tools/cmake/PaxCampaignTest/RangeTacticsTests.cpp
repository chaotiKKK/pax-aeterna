#include "FPaxCampaign.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#define CHECK(Condition) do { if (!(Condition)) throw std::runtime_error(#Condition); } while (false)

namespace
{
FPaxCampaign Encounter(bool RangeTactics)
{
    FPaxCampaignSetup Setup;
    Setup.PlayerRace.PresetId = 2;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = RangeTactics ? 1 : 0;
    FPaxCampaign Game;
    CHECK(Game.NewGame(Setup));
    CHECK(Game.SetEmpireAI(1, false));
    CHECK(Game.DoMove(0, 1, 4));
    CHECK(Game.DoMove(1, 3, 4));
    Game.AdvanceTicks(std::max(Game.FindShip(1)->TransitTicks, Game.FindShip(3)->TransitTicks));
    CHECK(Game.FindShip(1)->BattleId > 0 && Game.FindShip(1)->BattleId == Game.FindShip(3)->BattleId);
    return Game;
}

FPaxCampaignShip& Ship(FPaxCampaign& Game, int32_t Id)
{
    return const_cast<FPaxCampaignShip&>(*Game.FindShip(Id));
}

int32_t WeaponRange(const FPaxCampaign& Game)
{
    const auto* Ship = Game.FindShip(1);
    const auto* Design = Game.FindDesign(Ship->DesignId, Ship->DesignRevision);
    CHECK(Design);
    const auto Range = Game.GetDesignWeaponProfile(*Design).MaximumRange;
    CHECK(Range > 0 && Range < 8000);
    return Range;
}

void Pose(FPaxCampaign& Game, int32_t OwnX, int32_t RivalX)
{
    Ship(Game, 1).BattleX = OwnX;
    Ship(Game, 3).BattleX = RivalX;
    for (int32_t Id : {1, 3})
    {
        auto& Current = Ship(Game, Id);
        Current.BattleY = 0;
        // Isolate the first movement ticks from weapon damage.
        Current.CooldownTicks = 100;
    }
    CHECK(Game.DoTactic(1, 3, EPaxCampaignTactic::Hold));
}

FPaxCampaignCommand Standoff(int32_t Id = 1)
{
    FPaxCampaignCommand Out;
    Out.Kind = EPaxCampaignCommandKind::Tactic;
    Out.ShipId = Id;
    Out.Tactic = EPaxCampaignTactic::KeepRange;
    return Out;
}

FPaxCampaign Restore(const FPaxCampaign& Game, int32_t Format)
{
    (void)Format;
    const auto Bytes = Game.Serialize();
    CHECK(Bytes.at(8) == FPaxCampaign::CombatTelemetryFormatVersion);
    FPaxCampaign Out;
    CHECK(FPaxCampaign::Deserialize(Bytes, Out));
    CHECK(Out.Serialize() == Bytes);
    return Out;
}

void DistinctMotionAndCounter()
{
    auto Arena = Encounter(true);
    const auto Range = WeaponRange(Arena);

    auto Near = Arena;
    Pose(Near, -Range/4, 0);
    const auto Close = Near.FindShip(1)->BattleX;
    const auto Before = Near.StateHash();
    CHECK(Near.CanCommand(Standoff()));
    CHECK(Near.StateHash() == Before);
    CHECK(Near.ApplyCommand(Standoff()));
    CHECK(Near.FindShip(2)->Tactic == Arena.FindShip(2)->Tactic);
    CHECK(Near.FindShip(3)->Tactic == EPaxCampaignTactic::Hold);
    Near.AdvanceTicks(1);
    CHECK(Near.FindShip(1)->BattleX < Close);

    auto Far = Arena;
    Pose(Far, -6*Range/5, 0);
    const auto Distant = Far.FindShip(1)->BattleX;
    CHECK(Far.ApplyCommand(Standoff()));
    Far.AdvanceTicks(1);
    CHECK(Far.FindShip(1)->BattleX > Distant);

    auto Band = Arena;
    Pose(Band, -4*Range/5, 0);
    const auto Within = Band.FindShip(1)->BattleX;
    CHECK(Band.ApplyCommand(Standoff()));
    Band.AdvanceTicks(4);
    CHECK(Band.FindShip(1)->BattleX == Within);

    auto Vorstoss = Arena;
    Pose(Vorstoss, -2*Range/3, 0);
    CHECK(Vorstoss.ApplyCommand(Standoff()));
    CHECK(Vorstoss.DoTactic(1, 3, EPaxCampaignTactic::Breakthrough));
    const int32_t BeforeDistance = std::abs(Vorstoss.FindShip(3)->BattleX - Vorstoss.FindShip(1)->BattleX);
    Vorstoss.AdvanceTicks(1);
    const int32_t AfterDistance = std::abs(Vorstoss.FindShip(3)->BattleX - Vorstoss.FindShip(1)->BattleX);
    if(!(AfterDistance < BeforeDistance))throw std::runtime_error("Breakthrough distance before="+std::to_string(BeforeDistance)+" after="+std::to_string(AfterDistance)+" ownX="+std::to_string(Vorstoss.FindShip(1)->BattleX)+" foeX="+std::to_string(Vorstoss.FindShip(3)->BattleX)+" ownTactic="+std::to_string(int(Vorstoss.FindShip(1)->Tactic))+" foeTactic="+std::to_string(int(Vorstoss.FindShip(3)->Tactic)));
    CHECK(AfterDistance < BeforeDistance);

    auto Edge = Arena;
    Pose(Edge, -12000, -12000+Range/4);
    CHECK(Edge.ApplyCommand(Standoff()));
    Edge.AdvanceTicks(1);
    CHECK(Edge.FindShip(1)->BattleX == -12000);
}

void ReversibleAndSaveable()
{
    auto Game = Encounter(true);
    const auto Range = WeaponRange(Game);
    Pose(Game, -Range/3, 0);
    CHECK(Game.ApplyCommand(Standoff()));
    auto Peer = Restore(Game, 10);
    CHECK(Peer.FindShip(1)->Tactic == EPaxCampaignTactic::KeepRange);
    Game.AdvanceTicks(6);
    Peer.AdvanceTicks(2);
    Peer.AdvanceTicks(4);
    CHECK(Game.StateHash() == Peer.StateHash());

    const auto Before = Game.FindShip(1)->BattleX;
    const int32_t CurrentBattle = Game.FindShip(1)->BattleId;
    CHECK(Game.DoBattleMove(0, 1, Before + 100, 0));
    Game.AdvanceTicks(1);
    CHECK(Game.FindShip(1)->BattleX > Before);
    CHECK(Game.FindShip(1)->Tactic == EPaxCampaignTactic::KeepRange);
    CHECK(Game.DoTarget(0, 1, 3));
    CHECK(!Game.FindShip(1)->bManualBattleMove);
    CHECK(Game.FindShip(1)->Tactic == EPaxCampaignTactic::KeepRange);

    CHECK(Game.DoTactic(0, 1, EPaxCampaignTactic::Hold));
    const auto Held = Game.FindShip(1)->BattleX;
    Game.AdvanceTicks(4);
    CHECK(Game.FindShip(1)->BattleX == Held && Game.FindShip(1)->BattleId == CurrentBattle);
    CHECK(Game.FindShip(1)->Tactic == EPaxCampaignTactic::Hold);
}

void WaypointAndHoldObeyTheirPositions()
{
    auto Game=Encounter(true);
    auto& Own=Ship(Game,1);
    auto& Rival=Ship(Game,3);
    const auto Range=WeaponRange(Game);
    Own.BattleX=-std::min(12000,Range*2);Own.BattleY=0;Own.CooldownTicks=100;
    Rival.BattleX=0;Rival.BattleY=0;Rival.DisabledUntilTick=Game.GetState().Tick+100;
    CHECK(Game.DoTarget(0,1,3));
    const auto X=Own.BattleX;
    CHECK(Game.DoBattleMove(0,1,X,900));
    auto Reloaded=Restore(Game,FPaxCampaign::CombatTelemetryFormatVersion);
    Game.AdvanceTicks(1);
    Reloaded.AdvanceTicks(1);
    CHECK(Game.StateHash()==Reloaded.StateHash());
    CHECK(Own.BattleX==X && Own.BattleY>0 && Own.BattleY<900);
    CHECK(Own.MoveTargetX==X && Own.MoveTargetY==900 && Own.bManualBattleMove);
    // A manual destination is always reached before the Hold fire control adjusts the point.
    bool bReachedWaypoint=false;
    for(int Tick=0;Tick<15 && !bReachedWaypoint;++Tick)
    {
        Game.AdvanceTicks(1);
        bReachedWaypoint=Own.BattleX==X && Own.BattleY==900 && Own.bManualBattleMove;
    }
    CHECK(bReachedWaypoint);
    // With the target out of weapon range, Hold establishes a firing point at 90 % of the range.
    Game.AdvanceTicks(1);
    CHECK(Own.Tactic==EPaxCampaignTactic::Hold && Own.bManualBattleMove);
    CHECK(Own.MoveTargetX!=X || Own.MoveTargetY!=900);
    Game.AdvanceTicks(19);
    const int64_t DX=static_cast<int64_t>(Rival.BattleX)-Own.BattleX;
    const int64_t DY=static_cast<int64_t>(Rival.BattleY)-Own.BattleY;
    const int64_t DistanceSq=DX*DX+DY*DY;
    CHECK(Own.BattleX==Own.MoveTargetX && Own.BattleY==Own.MoveTargetY && Own.bManualBattleMove);
    CHECK(DistanceSq<=static_cast<int64_t>(Range)*Range && DistanceSq>=static_cast<int64_t>(Range*8/10)*Range*8/10);
    // Hold keeps the firing point while the target stays in range.
    const int32_t HeldX=Own.BattleX;
    Game.AdvanceTicks(4);
    CHECK(Own.BattleX==HeldX && Own.BattleY==Own.MoveTargetY && Own.bManualBattleMove);
    // A target that leaves weapon range makes Hold establish a new firing point toward it.
    Rival.BattleX=std::min(12000,Range*2);
    Game.AdvanceTicks(1);
    const int64_t NewDX=static_cast<int64_t>(Rival.BattleX)-Own.MoveTargetX;
    const int64_t NewDY=static_cast<int64_t>(Rival.BattleY)-Own.MoveTargetY;
    CHECK(Own.MoveTargetX>HeldX && Own.bManualBattleMove && NewDX*NewDX+NewDY*NewDY<=static_cast<int64_t>(Range)*Range);
    Game.AdvanceTicks(2);
    CHECK(Own.BattleX>HeldX);
}

void GunsEngageAReachableContactWithoutChangingTheAttackOrder()
{
    auto Game=Encounter(true);
    auto& Own=Ship(Game,1);
    auto& Priority=Ship(Game,3);
    auto& Near=Ship(Game,4);
    Near.SystemId=Own.SystemId;
    Own.CooldownTicks=100;
    Priority.DisabledUntilTick=Near.DisabledUntilTick=Game.GetState().Tick+100;
    Game.AdvanceTicks(1);
    CHECK(Near.BattleId==Own.BattleId && Priority.BattleId==Own.BattleId);
    const auto Reach=Game.GetBattleWeaponReach(Own);
    CHECK(Reach>0 && Reach<8000);
    Own.BattleX=-6000;Own.BattleY=Priority.BattleY=Near.BattleY=0;
    Priority.BattleX=Own.BattleX+Reach+1500;
    Near.BattleX=Own.BattleX+Reach/3;
    Priority.bCloaked=false;Near.bCloaked=false;
    CHECK(Game.DoTarget(0,1,3));
    const auto FiredAt=[&](int32_t Target)
    {
        const auto& Shots=Game.GetCombatShotJournal();
        return std::any_of(Shots.begin(),Shots.end(),[&](const auto& Shot)
        {
            return Shot.SourceShipId==1 && Shot.TargetShipId==Target && Shot.FireTick==Game.GetState().Tick;
        });
    };
    Own.CooldownTicks=0;
    Game.AdvanceTicks(1);
    CHECK(FiredAt(4) && !FiredAt(3));
    CHECK(Own.AttackTargetShipId==3 && Own.TargetShipId==3 && Own.CooldownTicks>0);

    Priority.BattleX=Own.BattleX+Reach/2;
    Own.CooldownTicks=0;
    auto Reloaded=Restore(Game,FPaxCampaign::CombatTelemetryFormatVersion);
    Game.AdvanceTicks(1);
    Reloaded.AdvanceTicks(1);
    CHECK(FiredAt(3));
    CHECK(Own.AttackTargetShipId==3 && Game.StateHash()==Reloaded.StateHash());
}

void ExplicitAttackReacquiresLostContact()
{
    auto Game = Encounter(true);
    auto& Ordered = Ship(Game, 1);
    auto& Primary = Ship(Game, 3);
    auto& Fallback = Ship(Game, 4);
    Fallback.SystemId = Ordered.SystemId;
    const auto DisabledUntil = Game.GetState().Tick + 100;
    Primary.DisabledUntilTick = Fallback.DisabledUntilTick = DisabledUntil;
    Ordered.CooldownTicks = 100;
    Game.AdvanceTicks(1);
    CHECK(Fallback.BattleId == Ordered.BattleId && Primary.BattleId == Ordered.BattleId);

    const auto Close = std::max(1, std::min(WeaponRange(Game), Game.GetShipSensorRange(1, 3)) / 4);
    Ordered.BattleX = -9000;
    Ordered.BattleY = Primary.BattleY = Fallback.BattleY = 0;
    Primary.BattleX = 0;
    Primary.bCloaked = true;
    Fallback.BattleX = Ordered.BattleX + Close;
    CHECK(Game.GetShipSensorRange(1, 3) < Primary.BattleX - Ordered.BattleX);
    CHECK(!Game.CanDetectBattleShip(Ordered, Primary));
    CHECK(Game.CanDetectBattleShip(Ordered, Fallback));

    FPaxCampaignCommand Focus;
    Focus.Kind = EPaxCampaignCommandKind::Attack;
    Focus.ShipIds = {1};
    Focus.TargetShipId = 3;
    CHECK(Game.CanCommand(Focus) && Game.ApplyCommand(Focus));
    CHECK(Game.FindShip(1)->AttackTargetShipId == 3 && Game.FindShip(1)->TargetShipId == 3);

    auto CheckSalvos = [](const FPaxCampaign& Campaign, uint64_t Before, int32_t ExpectedTarget)
    {
        bool Fired = false;
        for (const auto& Shot : Campaign.GetCombatShotJournal())
        {
            if (Shot.Sequence <= Before || Shot.SourceShipId != 1) { continue; }
            CHECK(Shot.TargetShipId == ExpectedTarget);
            Fired = true;
        }
        CHECK(Fired);
    };

    const auto BeforeLoss = Game.GetLastCombatShotSequence();
    Ship(Game, 1).CooldownTicks = 0;
    Game.AdvanceTicks(1);
    CHECK(Game.FindShip(1)->TargetShipId == 4 && Game.FindShip(1)->AttackTargetShipId == 3);
    CheckSalvos(Game, BeforeLoss, 4);
    CHECK(Game.FindShip(4)->Hull > 0 && Game.FindShip(4)->BattleId == Game.FindShip(1)->BattleId);
    CHECK(Game.FindShip(3)->bCloaked);

    auto Peer = Restore(Game, 10);
    const auto BeforeReturn = Game.GetLastCombatShotSequence();
    for (FPaxCampaign* Run : {&Game, &Peer})
    {
        // Bring the still-cloaked primary into sensor range without removing
        // the visible fallback. The original Attack order is the only input.
        Ship(*Run, 3).BattleX = Ship(*Run, 1).BattleX + Close * 2;
        Ship(*Run, 1).CooldownTicks = 0;
        CHECK(Run->CanDetectBattleShip(*Run->FindShip(1), *Run->FindShip(3)));
        Run->AdvanceTicks(1);
        CHECK(Run->FindShip(1)->TargetShipId == 3);
        CheckSalvos(*Run, BeforeReturn, 3);
    }
    CHECK(Game.StateHash() == Peer.StateHash());
}

void CloakAndOldProfiles()
{
    auto Game = Encounter(true);
    Pose(Game, -9000, 0);
    Ship(Game, 3).bCloaked = true;
    CHECK(Game.GetShipSensorRange(1, 3) < 9000);
    CHECK(Game.ApplyCommand(Standoff()));
    Game.AdvanceTicks(1);
    CHECK(Game.FindShip(1)->BattleX > -9000);
    CHECK(Game.FindShip(1)->TargetShipId == 0);

    const auto Old = Encounter(false);
    auto Reading = Restore(Old, 9);
    const auto LegacyHash = Reading.StateHash();
    CHECK(!Reading.ApplyCommand(Standoff()));
    CHECK(Reading.StateHash() == LegacyHash);
    CHECK(Reading.EnableRangeTactics());
    CHECK(Reading.GetState().Setup.RangeTacticsVersion == 1);
    CHECK(Reading.GetState().Tick == Old.GetState().Tick);
    CHECK(Reading.FindShip(1)->BattleId == Old.FindShip(1)->BattleId);
    CHECK(Reading.FindShip(3)->Hull == Old.FindShip(3)->Hull);
    auto Upgraded = Restore(Reading, 10);
    const auto NewHash = Upgraded.StateHash();
    CHECK(Upgraded.EnableRangeTactics());
    CHECK(Upgraded.StateHash() == NewHash);
    CHECK(!Upgraded.ApplyCommand(Standoff(3)));
    CHECK(!Upgraded.ApplyCommand(Standoff(2)));
    auto Group = Standoff();
    Group.ShipIds = {1};
    CHECK(!Upgraded.CanCommand(Group) && !Upgraded.ApplyCommand(Group));
    CHECK(Upgraded.StateHash() == NewHash);
    CHECK(Upgraded.ApplyCommand(Standoff()));
}
void GrantTechnology(FPaxCampaign& Game, int32_t EmpireId, int32_t Id)
{
    if (Game.HasTech(EmpireId, Id)) return;
    const auto* Tech = FPaxResearchCatalog::Tech(Id);
    CHECK(Tech);
    for (const auto Required : Tech->Prerequisites) GrantTechnology(Game, EmpireId, Required);
    auto& Empire = const_cast<FPaxCampaignEmpire&>(*Game.FindEmpire(EmpireId));
    Empire.CompletedTechIds.push_back(Id);
    Game.InvalidateDerivedStats();
}

void FitTestModule(FPaxCampaign& Game, int32_t ShipId, int32_t HullId, int32_t TechId)
{
    auto& Unit = Ship(Game, ShipId);
    const int32_t EmpireId = Unit.OwnerEmpireId;
    GrantTechnology(Game, EmpireId, TechId);
    const auto Design = Game.DoDesign(EmpireId, "Geleitschutz-Test", HullId, 11071, {20000+TechId});
    if (!Design) throw std::runtime_error(Design.Message);
    Unit.DesignId = Design.EntityId;
    Unit.DesignRevision = Design.Revision;
    const auto* Resolved = Game.FindDesign(Unit.DesignId, Unit.DesignRevision);
    CHECK(Resolved);
    Unit.MaxHull = Unit.Hull = Game.GetDesignHull(*Resolved);
    Unit.MaxShield = Unit.Shield = Game.GetDesignShield(*Resolved);
}

FPaxCampaign EscortEncounter(int32_t WeaponTech = 1230, bool EnableEscort = true)
{
    auto Game = Encounter(true);
    if (EnableEscort) CHECK(Game.EnableEscort());
    const int32_t EnemyHull = Game.FindDesign(Game.FindShip(3)->DesignId)->HullId;
    const int32_t PlayerHull = Game.FindDesign(Game.FindShip(1)->DesignId)->HullId;
    FitTestModule(Game, 1, PlayerHull, WeaponTech);
    FitTestModule(Game, 4, EnemyHull, 1147);
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    const int32_t ExtraEscortId = State.NextShipId++;
    auto ExtraEscort = Ship(Game, 4);
    ExtraEscort.Id = ExtraEscortId;
    ExtraEscort.SystemId = Game.FindShip(3)->SystemId;
    State.Ships.push_back(ExtraEscort);
    Ship(Game, 1).CooldownTicks = Ship(Game, 3).CooldownTicks = Ship(Game, 4).CooldownTicks = 1000;
    Ship(Game, ExtraEscortId).CooldownTicks = 1000;
    CHECK(Game.DoMove(1, 4, Game.FindShip(3)->SystemId));
    Game.AdvanceTicks(static_cast<uint32_t>(Game.FindShip(4)->TransitTicks));
    const auto Battle = Game.FindShip(3)->BattleId;
    CHECK(Battle > 0 && Game.FindShip(4)->BattleId == Battle && Game.FindShip(ExtraEscortId)->BattleId == Battle);
    for (const auto& Pose : {std::pair{1,-1000}, std::pair{3,0}, std::pair{4,800}, std::pair{ExtraEscortId,800}})
    {
        Ship(Game, Pose.first).BattleX = Pose.second;
        Ship(Game, Pose.first).BattleY = 0;
        const int32_t Owner = Game.FindShip(Pose.first)->OwnerEmpireId;
        CHECK(Game.DoTactic(Owner, Pose.first, EPaxCampaignTactic::Hold));
    }
    CHECK(Game.ValidateState());
    return Game;
}

FPaxCampaignCommand EscortOrder(const FPaxCampaign& Game, int32_t TargetId = 3, int32_t EscortId = 4)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::EscortShip;
    Command.EmpireId = 1;
    Command.ShipId = EscortId;
    Command.TargetShipId = TargetId;
    Command.DefinitionId = Game.FindShip(EscortId)->BattleId;
    return Command;
}

void EscortFollowsAndCanBeOverridden()
{
    auto Game = EscortEncounter();
    auto Command = EscortOrder(Game);
    const auto BeforeOrder = Game.StateHash();
    CHECK(Game.CanCommand(Command));
    CHECK(Game.StateHash() == BeforeOrder);
    auto Bad = Command;
    ++Bad.DefinitionId;
    CHECK(!Game.CanCommand(Bad) && !Game.ApplyCommand(Bad));
    Bad = Command;
    Bad.EmpireId = 0;
    CHECK(!Game.CanCommand(Bad) && !Game.ApplyCommand(Bad));
    Bad = Command;
    Bad.ShipIds = {4};
    CHECK(!Game.CanCommand(Bad) && !Game.ApplyCommand(Bad));
    Bad = Command;
    Bad.TargetShipId = 1;
    CHECK(!Game.ApplyCommand(Bad));
    Bad.TargetShipId = 4;
    CHECK(!Game.ApplyCommand(Bad));
    Bad = EscortOrder(Game, 4, 3);
    CHECK(!Game.ApplyCommand(Bad)); // No point-defence module on the protected ship.
    CHECK(Game.StateHash() == BeforeOrder);

    CHECK(Game.ApplyCommand(Command));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 3);
    CHECK(Game.FindShip(4)->TargetShipId != 3 && !Game.FindShip(4)->bManualBattleMove);
    CHECK(Game.GetEscortProtectionPercent(*Game.FindShip(4), *Game.FindShip(3)) == 25);
    auto Peer = Restore(Game, 11);
    CHECK(Peer.FindShip(4)->EscortTargetShipId == 3);
    for (auto* Run : {&Game, &Peer})
    {
        CHECK(Run->DoBattleMove(1, 3, -1800, 0));
        Run->AdvanceTicks(10);
        CHECK(Run->FindShip(4)->BattleX < 800);
        CHECK(Run->FindShip(4)->EscortTargetShipId == 3);
    }
    CHECK(Game.StateHash() == Peer.StateHash());

    auto Cancel = EscortOrder(Game, 0);
    CHECK(Game.ApplyCommand(Cancel));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 0);
    CHECK(Game.ApplyCommand(Command));
    CHECK(Game.DoBattleMove(1, 4, 500, 100));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 0 && Game.FindShip(4)->bManualBattleMove);
    CHECK(Game.ApplyCommand(Command));
    CHECK(Game.DoTarget(1, 4, 1));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 0 && Game.FindShip(4)->TargetShipId == 1);
    CHECK(Game.ApplyCommand(Command));
    CHECK(Game.DoTactic(1, 4, EPaxCampaignTactic::Shield));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 0 && Game.FindShip(4)->Tactic == EPaxCampaignTactic::Shield);

    const int32_t EnemyHull = Game.FindDesign(Game.FindShip(3)->DesignId)->HullId;
    FitTestModule(Game, 3, EnemyHull, 1147);
    CHECK(Game.ApplyCommand(Command));
    CHECK(!Game.ApplyCommand(EscortOrder(Game, 4, 3)));
    auto Corrupt = Game;
    FPaxCampaign Rejected;
    Ship(Corrupt, 3).EscortTargetShipId = 4;
    Ship(Corrupt, 3).bManualBattleMove = false;
    CHECK(FPaxCampaign::Deserialize(Corrupt.Serialize(), Rejected).Error == EPaxCampaignError::CorruptData);
    Corrupt = Game;
    Ship(Corrupt, 4).bManualBattleMove = true;
    CHECK(FPaxCampaign::Deserialize(Corrupt.Serialize(), Rejected).Error == EPaxCampaignError::CorruptData);
    Corrupt = Game;
    Ship(Corrupt, 4).OrderKind = EPaxCampaignOrderKind::Attack;
    Ship(Corrupt, 4).AttackTargetShipId = 1;
    CHECK(FPaxCampaign::Deserialize(Corrupt.Serialize(), Rejected).Error == EPaxCampaignError::CorruptData);

    auto OutgoingRetreat = Game;
    CHECK(OutgoingRetreat.DoRetreat(1, 4));
    CHECK(OutgoingRetreat.FindShip(4)->EscortTargetShipId == 0 && OutgoingRetreat.FindShip(4)->bRetreating);
    CHECK(Game.DoRetreat(1, 3));
    CHECK(Game.FindShip(4)->EscortTargetShipId == 0 && Game.FindShip(3)->bRetreating);
    CHECK(Game.ValidateState());
}

std::vector<int32_t> Volley(FPaxCampaign Game)
{
    const uint64_t Before = Game.GetLastCombatShotSequence();
    CHECK(Game.DoTarget(0, 1, 3));
    Ship(Game, 1).CooldownTicks = 0;
    Game.AdvanceTicks(1);
    std::vector<int32_t> Salvos;
    for (const auto& Shot : Game.GetCombatShotJournal())
    {
        if (Shot.Sequence <= Before || Shot.SourceShipId != 1 || Shot.TargetShipId != 3) continue;
        Salvos.push_back(Shot.bIntercepted ? -1 : Shot.HullDamage + Shot.ShieldDamage);
    }
    CHECK(!Salvos.empty());
    return Salvos;
}

void EscortCoverageInteractsWithActualWeaponSalvos()
{
    auto Torpedo = EscortEncounter();
    const int32_t ExtraEscortId = Torpedo.GetState().NextShipId - 1;
    bool Intercepted = false;
    for (int I = 0; I < 64; ++I)
    {
        auto Near = Torpedo;
        CHECK(Near.ApplyCommand(EscortOrder(Near)));
        const auto Covered = Volley(Near);
        const auto Uncovered = Volley(Torpedo);
        if (Covered != Uncovered)
        {
            CHECK(std::find(Covered.begin(), Covered.end(), -1) != Covered.end());
            CHECK(std::find(Uncovered.begin(), Uncovered.end(), -1) == Uncovered.end());
            auto Far = Near;
            Ship(Far, 4).BattleX = 4500;
            CHECK(Volley(Far) == Uncovered);
            auto Disabled = Near;
            Ship(Disabled, 4).DisabledUntilTick = Disabled.GetState().Tick+10;
            CHECK(Volley(Disabled) == Uncovered);
            auto TwoEscorts = Near;
            CHECK(TwoEscorts.ApplyCommand(EscortOrder(TwoEscorts, 3, ExtraEscortId)));
            CHECK(Volley(TwoEscorts) == Covered);
            Intercepted = true;
        }
        Torpedo.AdvanceTicks(1);
    }
    CHECK(Intercepted);

    auto Kinetic = EscortEncounter(1200);
    auto Guarded = Kinetic;
    CHECK(Guarded.ApplyCommand(EscortOrder(Guarded)));
    CHECK(Volley(Kinetic) == Volley(Guarded));

    auto Legacy = EscortEncounter(1230, false);
    const auto ClassicWire = EscortOrder(Legacy);
    const auto LegacyHash = Legacy.StateHash();
    CHECK(!Legacy.CanCommand(ClassicWire) && !Legacy.ApplyCommand(ClassicWire));
    CHECK(Legacy.StateHash() == LegacyHash);
    CHECK(Restore(Legacy, 10).StateHash() == LegacyHash);
}

}

int main()
{
    try
    {
        DistinctMotionAndCounter();
        ReversibleAndSaveable();
        WaypointAndHoldObeyTheirPositions();
        GunsEngageAReachableContactWithoutChangingTheAttackOrder();
        ExplicitAttackReacquiresLostContact();
        CloakAndOldProfiles();
        EscortFollowsAndCanBeOverridden();
        EscortCoverageInteractsWithActualWeaponSalvos();
        std::cout << "PASS range band, counter, reversible orders, explicit attack reacquisition, cloaked targets, active escorts, torpedo interception and formats 10/11\n";
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr << "FAIL range tactics: " << Error.what() << '\n';
        return 1;
    }
}

