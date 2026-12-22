#include "Misc/AutomationTest.h"
#include "Engine/GameInstance.h"
#include "PaxCampaignSubsystem.h"
#include "FPaxCampaign.h"
#include "FPaxCombatBalance.h"

namespace
{
const FPaxCampaignHullDefinition* HullByKey(const char* Key)
{
    for (const auto& Hull : FPaxCampaignCatalog::Hulls()) if (Hull.Key == Key) return &Hull;
    return nullptr;
}
const FPaxCampaignModuleDefinition* ModuleByKey(const char* Key)
{
    for (const auto& Module : FPaxCampaignCatalog::Modules()) if (Module.Key == Key) return &Module;
    return nullptr;
}
bool HasFlag(const FPaxCampaignSetup& Setup)
{
    return Setup.bExpandedCatalog && Setup.PhysicalWorldVersion == 1 && Setup.CombatFeedbackVersion == 1
        && Setup.ResearchPacingVersion == 1 && Setup.SalvageVersion == 1 && Setup.FleetRoutingVersion == 0
        && Setup.FreeTravelVersion == 1 && Setup.RangeTacticsVersion == 1 && Setup.EscortVersion == 1
        && Setup.CombatBalanceVersion == 1 && Setup.GalaxyFogOfWarVersion == 0;
}
struct FPaxTacticBattleResult
{
    int32 Winner = -2, PlayerEmpire = 0;
    uint64 Ticks = 0, Damage = 0;
    EPaxCampaignBattleEndReason EndReason = EPaxCampaignBattleEndReason::Unrecorded;
    uint64 PlayerShots = 0, PlayerHits = 0, EnemyShots = 0, EnemyHits = 0;
};
struct FPaxTacticStartFormation
{
    const TCHAR* Name;
    int32 X[3];
    int32 Y[3];
};
// Start positions are part of the counter test, not a gameplay formation
// override: battle assembly still owns movement and the stance rules.
const FPaxTacticStartFormation TacticStartFormations[] = {
    {TEXT("Linie"), {0, 100, 200}, {-300, 0, 300}},
    {TEXT("Keil"), {0, 160, 160}, {0, -300, 300}},
    {TEXT("Breit"), {0, 0, 0}, {-350, 0, 350}},
};
bool RunTacticBattle(int32 RaceIndex, EPaxCampaignTactic PlayerTactic, EPaxCampaignTactic EnemyTactic,
    bool bMirrorRace, int32 FormationIndex, int32 FleetVariant, FPaxTacticBattleResult& Out, FString& Error,
    bool bSwapSides = false)
{
    if (FormationIndex < 0 || FormationIndex >= UE_ARRAY_COUNT(TacticStartFormations))
    {
        Error = TEXT("Unknown counter-matrix start formation"); return false;
    }
    if (FleetVariant < 0 || FleetVariant > 1)
    {
        Error = TEXT("Unknown counter-matrix fleet variant"); return false;
    }
    const FPaxTacticStartFormation& Formation = TacticStartFormations[FormationIndex];
    const int32 PlayerEmpire = bSwapSides ? 1 : 0, EnemyEmpire = 1 - PlayerEmpire;
    const int32 PlayerSign = bSwapSides ? 1 : -1;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2 + RaceIndex);
    FPaxCampaign Game;
    const auto Start = Game.NewGame(Setup);
    if (!Start.Ok()) { Error = UTF8_TO_TCHAR(Start.Message.c_str()); return false; }
    Game.SetEmpireAI(1, false);
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    if (bMirrorRace)
    {
        State.Empires[1].VisualStyle = State.Empires[0].VisualStyle;
        State.Empires[1].Race = State.Empires[0].Race;
        // This counter matrix isolates tactical choices. Starting tech and building
        // passives differ by empire and would otherwise decide most duels before
        // the stance does. Hulls, modules, weapons and race traits stay production.
        State.Empires[0].CompletedTechIds.clear();
        State.Empires[1].CompletedTechIds.clear();
        for (auto& Planet : State.Planets) { Planet.Buildings.clear(); }
        Game.InvalidateDerivedStats();
    }
    State.Ships.clear(); State.Fleets.clear(); State.Jobs.clear();
    auto AddCombatDesign = [&](int32 OwnerEmpire, const char* Name, int32 HullId, const std::vector<int32>& Modules)
    {
        // The fixture removes research and needs combat-valid production designs;
        // hulls, modules and balance values still come from the catalog.
        FPaxCampaignDesign Design;
        Design.Id = State.NextDesignId++;
        Design.OwnerEmpireId = OwnerEmpire;
        Design.Name = Name;
        Design.HullId = HullId;
        Design.CoreId = 6;
        Design.ModuleIds = Modules;
        State.Designs.push_back(Design);
        return Design.Id;
    };
    int32 MirroredFrigateId = 0;
    if (FleetVariant == 1)
    {
        // Baseline only: both sides deliberately mirror the same composition.
        // The expanded profile's frigate has two slots; the old three-module
        // legacy package (1/4/5) is not a legal production loadout and made the
        // shield mirror unable to penetrate its own regeneration. Reuse the
        // production starter modules so the mixed fleet measures tactics, not
        // an invalid fixture.
        std::vector<int32> FrigateModules = {21208, 21127};
        if (const auto* Starter = Game.FindDesign(1, 1)) { FrigateModules = Starter->ModuleIds; }
        MirroredFrigateId = AddCombatDesign(PlayerEmpire, "Fregatte gespiegelt", 3004, FrigateModules);
    }
    // Resolve these after adding the mixed design: Design vector growth
    // invalidates any pointers taken before the push.
    const auto* PlayerDesign = Game.FindDesign(1, 1);
    // A mirrored matchup must differ only by tactic. Using the hostile starter
    // design here would silently mix hull and loadout differences into balance.
    const auto* EnemyDesign = bMirrorRace ? PlayerDesign : Game.FindDesign(3, 1);
    if (!PlayerDesign || !EnemyDesign) { Error = TEXT("Starter designs missing"); return false; }
    constexpr int32 PlayerCount = 3;
    constexpr int32 EnemyCount = 3;
    const int32 PlayerIdBase = bSwapSides ? 4 : 1;
    const int32 EnemyIdBase = bSwapSides ? 1 : 4;
    for (int32 ShipIndex = 0; ShipIndex != PlayerCount + EnemyCount; ++ShipIndex)
    {
        const bool bPlayer = bSwapSides ? ShipIndex >= 3 : ShipIndex < 3;
        const int32 SideIndex = ShipIndex % 3;
        const auto* Design = FleetVariant == 1
            ? (SideIndex == 2 ? Game.FindDesign(MirroredFrigateId, 1) : (bPlayer ? PlayerDesign : EnemyDesign))
            : (bPlayer ? PlayerDesign : EnemyDesign);
        if (!Design) { Error = TEXT("Mixed-fleet design missing"); return false; }
        const int32 SideSign = bPlayer ? PlayerSign : -PlayerSign;
        FPaxCampaignShip Ship;
        Ship.Id = (bPlayer ? PlayerIdBase : EnemyIdBase) + SideIndex;
        Ship.OwnerEmpireId = bPlayer ? PlayerEmpire : EnemyEmpire; Ship.SystemId = 1;
        Ship.DesignId = Design->Id; Ship.DesignRevision = Design->Revision;
        Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Design);
        Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Design);
        Ship.BattleX = SideSign * (1800 + Formation.X[SideIndex]);
        Ship.BattleY = SideSign * Formation.Y[SideIndex];
        State.Ships.push_back(Ship);
    }
    State.NextShipId = 7;
    Game.AdvanceTicks(1);
    // Battle detection resets the initial rows. Re-anchor both sides in the
    // requested start formation so the matrix measures tactics and composition,
    // not a single accidental approach geometry.
    for (int32 ShipIndex = 0; ShipIndex != PlayerCount + EnemyCount; ++ShipIndex)
    {
        auto& Ship = State.Ships[ShipIndex];
        const bool bPlayer = bSwapSides ? ShipIndex >= 3 : ShipIndex < 3;
        const int32 SideIndex = ShipIndex % 3;
        const int32 SideSign = bPlayer ? PlayerSign : -PlayerSign;
        Ship.BattleX = SideSign * (1800 + Formation.X[SideIndex]);
        Ship.BattleY = SideSign * Formation.Y[SideIndex];
    }
    for (int32 Offset = 0; Offset != PlayerCount; ++Offset)
    {
        const auto Result = Game.DoTactic(PlayerEmpire, PlayerIdBase + Offset, PlayerTactic);
        if (!Result.Ok()) { Error = UTF8_TO_TCHAR(Result.Message.c_str()); return false; }
    }
    for (int32 Offset = 0; Offset != EnemyCount; ++Offset)
    {
        const auto Result = Game.DoTactic(EnemyEmpire, EnemyIdBase + Offset, EnemyTactic);
        if (!Result.Ok()) { Error = UTF8_TO_TCHAR(Result.Message.c_str()); return false; }
    }
    for (int32 Tick = 0; Tick != 7680 && Game.GetBattleReports().empty(); ++Tick) { Game.AdvanceTicks(1); }
    const auto& Reports = Game.GetBattleReports();
    if (Reports.empty())
    {
        uint64 Hull0 = 0, Hull1 = 0, Shield0 = 0, Shield1 = 0;
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId == PlayerEmpire) { Hull0 += Ship.Hull; Shield0 += Ship.Shield; }
            else { Hull1 += Ship.Hull; Shield1 += Ship.Shield; }
        }
        const bool bHostile = Game.IsHostile(PlayerEmpire, EnemyEmpire);
        const auto& Battle = State.Battles.front();
        const int32 DX = State.Ships[0].BattleX - State.Ships[3].BattleX;
        const int32 DY = State.Ships[0].BattleY - State.Ships[3].BattleY;
        const auto* FiringDesign = Game.FindDesign(State.Ships[0].DesignId, State.Ships[0].DesignRevision);
        const auto* Weapon = FiringDesign && !FiringDesign->ModuleIds.empty() ? Game.GetModuleDefinition(FiringDesign->ModuleIds[0]) : nullptr;
        Error = FString::Printf(TEXT("Battle did not resolve: tick=%llu hostile=%d active=%d participants=%d ships=%d hull0=%llu shield0=%llu hull1=%llu shield1=%llu targets=%d/%d distance=%d weapon=%d range=%d pos0=%d/%d pos3=%d/%d"),
            State.Tick, bHostile, Battle.bActive, static_cast<int32>(Battle.ShipIds.size()), static_cast<int32>(State.Ships.size()),
            Hull0, Shield0, Hull1, Shield1, State.Ships[0].TargetShipId, State.Ships[3].TargetShipId,
            FMath::RoundToInt(FMath::Sqrt(double(DX * DX + DY * DY))), Weapon ? Weapon->Damage : -1, Weapon ? Weapon->Range : -1,
            State.Ships[0].BattleX, State.Ships[0].BattleY, State.Ships[3].BattleX, State.Ships[3].BattleY);
        return false;
    }
    const auto& Report = Reports.back();
    Out.Winner = Report.WinnerEmpireId;
    Out.PlayerEmpire = PlayerEmpire;
    Out.Ticks = Report.EndedTick - Report.StartedTick;
    Out.EndReason = Report.EndReason;
    for (const auto& Side : Report.Sides)
    {
        Out.Damage += Side.ShieldDamage + Side.HullDamage;
        if (Side.EmpireId == PlayerEmpire) { Out.PlayerShots = Side.Shots; Out.PlayerHits = Side.Hits; }
        else if (Side.EmpireId == EnemyEmpire) { Out.EnemyShots = Side.Shots; Out.EnemyHits = Side.Hits; }
    }
    return Out.Damage > 0;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchedBomberOutfitTest,"Pax.Campaign.Combat.ResearchedBomberOutfit",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxResearchedBomberOutfitTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion=Setup.CombatFeedbackVersion=Setup.ResearchPacingVersion=1;
    Setup.SalvageVersion=Setup.FreeTravelVersion=Setup.RangeTacticsVersion=Setup.EscortVersion=Setup.CombatBalanceVersion=1;
    FPaxCampaign Game;if(!TestTrue(TEXT("The current campaign profile starts"),Game.NewGame(Setup).Ok()))return false;
    Game.SetEmpireAI(1,false);
    const auto* Bomber=FPaxResearchCatalog::HullByKey("sh_bomber");
    const auto* Bay=FPaxResearchCatalog::TechByKey("waf_bomber_1");
    if(!Bomber||!Bay||Game.GetState().Designs.empty())return false;
    const int32 Core=Game.GetState().Designs.front().CoreId;
    TestFalse(TEXT("Unresearched bomber equipment cannot be saved"),Game.DoDesign(0,"Unresearched bomber",Bomber->Id,Core,{20000+Bay->Id}).Ok());
    for(int32 Tech:{Bay->Id,Bomber->RequiredTechId})
    {
        if(Game.HasTech(0,Tech))continue;
        if(!TestTrue(TEXT("Each required bomber project starts through normal research"),Game.DoResearch(0,Tech).Ok()))return false;
        const int64 Eta=Game.GetResearchEtaTicks(0);
        if(!TestTrue(TEXT("The functioning home lab can finish the project"),Eta>0&&Eta<100000))return false;
        Game.AdvanceTicks(Eta+1);
        if(!TestTrue(TEXT("Actual research unlocks each bomber component"),Game.HasTech(0,Tech)))return false;
    }
    const auto Saved=Game.DoDesign(0,"Bomber with bomb bay",Bomber->Id,Core,{20000+Bay->Id});
    if(!TestTrue(FString::Printf(TEXT("The researched bomber accepts its own bomb bay: %s"),UTF8_TO_TCHAR(Saved.Message.c_str())),Saved.Ok()))return false;
    const auto* Design=Game.FindDesign(Saved.EntityId);
    TestTrue(TEXT("The saved bomber has an actual damaging weapon profile"),Design&&Game.GetDesignWeaponProfile(*Design).MaximumRange>0);
    TestFalse(TEXT("The small bomber cannot fit two bomb bays"),Game.DoDesign(0,"Overloaded bomber",Bomber->Id,Core,{20000+Bay->Id,20000+Bay->Id}).Ok());
    Setup.CombatBalanceVersion=0;FPaxCampaign Legacy;
    if(!TestTrue(TEXT("An existing pre-balance campaign profile still starts"),Legacy.NewGame(Setup).Ok()))return false;
    Legacy.SetEmpireAI(1,false);
    for(int32 Tech:{Bay->Id,Bomber->RequiredTechId})
    {
        if(Legacy.HasTech(0,Tech))continue;
        if(!TestTrue(TEXT("Legacy research still reaches the same equipment"),Legacy.DoResearch(0,Tech).Ok()))return false;
        const int64 Eta=Legacy.GetResearchEtaTicks(0);
        if(!TestTrue(TEXT("Legacy research has a valid completion time"),Eta>0&&Eta<100000))return false;
        Legacy.AdvanceTicks(Eta+1);
    }
    TestEqual(TEXT("The captured original bomber definition remains unchanged"),Bomber->ModuleSlots,1);
    TestFalse(TEXT("The old rule profile retains its one-slot design limit after research"),
        Legacy.DoDesign(0,"Legacy bomber",Bomber->Id,Core,{20000+Bay->Id}).Ok());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatBalanceLayerTest, "Pax.Campaign.Combat.BalanceLayer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatBalanceLayerTest::RunTest(const FString&)
{
    std::string Error;
    if (!TestTrue(TEXT("Generated balance layer validates"), FPaxCombatBalance::Validate(&Error)))
    { AddError(UTF8_TO_TCHAR(Error.c_str())); return false; }
    TestEqual(TEXT("Balance layer version"), FPaxCombatBalance::Version, 1);
    TestEqual(TEXT("Balance hash is a lowercase SHA-256"), FCStringAnsi::Strlen(FPaxCombatBalance::BalanceHash()), 64);
    TestEqual(TEXT("Every hull is covered"), static_cast<int32>(FPaxCombatBalance::Hulls().size()), 57);
    TestEqual(TEXT("Every weapon family is covered"), static_cast<int32>(FPaxCombatBalance::Families().size()), 10);
    TestTrue(TEXT("Weapons, shields and armour are covered"), FPaxCombatBalance::Modules().size() >= 80);

    const auto* Scout = HullByKey("sh_sonde");
    const auto* Corvette = HullByKey("sh_korvette");
    const auto* Destroyer = HullByKey("sh_zerstoerer");
    const auto* Battleship = HullByKey("sh_schlachtschiff");
    const auto* Colony = HullByKey("sh_kolonie");
    if (!TestNotNull(TEXT("Scout hull"), Scout) || !TestNotNull(TEXT("Corvette hull"), Corvette)
        || !TestNotNull(TEXT("Destroyer hull"), Destroyer) || !TestNotNull(TEXT("Battleship hull"), Battleship)
        || !TestNotNull(TEXT("Colony hull"), Colony)) { return false; }
    TestTrue(TEXT("Role-based hull growth"), Scout->Hull < Corvette->Hull && Corvette->Hull < Destroyer->Hull && Destroyer->Hull < Battleship->Hull);
    TestTrue(TEXT("Capital hulls carry integral shields"), Battleship->Shield > Corvette->Shield && Corvette->Shield > 0);
    TestTrue(TEXT("Combat escorts are tougher than civilian hulls"), Corvette->Hull > Colony->Hull);
    TestTrue(TEXT("Scouts are faster than capitals in battle"), Scout->BattleSpeed > Battleship->BattleSpeed);
    TestTrue(TEXT("Scouts evade more than capitals"), Scout->EvasionPercent > Battleship->EvasionPercent);
    TestTrue(TEXT("Capital hulls carry integral armour"), Battleship->Armour > Corvette->Armour);

    const auto* Laser1 = ModuleByKey("waf_laser_1");
    const auto* Laser8 = ModuleByKey("waf_laser_8");
    const auto* Torpedo8 = ModuleByKey("waf_torpedo_8");
    const auto* Shield8 = ModuleByKey("sch_deflektor_8");
    const auto* Armour8 = ModuleByKey("kon_panzerung_8");
    if (!TestNotNull(TEXT("Tier-one laser module"), Laser1) || !TestNotNull(TEXT("Tier-eight laser module"), Laser8)
        || !TestNotNull(TEXT("Tier-eight torpedo module"), Torpedo8) || !TestNotNull(TEXT("Tier-eight shield module"), Shield8)
        || !TestNotNull(TEXT("Tier-eight armour module"), Armour8)) { return false; }
    TestTrue(TEXT("Laser damage grows by tier"), Laser8->Damage > Laser1->Damage);
    TestTrue(TEXT("Torpedo keeps its salvo profile"), Torpedo8->Salvos > 1);
    TestTrue(TEXT("Shield module carries the balanced strength"), Shield8->Stats.size() > 0);
    TestTrue(TEXT("Armour module carries the balanced strength"), Armour8->Stats.size() > 0);
    const auto* BalanceTorpedo = FPaxCombatBalance::Module("waf_torpedo_8");
    if (TestNotNull(TEXT("Torpedo balance entry"), BalanceTorpedo))
    {
        TestEqual(TEXT("Catalog torpedo displays the current battle pacing damage"),
            Torpedo8->Damage, FMath::Max(1, (BalanceTorpedo->Damage * 45 + 50) / 100));
        TestEqual(TEXT("Catalog torpedo range comes from the balance layer"), Torpedo8->Range, BalanceTorpedo->Range);
        TestEqual(TEXT("Catalog torpedo cooldown comes from the balance layer"), Torpedo8->CooldownTicks, BalanceTorpedo->CooldownTicks);
    }

    const auto* Plasma = ModuleByKey("waf_plasma_1");
    const auto* BurnStat = FPaxResearchCatalog::StatByKey("plasmaNachschaden");
    if (TestNotNull(TEXT("Plasma starter weapon"), Plasma) && TestNotNull(TEXT("Plasma burn stat"), BurnStat))
    {
        int64 Burn = 0;
        for (const auto& Entry : Plasma->Stats) if (Entry.StatId == BurnStat->Id) { Burn = Entry.Value; }
        TestEqual(TEXT("Longer battles keep plasma burn from compounding uncontrollably"), Burn, int64(2));
    }

    const auto& Budget = FPaxCombatBalance::Budget();
    TestEqual(TEXT("Balance budget drives base hit"), Budget.BaseHitPercent, 76);
    TestTrue(TEXT("TTK target is a real combat length"), Budget.TtkRounds >= 4 && Budget.TtkRounds <= 10);

    FPaxCampaign Domain;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0; // A no-FoW profile must keep the generated combat balance.
    if (!TestTrue(TEXT("No-FoW campaign starts"), Domain.NewGame(Setup).Ok())) { return false; }
    const auto* CorvetteDef = HullByKey("sh_korvette");
    const auto* LaserDef = ModuleByKey("waf_laser_1");
    if (!TestNotNull(TEXT("Corvette catalog definition"), CorvetteDef)
        || !TestNotNull(TEXT("Laser catalog definition"), LaserDef)) { return false; }
    TestEqual(TEXT("Catalog hull uses the balance HP"), CorvetteDef->Hull, Corvette->Hull);
    TestEqual(TEXT("Catalog hull uses the balance shield"), CorvetteDef->Shield, Corvette->Shield);
    FPaxCampaignDesign Design; Design.OwnerEmpireId = 0; Design.HullId = CorvetteDef->Id; Design.CoreId = 6;
    Design.ModuleIds = {LaserDef->Id};
    Design.Name = "Balance Probe";
    const int32 BaseHull = Domain.GetDesignHull(Design);
    const int32 BaseShield = Domain.GetDesignShield(Design);
    // NewGame's default Terran package supplies +10% hull and +20% shield.
    // The design must include that real race package, not just the raw role row.
    TestEqual(TEXT("Design hull follows the role base plus the Terran package"), BaseHull, Corvette->Hull * 110 / 100);
    TestEqual(TEXT("Design shield follows the role base plus the Terran package"), BaseShield, Corvette->Shield * 120 / 100);
    FPaxCampaignDesign Target = Design; Target.Name = "Balance Target";
    const auto Estimate = Domain.EstimateDesignCombat(Design, Target);
    TestTrue(TEXT("TTK estimate is bounded"), Estimate.RoundsToKill >= 1 && Estimate.RoundsToKill <= 999);
    TestTrue(TEXT("Hit chance is a percentage"), Estimate.HitChancePercent >= 0 && Estimate.HitChancePercent <= 100);
    TestEqual(TEXT("Estimate sees the target hull"), Estimate.TargetHull, BaseHull);
    TestEqual(TEXT("Estimate sees the target shield"), Estimate.TargetShield, BaseShield);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoldReacquiresFirePointTest, "Pax.Campaign.Combat.HoldReacquiresFirePoint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxHoldReacquiresFirePointTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup; Setup.Seed = 42; Setup.SystemCount = 8; Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = Setup.EscortVersion = Setup.CombatBalanceVersion = 1;
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Campaign starts"), Game.NewGame(Setup).Ok())) { return false; }
    Game.SetEmpireAI(0, false); Game.SetEmpireAI(1, false);
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    FPaxCampaignShip Player, Enemy; bool HasPlayer = false, HasEnemy = false;
    for (const auto& Ship : State.Ships)
    {
        const auto* Design = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (!Design || Game.GetDesignWeaponProfile(*Design).WeaponCount <= 0) { continue; }
        if (Ship.OwnerEmpireId == 0 && !HasPlayer) { Player = Ship; HasPlayer = true; }
        if (Ship.OwnerEmpireId == 1 && !HasEnemy) { Enemy = Ship; HasEnemy = true; }
    }
    if (!TestTrue(TEXT("Both sides have real armed starter ships"), HasPlayer && HasEnemy)) { return false; }
    State.Ships.clear(); State.Fleets.clear(); State.Jobs.clear();
    Player.Id = 1; Enemy.Id = 2; Enemy.SystemId = Player.SystemId;
    State.Ships.push_back(Player); State.Ships.push_back(Enemy); State.NextShipId = 3;
    Game.AdvanceTicks(1);
    auto* A = const_cast<FPaxCampaignShip*>(Game.FindShip(1));
    auto* B = const_cast<FPaxCampaignShip*>(Game.FindShip(2));
    if (!TestTrue(TEXT("Battle was detected"), A && B && A->BattleId > 0 && A->BattleId == B->BattleId)) { return false; }
    A->BattleX = 0; A->BattleY = 0; B->BattleX = 1000; B->BattleY = 0;
    A->TargetShipId = 2; B->TargetShipId = 1;
    if (!TestTrue(TEXT("Both sides can hold"), Game.DoTactic(0, 1, EPaxCampaignTactic::Hold).Ok()
        && Game.DoTactic(1, 2, EPaxCampaignTactic::Hold).Ok())) { return false; }
    const int32 Reach = FMath::Max(Game.GetBattleWeaponReach(*A), Game.GetBattleWeaponReach(*B));
    B->BattleX = Reach + 17; B->MoveTargetX = B->BattleX; B->MoveTargetY = B->BattleY;
    A->MoveTargetX = A->BattleX; A->MoveTargetY = A->BattleY;
    A->Hull = B->Hull = 9; A->Shield = B->Shield = 0;
    const int32 StartA = A->BattleX, StartB = B->BattleX;
    Game.AdvanceTicks(1);
    TestTrue(TEXT("Idle survivors establish a new firing point after the last contact leaves range"),
        Game.FindShip(1)->BattleX > StartA || Game.FindShip(2)->BattleX < StartB);
    for (int32 Tick = 0; Tick < 500 && Game.GetBattleReports().empty(); ++Tick) { Game.AdvanceTicks(1); }
    const auto& Reports = Game.GetBattleReports();
    TestTrue(TEXT("Former hold stalemate ends by combat before the safety time limit"), !Reports.empty()
        && Reports.back().EndReason != EPaxCampaignBattleEndReason::Timeout
        && Reports.back().EndedTick - Reports.back().StartedTick < 500);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatDecisionWindowTest, "Pax.Campaign.Combat.DecisionWindow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatDecisionWindowTest::RunTest(const FString&)
{
    // Real starter hulls and weapons for each playable race, both sides active.
    for (int32 Race = 0; Race < 3; ++Race)
    {
        FPaxTacticBattleResult Result;
        FString Error;
        if (!TestTrue(FString::Printf(TEXT("Race %d reaches a battle result: %s"), Race, *Error),
            RunTacticBattle(Race, EPaxCampaignTactic::Hold, EPaxCampaignTactic::Hold, false, 0, 0, Result, Error)))
        { AddError(Error); return false; }
        TestTrue(FString::Printf(TEXT("Race %d has time for several volleys"), Race), Result.Ticks >= 25);
        TestTrue(FString::Printf(TEXT("Race %d has actual shots from both sides"), Race),
            Result.PlayerShots > 0 && Result.EnemyShots > 0 && Result.Damage > 0);
        TestTrue(FString::Printf(TEXT("Race %d resolves without timing out"), Race),
            Result.EndReason != EPaxCampaignBattleEndReason::Timeout
            && Result.Ticks < FPaxCampaign::MaxBattleDurationTicks);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTacticRaceMatrixTest, "Pax.Campaign.Combat.TacticRaceMatrix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTacticRaceMatrixTest::RunTest(const FString&)
{
    const TCHAR* TacticNames[] = {TEXT("Halten"), TEXT("Durchbruch"), TEXT("Schirm"), TEXT("Distanz")};
    const TCHAR* RaceNames[] = {TEXT("Terranisch"), TEXT("Organisch"), TEXT("Kristallin")};
    int32 Wins[4] = {0, 0, 0, 0};
    int32 Resolved[4] = {0, 0, 0, 0};
    for (int32 RaceIndex = 0; RaceIndex != 3; ++RaceIndex)
    {
        for (int32 TacticIndex = 0; TacticIndex != 4; ++TacticIndex)
        {
            FPaxCampaignSetup Setup;
            Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
            Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
            Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
            Setup.GalaxyFogOfWarVersion = 0;
            Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2 + RaceIndex);
            FPaxCampaign Game;
            if (!TestTrue(FString::Printf(TEXT("%s / %s starts"), RaceNames[RaceIndex], TacticNames[TacticIndex]),
                Game.NewGame(Setup).Ok())) { return false; }
            Game.SetEmpireAI(1, false);
            auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
            State.Ships.clear(); State.Fleets.clear(); State.Jobs.clear();
            const auto* PlayerDesign = Game.FindDesign(1, 1);
            const auto* EnemyDesign = Game.FindDesign(3, 1);
            if (!TestNotNull(TEXT("Player starter design"), PlayerDesign)
                || !TestNotNull(TEXT("Enemy starter design"), EnemyDesign)) { return false; }
            for (int32 ShipIndex = 0; ShipIndex != 6; ++ShipIndex)
            {
                const bool bPlayer = ShipIndex < 3;
                const auto* Design = bPlayer ? PlayerDesign : EnemyDesign;
                FPaxCampaignShip Ship;
                Ship.Id = ShipIndex + 1; Ship.OwnerEmpireId = bPlayer ? 0 : 1; Ship.SystemId = 1;
                Ship.DesignId = Design->Id; Ship.DesignRevision = Design->Revision;
                Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Design);
                Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Design);
                Ship.BattleX = (bPlayer ? -1 : 1) * (1000 + 200 * (ShipIndex % 3));
                Ship.BattleY = (ShipIndex % 3 - 1) * 500;
                State.Ships.push_back(Ship);
            }
            State.NextShipId = 7;
            Game.AdvanceTicks(1);
            const auto Tactic = static_cast<EPaxCampaignTactic>(TacticIndex);
            for (int32 ShipId = 1; ShipId <= 3; ++ShipId)
            {
                if (!TestTrue(TEXT("The selected production tactic is legal"), Game.DoTactic(0, ShipId, Tactic).Ok())) { return false; }
            }
            for (int32 Tick = 0; Tick != 1920 && Game.GetBattleReports().empty(); ++Tick) { Game.AdvanceTicks(1); }
            const auto& Reports = Game.GetBattleReports();
            if (!TestTrue(TEXT("The matrix battle resolves"), !Reports.empty())) { return false; }
            const auto& Report = Reports.back();
            ++Resolved[TacticIndex];
            if (Report.WinnerEmpireId == 0) { ++Wins[TacticIndex]; }
            uint64 Damage = 0;
            for (const auto& Side : Report.Sides) { Damage += Side.ShieldDamage + Side.HullDamage; }
            TestTrue(TEXT("Both sides trade real damage"), Damage > 0);
            AddInfo(FString::Printf(TEXT("%s / %s: winner=%d ticks=%llu damage=%llu"),
                RaceNames[RaceIndex], TacticNames[TacticIndex], Report.WinnerEmpireId,
                Report.EndedTick - Report.StartedTick, Damage));
        }
    }
    for (int32 TacticIndex = 0; TacticIndex != 4; ++TacticIndex)
    {
        TestEqual(TEXT("Every race resolves each tactic"), Resolved[TacticIndex], 3);
        // This test owns race/tactic resolution. The dedicated
        // Pax.Campaign.Combat.TacticCounterMatrix test owns counter viability
        // across every opponent and both sides; a single fixed opponent here
        // would turn a valid counter cycle into a false failure.
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTacticCounterMatrixTest, "Pax.Campaign.Combat.TacticCounterMatrix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTacticCounterMatrixTest::RunTest(const FString&)
{
    const TCHAR* TacticNames[] = {TEXT("Halten"), TEXT("Durchbruch"), TEXT("Schirm"), TEXT("Distanz")};
    const TCHAR* RaceNames[] = {TEXT("Terranisch"), TEXT("Organisch"), TEXT("Kristallin")};
    const TCHAR* FleetNames[] = {
        TEXT("3 Korvetten"),
        TEXT("2 Korvetten + Fregatte gespiegelt")};
    const TCHAR* FormationNames[] = {TEXT("Linie"), TEXT("Keil"), TEXT("Breit")};
    constexpr int32 FleetCount = 2, FormationCount = 3;
    int32 Wins[FleetCount][FormationCount][4][4] = {};
    int32 Resolved = 0;
    for (int32 RaceIndex = 0; RaceIndex != 3; ++RaceIndex)
    {
        for (int32 FleetIndex = 0; FleetIndex != FleetCount; ++FleetIndex)
        {
            for (int32 FormationIndex = 0; FormationIndex != FormationCount; ++FormationIndex)
            {
                for (int32 PlayerTactic = 0; PlayerTactic != 4; ++PlayerTactic)
                {
                    FString Row;
                    for (int32 EnemyTactic = 0; EnemyTactic != 4; ++EnemyTactic)
                    {
                        // Play both sides of the same matchup. Swapping the player empire
                        // cancels first-activation and camera/formation side advantages.
                        for (int32 Side = 0; Side != 2; ++Side)
                        {
                            FPaxTacticBattleResult Result;
                            FString Error;
                            if (!TestTrue(FString::Printf(TEXT("%s/%s/%s: %s against %s on side %d resolves"),
                                RaceNames[RaceIndex], FleetNames[FleetIndex], FormationNames[FormationIndex],
                                TacticNames[PlayerTactic], TacticNames[EnemyTactic], Side),
                                RunTacticBattle(RaceIndex, static_cast<EPaxCampaignTactic>(PlayerTactic),
                                    static_cast<EPaxCampaignTactic>(EnemyTactic), true, FormationIndex,
                                    FleetIndex, Result, Error, Side == 1)))
                            {
                                AddError(Error); return false;
                            }
                            ++Resolved;
                            const bool bPlayerWon = Result.Winner == Result.PlayerEmpire;
                            const bool bEnemyWon = Result.Winner == 1 - Result.PlayerEmpire;
                            if (bPlayerWon) { ++Wins[FleetIndex][FormationIndex][PlayerTactic][EnemyTactic]; }
                            Row += bPlayerWon ? TEXT("W") : bEnemyWon ? TEXT("L") : TEXT("D");
                            AddInfo(FString::Printf(TEXT("%s/%s/%s P%s/E%s side=%d winner=%d ticks=%llu damage=%llu playerShots=%llu/%llu enemyShots=%llu/%llu"),
                                RaceNames[RaceIndex], FleetNames[FleetIndex], FormationNames[FormationIndex],
                                TacticNames[PlayerTactic], TacticNames[EnemyTactic], Side, Result.Winner,
                                Result.Ticks, Result.Damage, Result.PlayerShots, Result.PlayerHits, Result.EnemyShots, Result.EnemyHits));
                        }
                    }
                    AddInfo(FString::Printf(TEXT("%s/%s/%s %s: %s"), RaceNames[RaceIndex], FleetNames[FleetIndex],
                        FormationNames[FormationIndex], TacticNames[PlayerTactic], *Row));
                }
            }
        }
    }
    TestEqual(TEXT("The complete side-swapped fleet/formation/tactic matrix resolves"), Resolved, 576);
    // Every fleet and formation gets its own aggregate, so a mixed fleet or a
    // favourable line cannot hide an out-of-band stance in the overall average.
    for (int32 FleetIndex = 0; FleetIndex != FleetCount; ++FleetIndex)
    {
        for (int32 FormationIndex = 0; FormationIndex != FormationCount; ++FormationIndex)
        {
            for (int32 TacticIndex = 0; TacticIndex != 4; ++TacticIndex)
            {
                int32 PlayerWins = 0, EnemyWins = 0;
                for (int32 Other = 0; Other != 4; ++Other)
                {
                    PlayerWins += Wins[FleetIndex][FormationIndex][TacticIndex][Other];
                    EnemyWins += Wins[FleetIndex][FormationIndex][Other][TacticIndex];
                }
                const int32 Played = 24; // three races x four opposing stances x two sides
                AddInfo(FString::Printf(TEXT("%s/%s/%s: playerWins=%d/%d (%d%%) beatenBy=%d"),
                    FleetNames[FleetIndex], FormationNames[FormationIndex], TacticNames[TacticIndex],
                    PlayerWins, Played, PlayerWins * 100 / Played, EnemyWins));
                TestTrue(FString::Printf(TEXT("%s/%s/%s stays inside the 33-67%% viability band"),
                    FleetNames[FleetIndex], FormationNames[FormationIndex], TacticNames[TacticIndex]),
                    PlayerWins >= Played / 3 && PlayerWins <= Played * 2 / 3);
                TestTrue(FString::Printf(TEXT("%s/%s/%s is not unbeatable (at least a third of duels lost)"),
                    FleetNames[FleetIndex], FormationNames[FormationIndex], TacticNames[TacticIndex]),
                    EnemyWins >= Played / 3);
            }
        }
    }
    for (int32 TacticIndex = 0; TacticIndex != 4; ++TacticIndex)
    {
        int32 PlayerWins = 0, EnemyWins = 0;
        for (int32 FleetIndex = 0; FleetIndex != FleetCount; ++FleetIndex)
        {
            for (int32 FormationIndex = 0; FormationIndex != FormationCount; ++FormationIndex)
            {
                for (int32 Other = 0; Other != 4; ++Other)
                {
                    PlayerWins += Wins[FleetIndex][FormationIndex][TacticIndex][Other];
                    EnemyWins += Wins[FleetIndex][FormationIndex][Other][TacticIndex];
                }
            }
        }
        const int32 Played = 144; // two fleets x three formations x three races x four opposing stances x two sides
        const int32 WinPercent = PlayerWins * 100 / Played;
        AddInfo(FString::Printf(TEXT("%s: playerWins=%d/%d (%d%%) beatenBy=%d"), TacticNames[TacticIndex],
            PlayerWins, Played, WinPercent, EnemyWins));
        TestTrue(FString::Printf(TEXT("%s has at least one winning counter"), TacticNames[TacticIndex]), PlayerWins > 0);
        TestTrue(FString::Printf(TEXT("%s can be beaten by another tactic"), TacticNames[TacticIndex]), EnemyWins > 0);
        // A stance needs a real niche, not a coin-flip or a dominant pick.
        TestTrue(FString::Printf(TEXT("%s stays inside the 33-67%% viability band"), TacticNames[TacticIndex]),
            PlayerWins >= Played / 3 && PlayerWins <= Played * 2 / 3);
        TestTrue(FString::Printf(TEXT("%s is not unbeatable (at least a third of duels lost)"), TacticNames[TacticIndex]),
            EnemyWins >= Played / 3);
        // The corridor is documented and reported in whole percent; compare the
        // same integer so 75/144 (52.08%) is not rejected as 53%.
        TestTrue(FString::Printf(TEXT("%s stays inside the 45-52%% target corridor across all formations"), TacticNames[TacticIndex]),
            WinPercent >= 45 && WinPercent <= 52);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatPerShipReportTest, "Pax.Campaign.Combat.PerShipReport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatPerShipReportTest::RunTest(const FString&)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0; // The save-header assertion covers telemetry without Fog of War.
    if (!TestTrue(TEXT("Per-ship report campaign starts"), HasFlag(Setup) && Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    auto& Domain = *const_cast<FPaxCampaign*>(Session->GetCampaign());
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    State.Ships.clear(); State.Jobs.clear(); State.Fleets.clear();
    for (int32 Owner = 0; Owner != 2; ++Owner)
    {
        FPaxCampaignShip Ship;
        Ship.Id = Owner + 1; Ship.OwnerEmpireId = Owner; Ship.SystemId = 1;
        Ship.DesignId = Owner == 0 ? 1 : 3; Ship.DesignRevision = 1;
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (!TestNotNull(TEXT("Starter design"), Design)) { return false; }
        Ship.Hull = Ship.MaxHull = Domain.GetDesignHull(*Design);
        Ship.Shield = Ship.MaxShield = Domain.GetDesignShield(*Design);
        Ship.BattleX = Owner == 0 ? -1000 : 1000;
        State.Ships.push_back(Ship);
    }
    State.NextShipId = 3;
    Session->AdvanceForTesting(.25);
    if (!TestEqual(TEXT("Production detection creates one battle"), static_cast<int32>(State.Battles.size()), 1)) { return false; }
    for (int32 Tick = 0; Tick != 480 && Domain.GetBattleReports().empty(); ++Tick) Session->AdvanceForTesting(.25);
    const auto& Reports = Domain.GetBattleReports();
    if (!TestTrue(TEXT("Battle closes with a report"), !Reports.empty())) { return false; }
    const auto& Report = Reports.back();
    TestEqual(TEXT("Both ships are in the per-ship report"), static_cast<int32>(Report.Participants.size()), 2);
    uint64 Shots = 0, Hits = 0, DamageTaken = 0; int32 Kills = 0;
    for (const auto& Participant : Report.Participants)
    {
        TestTrue(TEXT("Participant fired at least one salvo"), Participant.Shots > 0);
        TestEqual(TEXT("Participant shot split is complete"), Participant.Shots, Participant.Hits + Participant.Misses + Participant.Intercepted);
        TestTrue(TEXT("Participant dealt or received real damage"), Participant.ShieldDamageDealt + Participant.HullDamageDealt > 0 || Participant.DamageTaken > 0);
        Shots += Participant.Shots; Hits += Participant.Hits; DamageTaken += Participant.DamageTaken; Kills += Participant.Kills;
    }
    uint64 SideShots = 0, SideHits = 0;
    for (const auto& Side : Report.Sides) { SideShots += Side.Shots; SideHits += Side.Hits; }
    TestEqual(TEXT("Per-ship shots add up to the side totals"), Shots, SideShots);
    TestEqual(TEXT("Per-ship hits add up to the side totals"), Hits, SideHits);
    TestTrue(TEXT("Per-ship damage is recorded"), DamageTaken > 0);
    TestTrue(TEXT("Kills never exceed actual losses"), Kills <= static_cast<int32>(Report.Sides.size() * 1));

    const auto Bytes = Domain.Serialize();
    if (!TestTrue(TEXT("No-FoW telemetry campaign serializes"), Bytes.size() > 28)) { return false; }
    int32 Version = 0;
    FMemory::Memcpy(&Version, Bytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Save header is the shared telemetry format"), Version, FPaxCampaign::CombatTelemetryFormatVersion);
    FPaxCampaign Reloaded;
    const auto Result = FPaxCampaign::Deserialize(Bytes, Reloaded);
    if (!TestTrue(TEXT("No-FoW telemetry campaign deserializes"), Result.Ok())) { AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
    const auto* ReloadedReport = Reloaded.GetBattleReport(Report.BattleId);
    if (!TestNotNull(TEXT("Reloaded per-ship report"), ReloadedReport)) { return false; }
    TestEqual(TEXT("Reloaded participant count"), static_cast<int32>(ReloadedReport->Participants.size()), 2);
    uint64 ReloadedShots = 0;
    for (const auto& Participant : ReloadedReport->Participants) ReloadedShots += Participant.Shots;
    TestEqual(TEXT("Reloaded per-ship shots survive"), ReloadedShots, Shots);
    bool bTelemetryWasPopulated = false;
    for (const auto& Participant : Report.Participants)
        bTelemetryWasPopulated |= Participant.MoraleAtStart > 0 && Participant.AmmoAtStart > 0;
    TestTrue(TEXT("No-FoW report contains actual telemetry"), bTelemetryWasPopulated);
    bool bTelemetryRoundTrips = ReloadedReport->Participants.size() == Report.Participants.size();
    for (int32 Index = 0; Index < static_cast<int32>(Report.Participants.size()) && Index < static_cast<int32>(ReloadedReport->Participants.size()); ++Index)
    {
        const auto& Before = Report.Participants[Index];
        const auto& After = ReloadedReport->Participants[Index];
        bTelemetryRoundTrips &= Before.ShipId == After.ShipId
            && Before.MoraleAtStart == After.MoraleAtStart && Before.MoraleAtEnd == After.MoraleAtEnd
            && Before.CrewAtStart == After.CrewAtStart && Before.CrewAtEnd == After.CrewAtEnd
            && Before.AmmoAtStart == After.AmmoAtStart && Before.AmmoAtEnd == After.AmmoAtEnd
            && Before.ShieldAdaptationAtStart == After.ShieldAdaptationAtStart
            && Before.ShieldAdaptationAtEnd == After.ShieldAdaptationAtEnd
            && Before.ShieldOfflineEvents == After.ShieldOfflineEvents
            && Before.DotDamageTaken == After.DotDamageTaken;
    }
    TestTrue(TEXT("No-FoW report telemetry survives save/load"), bTelemetryRoundTrips);
    const auto Telemetry = Domain.GetCombatTelemetry(Report, 0);
    const auto ReloadedTelemetry = Reloaded.GetCombatTelemetry(*ReloadedReport, 0);
    TestEqual(TEXT("Reloaded morale at start"), ReloadedTelemetry.MoraleAtStart, Telemetry.MoraleAtStart);
    TestEqual(TEXT("Reloaded morale at end"), ReloadedTelemetry.MoraleAtEnd, Telemetry.MoraleAtEnd);
    TestEqual(TEXT("Reloaded crew at start"), ReloadedTelemetry.CrewAtStart, Telemetry.CrewAtStart);
    TestEqual(TEXT("Reloaded crew at end"), ReloadedTelemetry.CrewAtEnd, Telemetry.CrewAtEnd);
    TestEqual(TEXT("Reloaded ammunition at start"), ReloadedTelemetry.AmmoAtStart, Telemetry.AmmoAtStart);
    TestEqual(TEXT("Reloaded ammunition at end"), ReloadedTelemetry.AmmoAtEnd, Telemetry.AmmoAtEnd);
    TestEqual(TEXT("Reloaded shield adaptation"), ReloadedTelemetry.MaxShieldAdaptationPercent, Telemetry.MaxShieldAdaptationPercent);
    TestEqual(TEXT("Reloaded shield outages"), ReloadedTelemetry.ShieldOfflineEvents, Telemetry.ShieldOfflineEvents);
    TestEqual(TEXT("Reloaded damage over time"), ReloadedTelemetry.DotDamage, Telemetry.DotDamage);
    return true;
}
#include "Misc/AutomationTest.h"

#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PaxCampaignSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace
{
constexpr int32 TacticCount = 4;
constexpr int32 MaxTicks = 1920;
constexpr int32 DefaultSeedsPerCell = 8;
constexpr int32 TickChunk = 240; // forty chunks would be 9,600 ticks; capped below.
constexpr int32 TickChunks = MaxTicks / TickChunk;
constexpr uint32 MatrixSeedBase = 811000;

const TCHAR* TacticName(int32 Tactic)
{
    static const TCHAR* Names[TacticCount] = {TEXT("Halten"), TEXT("Durchbruch"), TEXT("Schirm"), TEXT("Distanz")};
    return Names[FMath::Clamp(Tactic, 0, TacticCount - 1)];
}

const TCHAR* TacticKey(int32 Tactic)
{
    static const TCHAR* Names[TacticCount] = {TEXT("Hold"), TEXT("Breakthrough"), TEXT("Shield"), TEXT("KeepRange")};
    return Names[FMath::Clamp(Tactic, 0, TacticCount - 1)];
}

FString RaceName(const FPaxCampaignRace& Race)
{
    return FString(UTF8_TO_TCHAR(Race.Name.c_str()));
}

void ApplySetupDefaults(FPaxCampaignSetup& Setup)
{
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0;
    Setup.SystemCount = 8;
}

struct FRaceProfile
{
    FPaxCampaignRace Race;
    FPaxCampaignDesign Design;
    FString Name;
};

struct FOptions
{
    int32 SeedsPerCell = DefaultSeedsPerCell;
    FString OutputDirectory;
};

FOptions ReadOptions()
{
    FOptions Options;
    const FString Seeds = FPlatformMisc::GetEnvironmentVariable(TEXT("PAX_CAMPAIGN_MATRIX_SEEDS"));
    if (!Seeds.IsEmpty()) { Options.SeedsPerCell = FMath::Clamp(FCString::Atoi(*Seeds), 1, 32); }
    Options.OutputDirectory = FPlatformMisc::GetEnvironmentVariable(TEXT("PAX_CAMPAIGN_MATRIX_OUT"));
    if (Options.OutputDirectory.IsEmpty())
    {
        Options.OutputDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation/CampaignBalanceMatrix"));
    }
    return Options;
}

bool BuildRaceProfiles(TArray<FRaceProfile>& OutProfiles, FString& Error)
{
    OutProfiles.Reset();
    for (const FPaxCampaignRace& Race : FPaxCampaignCatalog::ExpandedRaces())
    {
        FPaxCampaignSetup Setup;
        ApplySetupDefaults(Setup);
        Setup.Seed = static_cast<int32>(MatrixSeedBase);
        Setup.PlayerRace = Race;
        FPaxCampaign Template;
        const auto Start = Template.NewGame(Setup);
        if (!Start.Ok())
        {
            Error = FString::Printf(TEXT("Race template %s did not start: %s"),
                *RaceName(Race), UTF8_TO_TCHAR(Start.Message.c_str()));
            return false;
        }
        const auto* Design = Template.FindDesign(1, 1);
        if (!Design)
        {
            Error = FString::Printf(TEXT("Race template %s has no starter design"), *RaceName(Race));
            return false;
        }
        FRaceProfile Profile;
        Profile.Race = Race;
        Profile.Design = *Design;
        Profile.Name = RaceName(Race);
        OutProfiles.Add(Profile);
    }
    if (OutProfiles.IsEmpty())
    {
        Error = TEXT("The production race catalog is empty");
        return false;
    }
    return true;
}

uint32 DeriveSeed(int32 Race, int32 EnemyRace, int32 PlayerTactic, int32 EnemyTactic, int32 Sample)
{
    uint64 Value = MatrixSeedBase;
    Value ^= static_cast<uint64>(Race + 1) * 0xbf58476d1ce4e5b9ULL;
    Value ^= static_cast<uint64>(EnemyRace + 1) * 0x94d049bb133111ebULL;
    Value ^= static_cast<uint64>(PlayerTactic + 1) * 0x9e3779b97f4a7c15ULL;
    Value ^= static_cast<uint64>(EnemyTactic + 1) * 0xd6e8feb86659fd93ULL;
    Value ^= static_cast<uint64>(Sample + 1) * 0xa0761d6478bd642fULL;
    Value ^= Value >> 30;
    Value *= 0xbf58476d1ce4e5b9ULL;
    Value ^= Value >> 27;
    Value *= 0x94d049bb133111ebULL;
    Value ^= Value >> 31;
    const uint32 Seed = static_cast<uint32>(Value & 0x7fffffffU);
    return Seed ? Seed : 1U;
}

struct FRng
{
    uint64 State = 0;
    explicit FRng(uint64 Seed) : State(Seed ? Seed : 0x9e3779b97f4a7c15ULL) {}
    uint64 Next()
    {
        State += 0x9e3779b97f4a7c15ULL;
        uint64 Value = State;
        Value = (Value ^ (Value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        Value = (Value ^ (Value >> 27)) * 0x94d049bb133111ebULL;
        return Value ^ (Value >> 31);
    }
    int32 Range(int32 Min, int32 MaxInclusive)
    {
        if (MaxInclusive <= Min) { return Min; }
        return Min + static_cast<int32>(Next() % static_cast<uint64>(MaxInclusive - Min + 1));
    }
};

struct FBattleOutcome
{
    bool bValid = false;
    bool bDraw = false;
    bool bPlayerWin = false;
    bool bEnemyWin = false;
    int32 WinnerEmpire = -2;
    int32 PlayerEmpire = 0;
    uint32 Seed = 0;
    uint64 Ticks = 0;
    uint64 StateHash = 0;
    uint64 PlayerShieldDamage = 0, PlayerHullDamage = 0;
    uint64 EnemyShieldDamage = 0, EnemyHullDamage = 0;
    uint64 PlayerShots = 0, PlayerHits = 0, EnemyShots = 0, EnemyHits = 0;
    int32 PlayerShipLosses = 0, EnemyShipLosses = 0;
    int32 PlayerCrewStart = 0, PlayerCrewEnd = 0;
    int32 EnemyCrewStart = 0, EnemyCrewEnd = 0;
    uint64 TotalDamage() const
    {
        return PlayerShieldDamage + PlayerHullDamage + EnemyShieldDamage + EnemyHullDamage;
    }
};

bool RunCampaignBattle(UPaxCampaignSubsystem& Session, const TArray<FRaceProfile>& Profiles,
    int32 PlayerRace, int32 EnemyRace, int32 PlayerTactic, int32 EnemyTactic, uint32 Seed,
    bool bSwapSides, FBattleOutcome& Out, FString& Error)
{
    if (!Profiles.IsValidIndex(PlayerRace) || !Profiles.IsValidIndex(EnemyRace))
    {
        Error = TEXT("Race index outside the production catalog");
        return false;
    }
    const int32 PlayerEmpire = bSwapSides ? 1 : 0;
    const int32 EnemyEmpire = 1 - PlayerEmpire;
    const int32 PlayerSign = bSwapSides ? 1 : -1;
    const int32 PlayerShipIdBase = PlayerEmpire == 0 ? 1 : 4;
    const int32 EnemyShipIdBase = EnemyEmpire == 0 ? 1 : 4;
    const int32 PlayerDesignId = PlayerEmpire == 0 ? 1 : 2;
    const int32 EnemyDesignId = EnemyEmpire == 0 ? 1 : 2;

    FPaxCampaignSetup Setup;
    ApplySetupDefaults(Setup);
    Setup.Seed = static_cast<int32>(Seed);
    Setup.PlayerRace = Profiles[PlayerRace].Race;
    if (!Session.NewCampaign(Setup))
    {
        Error = FString::Printf(TEXT("NewCampaign failed: %s"), *Session.GetLastError());
        return false;
    }
    Session.SetAutoPauseMaskForTesting(0);
    Session.SetUserPaused(false);
    Session.SetMenuPaused(false);
    Session.SetAuthorityPause(false);
    Session.SetSpeed(1);
    Session.SetEmpireAIForTesting(0, false);
    Session.SetEmpireAIForTesting(1, false);

    auto* Domain = const_cast<FPaxCampaign*>(Session.GetCampaign());
    auto& State = const_cast<FPaxCampaignState&>(Domain->GetState());
    // The facade's player identity is an engine-side presentation identity; this
    // matrix measures two tactical sides, both driven by explicit orders. Leave
    // the production identity at zero, exactly as NewCampaign created it.
    State.PlayerEmpireId = 0;
    State.Empires[PlayerEmpire].Race = Profiles[PlayerRace].Race;
    State.Empires[EnemyEmpire].Race = Profiles[EnemyRace].Race;
    State.Empires[0].VisualStyle = Profiles[PlayerRace].Race.PresetId - 2;
    State.Empires[1].VisualStyle = Profiles[EnemyRace].Race.PresetId - 2;
    State.Empires[0].CompletedTechIds.clear();
    State.Empires[1].CompletedTechIds.clear();
    for (auto& Planet : State.Planets) { Planet.Buildings.clear(); }
    State.Jobs.clear();
    State.Fleets.clear();
    State.Battles.clear();
    State.BattleReports.clear();
    State.ActiveBattleReports.clear();
    State.CombatShotJournal.clear();
    State.NextCombatShotSequence = 1;
    State.NextBattleId = 1;

    // Use the production starter designs, extracted through NewGame above. The
    // design's hull, weapon family, armour and racial package remain authoritative;
    // only the roster arrangement is controlled so that the matrix can measure a
    // tactic against the same simulated duel every time.
    State.Designs.clear();
    FPaxCampaignDesign PlayerDesign = Profiles[PlayerRace].Design;
    PlayerDesign.Id = PlayerDesignId;
    PlayerDesign.Revision = 1;
    PlayerDesign.OwnerEmpireId = PlayerEmpire;
    PlayerDesign.bCaptured = false;
    FPaxCampaignDesign EnemyDesign = Profiles[EnemyRace].Design;
    EnemyDesign.Id = EnemyDesignId;
    EnemyDesign.Revision = 1;
    EnemyDesign.OwnerEmpireId = EnemyEmpire;
    EnemyDesign.bCaptured = false;
    State.Designs.clear();
    State.Designs.push_back(PlayerDesign);
    State.Designs.push_back(EnemyDesign);
    State.NextDesignId = 3;
    Domain->InvalidateDerivedStats();

    const auto* PlayerDesignPtr = Domain->FindDesign(PlayerDesignId, 1);
    const auto* EnemyDesignPtr = Domain->FindDesign(EnemyDesignId, 1);
    if (!PlayerDesignPtr || !EnemyDesignPtr)
    {
        Error = TEXT("The production starter designs are missing after setup");
        return false;
    }

    FRng Rng(Seed);
    const int32 BaseDistance = 1700 + Rng.Range(0, 5) * 80;
    const int32 Lateral = 250 + Rng.Range(0, 4) * 55;
    const int32 Jitter = Rng.Range(-90, 90);
    State.Ships.clear();
    // Entity and design IDs are authoritative tie-break inputs in the simulation.
    // Build the roster in empire order, so swapping sides also swaps the lower/higher
    // IDs and roster positions instead of leaving a hidden "player ID" advantage.
    for (int32 Empire = 0; Empire < 2; ++Empire)
    {
        const bool bPlayer = Empire == PlayerEmpire;
        const auto* Design = bPlayer ? PlayerDesignPtr : EnemyDesignPtr;
        const int32 DesignId = bPlayer ? PlayerDesignId : EnemyDesignId;
        const int32 IdBase = bPlayer ? PlayerShipIdBase : EnemyShipIdBase;
        const int32 SideSign = bPlayer ? PlayerSign : -PlayerSign;
        for (int32 Slot = 0; Slot < 3; ++Slot)
        {
            FPaxCampaignShip Ship;
            Ship.Id = IdBase + Slot;
            Ship.OwnerEmpireId = Empire;
            Ship.SystemId = 1;
            Ship.DesignId = DesignId;
            Ship.DesignRevision = Design->Revision;
            Ship.Hull = Ship.MaxHull = Domain->GetDesignHull(*Design);
            Ship.Shield = Ship.MaxShield = Domain->GetDesignShield(*Design);
            // Cooldown stays at the production battle-assembly default. A seeded
            // initial cooldown would let RNG, not the stance, decide the opening.
            Ship.BattleX = SideSign * (BaseDistance + 100 * Slot);
            Ship.BattleY = (Slot - 1) * Lateral + Jitter * (Slot - 1);
            State.Ships.push_back(Ship);
        }
    }
    State.NextShipId = 7;
    int32 PlayerCrewStartBaseline = 0, EnemyCrewStartBaseline = 0;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == PlayerEmpire)
        {
            PlayerCrewStartBaseline += std::max(0, Ship.Crew);
        }
        else if (Ship.OwnerEmpireId == EnemyEmpire)
        {
            EnemyCrewStartBaseline += std::max(0, Ship.Crew);
        }
    }

    Session.AdvanceForTesting(FPaxCampaign::TickSeconds);
    if (State.Battles.empty())
    {
        Error = FString::Printf(TEXT("No production battle was detected for %s vs %s / %s vs %s seed %u"),
            *Profiles[PlayerRace].Name, *Profiles[EnemyRace].Name,
            TacticName(PlayerTactic), TacticName(EnemyTactic), Seed);
        return false;
    }

    // Battle assembly applies fleet formations after detection. Re-anchor in the
    // same empire order so both sides start mirrored and the matrix measures the
    // stance, not an accidental formation offset.
    for (auto& Ship : State.Ships)
    {
        const bool bPlayer = Ship.OwnerEmpireId == PlayerEmpire;
        const int32 Slot = (Ship.Id - (bPlayer ? PlayerShipIdBase : EnemyShipIdBase)) % 3;
        const int32 SideSign = bPlayer ? PlayerSign : -PlayerSign;
        Ship.BattleX = SideSign * (BaseDistance + 100 * Slot);
        Ship.BattleY = (Slot - 1) * Lateral + Jitter * (Slot - 1);
    }

    struct FOrder { int32 ShipId; int32 EmpireId; EPaxCampaignTactic Tactic; };
    TArray<FOrder> Orders;
    for (int32 Slot = 0; Slot < 3; ++Slot)
    {
        Orders.Add({PlayerShipIdBase + Slot, PlayerEmpire, static_cast<EPaxCampaignTactic>(PlayerTactic)});
        Orders.Add({EnemyShipIdBase + Slot, EnemyEmpire, static_cast<EPaxCampaignTactic>(EnemyTactic)});
    }
    Orders.Sort([](const FOrder& A, const FOrder& B) { return A.ShipId < B.ShipId; });
    for (const FOrder& Order : Orders)
    {
        FPaxCampaignCommand Command;
        Command.Kind = EPaxCampaignCommandKind::Tactic;
        Command.ShipId = Order.ShipId;
        Command.Tactic = Order.Tactic;
        const auto Result = Session.ApplyAuthorityCommand(Command, Order.EmpireId);
        if (!Result)
        {
            Error = FString::Printf(TEXT("Tactic %s was rejected for ship %d: %s"),
                TacticName(static_cast<int32>(Order.Tactic)), Order.ShipId,
                UTF8_TO_TCHAR(Result.Message.c_str()));
            return false;
        }
    }

    for (int32 Chunk = 0; Chunk < TickChunks && Domain->GetBattleReports().empty(); ++Chunk)
    {
        // AdvanceForTesting is the real campaign clock, not a direct domain tick.
        Session.AdvanceForTesting(FPaxCampaign::TickSeconds * TickChunk);
    }

    Out = FBattleOutcome();
    Out.bValid = true;
    Out.PlayerEmpire = PlayerEmpire;
    Out.Seed = Seed;
    Out.PlayerCrewStart = PlayerCrewStartBaseline;
    Out.EnemyCrewStart = EnemyCrewStartBaseline;
    if (Domain->GetBattleReports().empty())
    {
        // A timeout is a real draw and stays in every denominator. It also keeps
        // the state hash of the full 1920-tick stalemate for the duplicate run.
        Out.bDraw = true;
        Out.Ticks = MaxTicks;
        for (const auto& Ship : State.Ships)
        {
            const uint64 HullLost = static_cast<uint64>(std::max(0, Ship.MaxHull - Ship.Hull));
            const uint64 ShieldLost = static_cast<uint64>(std::max(0, Ship.MaxShield - Ship.Shield));
            if (Ship.OwnerEmpireId == PlayerEmpire)
            {
                Out.PlayerHullDamage += HullLost;
                Out.PlayerShieldDamage += ShieldLost;
                if (Ship.Hull <= 0) { ++Out.PlayerShipLosses; }
                else { Out.PlayerCrewEnd += std::max(0, Ship.Crew); }
            }
            else if (Ship.OwnerEmpireId == EnemyEmpire)
            {
                Out.EnemyHullDamage += HullLost;
                Out.EnemyShieldDamage += ShieldLost;
                if (Ship.Hull <= 0) { ++Out.EnemyShipLosses; }
                else { Out.EnemyCrewEnd += std::max(0, Ship.Crew); }
            }
        }
    }
    else
    {
        const auto& Report = Domain->GetBattleReports().back();
        Out.WinnerEmpire = Report.WinnerEmpireId;
        Out.bPlayerWin = Report.WinnerEmpireId == PlayerEmpire;
        Out.bEnemyWin = Report.WinnerEmpireId == EnemyEmpire;
        Out.bDraw = !Out.bPlayerWin && !Out.bEnemyWin;
        Out.Ticks = Report.EndedTick >= Report.StartedTick ? Report.EndedTick - Report.StartedTick : 0;
        for (const auto& Side : Report.Sides)
        {
            if (Side.EmpireId == PlayerEmpire)
            {
                Out.PlayerShieldDamage += Side.ShieldDamage;
                Out.PlayerHullDamage += Side.HullDamage;
                Out.PlayerShots += Side.Shots;
                Out.PlayerHits += Side.Hits;
                Out.PlayerShipLosses = Side.DestroyedShips + Side.CapturedShips;
            }
            else if (Side.EmpireId == EnemyEmpire)
            {
                Out.EnemyShieldDamage += Side.ShieldDamage;
                Out.EnemyHullDamage += Side.HullDamage;
                Out.EnemyShots += Side.Shots;
                Out.EnemyHits += Side.Hits;
                Out.EnemyShipLosses = Side.DestroyedShips + Side.CapturedShips;
            }
        }
        for (const auto& Participant : Report.Participants)
        {
            if (Participant.bDestroyed || Participant.bCaptured) { continue; }
            if (Participant.OwnerEmpireId == PlayerEmpire)
            {
                Out.PlayerCrewEnd += std::max(0, Participant.CrewAtEnd);
            }
            else if (Participant.OwnerEmpireId == EnemyEmpire)
            {
                Out.EnemyCrewEnd += std::max(0, Participant.CrewAtEnd);
            }
        }
    }
    Out.StateHash = Domain->StateHash();
    return true;
}

bool SameOutcome(const FBattleOutcome& A, const FBattleOutcome& B)
{
    return A.bValid == B.bValid && A.bDraw == B.bDraw && A.bPlayerWin == B.bPlayerWin
        && A.bEnemyWin == B.bEnemyWin && A.WinnerEmpire == B.WinnerEmpire
        && A.PlayerEmpire == B.PlayerEmpire && A.Ticks == B.Ticks
        && A.StateHash == B.StateHash && A.PlayerShieldDamage == B.PlayerShieldDamage
        && A.PlayerHullDamage == B.PlayerHullDamage && A.EnemyShieldDamage == B.EnemyShieldDamage
        && A.EnemyHullDamage == B.EnemyHullDamage && A.PlayerShots == B.PlayerShots
        && A.PlayerHits == B.PlayerHits && A.EnemyShots == B.EnemyShots && A.EnemyHits == B.EnemyHits
        && A.PlayerShipLosses == B.PlayerShipLosses && A.EnemyShipLosses == B.EnemyShipLosses
        && A.PlayerCrewStart == B.PlayerCrewStart && A.PlayerCrewEnd == B.PlayerCrewEnd
        && A.EnemyCrewStart == B.EnemyCrewStart && A.EnemyCrewEnd == B.EnemyCrewEnd;
}

uint64 Percentile(std::vector<uint64> Values, double Fraction)
{
    if (Values.empty()) { return 0; }
    std::sort(Values.begin(), Values.end());
    const double Position = FMath::Clamp(Fraction, 0.0, 1.0) * double(Values.size() - 1);
    const size_t Low = static_cast<size_t>(std::floor(Position));
    const size_t High = static_cast<size_t>(std::ceil(Position));
    if (Low == High) { return Values[Low]; }
    const double Alpha = Position - double(Low);
    return static_cast<uint64>(std::llround(double(Values[Low]) * (1.0 - Alpha) + double(Values[High]) * Alpha));
}

struct FStats
{
    int64 Battles = 0, Wins = 0, Losses = 0, Draws = 0;
    uint64 TicksSum = 0, DamageSum = 0, ShieldSum = 0, HullSum = 0;
    uint64 PlayerDamageSum = 0, EnemyDamageSum = 0, ShotsSum = 0, HitsSum = 0;
    int64 PlayerShipLossesSum = 0, EnemyShipLossesSum = 0;
    int64 PlayerCrewStartSum = 0, PlayerCrewEndSum = 0;
    int64 EnemyCrewStartSum = 0, EnemyCrewEndSum = 0;
    std::vector<uint64> TickSamples, DamageSamples;

    void Add(const FBattleOutcome& Outcome)
    {
        ++Battles;
        if (Outcome.bPlayerWin) { ++Wins; }
        else if (Outcome.bEnemyWin) { ++Losses; }
        else { ++Draws; }
        TicksSum += Outcome.Ticks;
        TickSamples.push_back(Outcome.Ticks);
        const uint64 TotalDamage = Outcome.TotalDamage();
        DamageSum += TotalDamage;
        DamageSamples.push_back(TotalDamage);
        ShieldSum += Outcome.PlayerShieldDamage;
        HullSum += Outcome.PlayerHullDamage;
        PlayerDamageSum += Outcome.PlayerShieldDamage + Outcome.PlayerHullDamage;
        EnemyDamageSum += Outcome.EnemyShieldDamage + Outcome.EnemyHullDamage;
        ShotsSum += Outcome.PlayerShots;
        HitsSum += Outcome.PlayerHits;
        PlayerShipLossesSum += Outcome.PlayerShipLosses;
        EnemyShipLossesSum += Outcome.EnemyShipLosses;
        PlayerCrewStartSum += Outcome.PlayerCrewStart;
        PlayerCrewEndSum += Outcome.PlayerCrewEnd;
        EnemyCrewStartSum += Outcome.EnemyCrewStart;
        EnemyCrewEndSum += Outcome.EnemyCrewEnd;
    }
    double WinRate() const { return Battles ? double(Wins) / double(Battles) : 0.0; }
    double DrawRate() const { return Battles ? double(Draws) / double(Battles) : 0.0; }
    double MeanTicks() const { return Battles ? double(TicksSum) / double(Battles) : 0.0; }
    double MeanDamage() const { return Battles ? double(DamageSum) / double(Battles) : 0.0; }
    double MeanShield() const { return Battles ? double(ShieldSum) / double(Battles) : 0.0; }
    double MeanHull() const { return Battles ? double(HullSum) / double(Battles) : 0.0; }
    double MeanPlayerDamage() const { return Battles ? double(PlayerDamageSum) / double(Battles) : 0.0; }
    double MeanEnemyDamage() const { return Battles ? double(EnemyDamageSum) / double(Battles) : 0.0; }
    double MeanShots() const { return Battles ? double(ShotsSum) / double(Battles) : 0.0; }
    double MeanHits() const { return Battles ? double(HitsSum) / double(Battles) : 0.0; }
    double MeanPlayerShipLosses() const { return Battles ? double(PlayerShipLossesSum) / double(Battles) : 0.0; }
    double MeanEnemyShipLosses() const { return Battles ? double(EnemyShipLossesSum) / double(Battles) : 0.0; }
    double MeanPlayerCrewStart() const { return Battles ? double(PlayerCrewStartSum) / double(Battles) : 0.0; }
    double MeanPlayerCrewEnd() const { return Battles ? double(PlayerCrewEndSum) / double(Battles) : 0.0; }
    double MeanPlayerCrewDelta() const { return MeanPlayerCrewStart() - MeanPlayerCrewEnd(); }
    double MeanEnemyCrewStart() const { return Battles ? double(EnemyCrewStartSum) / double(Battles) : 0.0; }
    double MeanEnemyCrewEnd() const { return Battles ? double(EnemyCrewEndSum) / double(Battles) : 0.0; }
    double MeanEnemyCrewDelta() const { return MeanEnemyCrewStart() - MeanEnemyCrewEnd(); }
    uint64 MedianTicks() const { return Percentile(TickSamples, .5); }
    uint64 P10Ticks() const { return Percentile(TickSamples, .1); }
    uint64 P90Ticks() const { return Percentile(TickSamples, .9); }
    uint64 MedianDamage() const { return Percentile(DamageSamples, .5); }
    uint64 P10Damage() const { return Percentile(DamageSamples, .1); }
    uint64 P90Damage() const { return Percentile(DamageSamples, .9); }
};

struct FInterval
{
    double Low = 0.0, High = 0.0;
};

FInterval Wilson95(int64 Wins, int64 Battles)
{
    FInterval Result;
    if (Battles <= 0) { return Result; }
    constexpr double Z = 1.959963984540054;
    const double N = double(Battles);
    const double P = double(Wins) / N;
    const double Denominator = 1.0 + Z * Z / N;
    const double Centre = (P + Z * Z / (2.0 * N)) / Denominator;
    const double Margin = Z * std::sqrt((P * (1.0 - P) + Z * Z / (4.0 * N)) / N) / Denominator;
    Result.Low = std::max(0.0, Centre - Margin);
    Result.High = std::min(1.0, Centre + Margin);
    return Result;
}

FString JsonEscape(FString Value)
{
    Value.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
    Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"), TEXT("\\r"));
    Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
    return Value;
}

FString Number(double Value) { return FString::Printf(TEXT("%.6f"), Value); }

FString StatsJson(const FStats& Stats)
{
    const FInterval Ci = Wilson95(Stats.Wins, Stats.Battles);
    return FString::Printf(TEXT(
        "{\"battles\":%lld,\"wins\":%lld,\"losses\":%lld,\"draws\":%lld,"
        "\"winRate\":%s,\"drawRate\":%s,\"wilson95\":[%s,%s],"
        "\"meanTicks\":%s,\"medianTicks\":%llu,\"p10Ticks\":%llu,\"p90Ticks\":%llu,"
        "\"meanDamage\":%s,\"medianDamage\":%llu,\"p10Damage\":%llu,\"p90Damage\":%llu,"
        "\"meanShieldDamage\":%s,\"meanHullDamage\":%s,"
        "\"meanPlayerDamage\":%s,\"meanEnemyDamage\":%s,"
        "\"meanShots\":%s,\"meanHits\":%s,"
        "\"meanPlayerShipLosses\":%s,\"meanEnemyShipLosses\":%s,"
        "\"meanPlayerCrewStart\":%s,\"meanPlayerCrewEnd\":%s,\"meanPlayerCrewDelta\":%s,"
        "\"meanEnemyCrewStart\":%s,\"meanEnemyCrewEnd\":%s,\"meanEnemyCrewDelta\":%s}"),
        static_cast<long long>(Stats.Battles), static_cast<long long>(Stats.Wins),
        static_cast<long long>(Stats.Losses), static_cast<long long>(Stats.Draws),
        *Number(Stats.WinRate()), *Number(Stats.DrawRate()), *Number(Ci.Low), *Number(Ci.High),
        *Number(Stats.MeanTicks()), Stats.MedianTicks(), Stats.P10Ticks(), Stats.P90Ticks(),
        *Number(Stats.MeanDamage()), Stats.MedianDamage(), Stats.P10Damage(), Stats.P90Damage(),
        *Number(Stats.MeanShield()), *Number(Stats.MeanHull()),
        *Number(Stats.MeanPlayerDamage()), *Number(Stats.MeanEnemyDamage()),
        *Number(Stats.MeanShots()), *Number(Stats.MeanHits()),
        *Number(Stats.MeanPlayerShipLosses()), *Number(Stats.MeanEnemyShipLosses()),
        *Number(Stats.MeanPlayerCrewStart()), *Number(Stats.MeanPlayerCrewEnd()), *Number(Stats.MeanPlayerCrewDelta()),
        *Number(Stats.MeanEnemyCrewStart()), *Number(Stats.MeanEnemyCrewEnd()), *Number(Stats.MeanEnemyCrewDelta()));
}

FString StatsCsvHeader()
{
    return TEXT("battles,wins,losses,draws,winRate,drawRate,wilsonLow,wilsonHigh,"
        "meanTicks,medianTicks,p10Ticks,p90Ticks,meanDamage,medianDamage,p10Damage,p90Damage,"
        "meanShieldDamage,meanHullDamage,meanPlayerDamage,meanEnemyDamage,meanShots,meanHits,"
        "meanPlayerShipLosses,meanEnemyShipLosses,meanPlayerCrewStart,meanPlayerCrewEnd,meanPlayerCrewDelta,"
        "meanEnemyCrewStart,meanEnemyCrewEnd,meanEnemyCrewDelta");
}

FString StatsCsv(const FStats& Stats)
{
    const FInterval Ci = Wilson95(Stats.Wins, Stats.Battles);
    return FString::Printf(TEXT("%lld,%lld,%lld,%lld,%.4f,%.4f,%.4f,%.4f,%.2f,%llu,%llu,%llu,"
        "%.2f,%llu,%llu,%llu,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f"),
        static_cast<long long>(Stats.Battles), static_cast<long long>(Stats.Wins),
        static_cast<long long>(Stats.Losses), static_cast<long long>(Stats.Draws),
        Stats.WinRate(), Stats.DrawRate(), Ci.Low, Ci.High,
        Stats.MeanTicks(), Stats.MedianTicks(), Stats.P10Ticks(), Stats.P90Ticks(),
        Stats.MeanDamage(), Stats.MedianDamage(), Stats.P10Damage(), Stats.P90Damage(),
        Stats.MeanShield(), Stats.MeanHull(), Stats.MeanPlayerDamage(), Stats.MeanEnemyDamage(),
        Stats.MeanShots(), Stats.MeanHits(),
        Stats.MeanPlayerShipLosses(), Stats.MeanEnemyShipLosses(),
        Stats.MeanPlayerCrewStart(), Stats.MeanPlayerCrewEnd(), Stats.MeanPlayerCrewDelta(),
        Stats.MeanEnemyCrewStart(), Stats.MeanEnemyCrewEnd(), Stats.MeanEnemyCrewDelta());
}

FString CsvCell(const FString& Value)
{
    FString Copy = Value;
    Copy.ReplaceInline(TEXT("\""), TEXT("\"\""));
    return TEXT("\"") + Copy + TEXT("\"");
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignBalanceMatrixTest,
    "Pax.Campaign.Balance.CampaignMatrix",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignBalanceMatrixTest::RunTest(const FString&)
{
    const FOptions Options = ReadOptions();
    TArray<FRaceProfile> Races;
    FString Error;
    if (!BuildRaceProfiles(Races, Error)) { AddError(Error); return false; }
    for (const FRaceProfile& Profile : Races)
    {
        const auto* Hull = FPaxCampaignCatalog::Hull(Profile.Design.HullId, 1);
        FString Modules;
        for (int32 ModuleId : Profile.Design.ModuleIds)
        {
            if (const auto* Module = FPaxCampaignCatalog::Module(ModuleId, 1))
            {
                Modules += FString::Printf(TEXT("%s%s(%d)"), Modules.IsEmpty() ? TEXT("") : TEXT(","),
                    UTF8_TO_TCHAR(Module->Key.c_str()), Module->Slots);
            }
        }
        const int32 Slots = Hull ? Hull->ModuleSlots : 0;
        AddInfo(FString::Printf(TEXT("RACE_PROFILE %s hull=%s slots=%d modules=%s"),
            *Profile.Name, Hull ? UTF8_TO_TCHAR(Hull->Key.c_str()) : TEXT("?"), Slots, *Modules));
    }
    const int32 RaceCount = Races.Num();
    if (!TestEqual(TEXT("The race catalog is the production expanded catalog"), RaceCount, 3)) { return false; }
    TestEqual(TEXT("The tactic catalog contains all four doctrines"), TacticCount, 4);

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    if (!TestNotNull(TEXT("Actual campaign subsystem matrix facade"), Session.Get())) { return false; }

    const int32 CellCount = RaceCount * RaceCount * TacticCount * TacticCount;
    const int32 SampleCount = CellCount * Options.SeedsPerCell;
    std::vector<FStats> Cells(static_cast<size_t>(CellCount));
    std::vector<FStats> RaceTactics(static_cast<size_t>(RaceCount * TacticCount));
    std::vector<FStats> RacesStats(static_cast<size_t>(RaceCount));
    std::vector<FStats> TacticsStats(static_cast<size_t>(TacticCount));
    std::vector<FStats> RacePairs(static_cast<size_t>(RaceCount * RaceCount));
    std::vector<FStats> TacticPairs(static_cast<size_t>(TacticCount * TacticCount));
    FStats Totals;
    struct FSidePair
    {
        bool bFirstValid = false, bSecondValid = false;
        bool bFirstPlayerWin = false, bFirstDraw = false;
        bool bSecondPlayerWin = false, bSecondDraw = false;
    };
    std::vector<FSidePair> SidePairs(static_cast<size_t>(SampleCount));
    int32 Invalid = 0, DeterminismFailures = 0, DeterminismComparisons = 0;
    int32 SideSwapMismatches = 0, SideSwapComparisons = 0;
    TArray<FString> Failures;

    const auto CellIndex = [RaceCount](int32 PlayerRace, int32 EnemyRace, int32 PlayerTactic, int32 EnemyTactic)
    {
        return (((PlayerRace * RaceCount + EnemyRace) * TacticCount + PlayerTactic) * TacticCount + EnemyTactic);
    };

    for (int32 PlayerRace = 0; PlayerRace < RaceCount; ++PlayerRace)
    {
        for (int32 EnemyRace = 0; EnemyRace < RaceCount; ++EnemyRace)
        {
            for (int32 PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
            {
                for (int32 EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                {
                    const int32 Cell = CellIndex(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic);
                    for (int32 Sample = 0; Sample < Options.SeedsPerCell; ++Sample)
                    {
                        const uint32 Seed = DeriveSeed(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic, Sample);
                        for (int32 Side = 0; Side < 2; ++Side)
                        {
                            FBattleOutcome First;
                            FString FirstError;
                            if (!RunCampaignBattle(*Session, Races, PlayerRace, EnemyRace, PlayerTactic,
                                EnemyTactic, Seed, Side == 1, First, FirstError))
                            {
                                ++Invalid;
                                if (Failures.Num() < 8)
                                {
                                    Failures.Add(FString::Printf(TEXT("%s/%s %s vs %s seed=%u side=%d: %s"),
                                        *Races[PlayerRace].Name, *Races[EnemyRace].Name,
                                        TacticName(PlayerTactic), TacticName(EnemyTactic), Seed, Side, *FirstError));
                                }
                                continue;
                            }
                            FBattleOutcome Second;
                            FString SecondError;
                            const bool bSecondValid = RunCampaignBattle(*Session, Races, PlayerRace, EnemyRace,
                                PlayerTactic, EnemyTactic, Seed, Side == 1, Second, SecondError);
                            ++DeterminismComparisons;
                            if (!bSecondValid || !SameOutcome(First, Second))
                            {
                                ++DeterminismFailures;
                                if (Failures.Num() < 8)
                                {
                                    Failures.Add(FString::Printf(TEXT("Determinism mismatch %s/%s %s vs %s seed=%u side=%d firstHash=%llu secondHash=%llu"),
                                        *Races[PlayerRace].Name, *Races[EnemyRace].Name,
                                        TacticName(PlayerTactic), TacticName(EnemyTactic), Seed, Side,
                                        First.StateHash, Second.StateHash));
                                }
                            }
                            const int32 SampleIndex = Cell * Options.SeedsPerCell + Sample;
                            FSidePair& Pair = SidePairs[static_cast<size_t>(SampleIndex)];
                            if (Side == 0)
                            {
                                Pair.bFirstValid = true;
                                Pair.bFirstPlayerWin = First.bPlayerWin;
                                Pair.bFirstDraw = First.bDraw;
                            }
                            else
                            {
                                Pair.bSecondValid = true;
                                Pair.bSecondPlayerWin = First.bPlayerWin;
                                Pair.bSecondDraw = First.bDraw;
                                if (Pair.bFirstValid && Pair.bSecondValid)
                                {
                                    ++SideSwapComparisons;
                                    if (Pair.bFirstPlayerWin != Pair.bSecondPlayerWin
                                        || Pair.bFirstDraw != Pair.bSecondDraw)
                                    {
                                        ++SideSwapMismatches;
                                    }
                                }
                            }
                            Cells[static_cast<size_t>(Cell)].Add(First);
                            RaceTactics[static_cast<size_t>(PlayerRace * TacticCount + PlayerTactic)].Add(First);
                            RacesStats[static_cast<size_t>(PlayerRace)].Add(First);
                            TacticsStats[static_cast<size_t>(PlayerTactic)].Add(First);
                            RacePairs[static_cast<size_t>(PlayerRace * RaceCount + EnemyRace)].Add(First);
                            TacticPairs[static_cast<size_t>(PlayerTactic * TacticCount + EnemyTactic)].Add(First);
                            Totals.Add(First);
                        }
                    }
                }
            }
        }
    }

    FString Json;
    Json += TEXT("{\n");
    Json += FString::Printf(TEXT("  \"schema\": 1,\n"));
    Json += FString::Printf(TEXT("  \"methodology\": {\"path\":\"UPaxCampaignSubsystem\",\"seedBase\":%u,"
        "\"seedsPerCell\":%d,\"sides\":2,\"maxTicks\":%d,\"raceSource\":\"FPaxCampaignCatalog::ExpandedRaces\","
        "\"tacticSource\":\"EPaxCampaignTactic\",\"clock\":\"AdvanceForTesting\"},\n"),
        MatrixSeedBase, Options.SeedsPerCell, MaxTicks);
    Json += TEXT("  \"races\": [");
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        Json += (Race ? TEXT(",") : TEXT("")) + FString::Printf(TEXT("\"%s\""), *JsonEscape(Races[Race].Name));
    }
    Json += TEXT("],\n  \"tactics\": [");
    for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        Json += (Tactic ? TEXT(",") : TEXT("")) + FString::Printf(TEXT("\"%s\""), TacticKey(Tactic));
    }
    Json += TEXT("],\n");
    const double SideAgreement = SideSwapComparisons ? 1.0 - double(SideSwapMismatches) / double(SideSwapComparisons) : 0.0;
    Json += FString::Printf(TEXT("  \"audit\": {\"battles\":%lld,\"invalid\":%d,\"determinismComparisons\":%d,"
        "\"determinismFailures\":%d,\"sideSwapComparisons\":%d,\"sideSwapMismatches\":%d,"
        "\"sideSwapAgreement\":%s},\n"),
        static_cast<long long>(Totals.Battles), Invalid, DeterminismComparisons,
        DeterminismFailures, SideSwapComparisons, SideSwapMismatches, *Number(SideAgreement));
    Json += FString::Printf(TEXT("  \"totals\": %s,\n"), *StatsJson(Totals));
    Json += TEXT("  \"aggregates\": {\n    \"raceTactic\": [");
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            const FStats& Stats = RaceTactics[static_cast<size_t>(Race * TacticCount + Tactic)];
            Json += FString::Printf(TEXT("%s{\"race\":\"%s\",\"tactic\":\"%s\",\"stats\":%s}"),
                (Race || Tactic) ? TEXT(",") : TEXT(""), *JsonEscape(Races[Race].Name), TacticKey(Tactic),
                *StatsJson(Stats));
        }
    }
    Json += TEXT("],\n    \"races\": [");
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        Json += FString::Printf(TEXT("%s{\"race\":\"%s\",\"stats\":%s}"), Race ? TEXT(",") : TEXT(""),
            *JsonEscape(Races[Race].Name), *StatsJson(RacesStats[static_cast<size_t>(Race)]));
    }
    Json += TEXT("],\n    \"tactics\": [");
    for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        Json += FString::Printf(TEXT("%s{\"tactic\":\"%s\",\"stats\":%s}"), Tactic ? TEXT(",") : TEXT(""),
            TacticKey(Tactic), *StatsJson(TacticsStats[static_cast<size_t>(Tactic)]));
    }
    Json += TEXT("],\n    \"racePairs\": [");
    bool bFirstPair = true;
    for (int32 PlayerRace = 0; PlayerRace < RaceCount; ++PlayerRace)
    {
        for (int32 EnemyRace = 0; EnemyRace < RaceCount; ++EnemyRace)
        {
            Json += FString::Printf(TEXT("%s{\"playerRace\":\"%s\",\"enemyRace\":\"%s\",\"stats\":%s}"),
                bFirstPair ? TEXT("") : TEXT(","), *JsonEscape(Races[PlayerRace].Name),
                *JsonEscape(Races[EnemyRace].Name),
                *StatsJson(RacePairs[static_cast<size_t>(PlayerRace * RaceCount + EnemyRace)]));
            bFirstPair = false;
        }
    }
    Json += TEXT("],\n    \"tacticPairs\": [");
    bFirstPair = true;
    for (int32 PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
    {
        for (int32 EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
        {
            Json += FString::Printf(TEXT("%s{\"playerTactic\":\"%s\",\"enemyTactic\":\"%s\",\"stats\":%s}"),
                bFirstPair ? TEXT("") : TEXT(","), TacticKey(PlayerTactic), TacticKey(EnemyTactic),
                *StatsJson(TacticPairs[static_cast<size_t>(PlayerTactic * TacticCount + EnemyTactic)]));
            bFirstPair = false;
        }
    }
    Json += TEXT("]\n  },\n  \"cells\": [");
    bFirstPair = true;
    for (int32 PlayerRace = 0; PlayerRace < RaceCount; ++PlayerRace)
    {
        for (int32 EnemyRace = 0; EnemyRace < RaceCount; ++EnemyRace)
        {
            for (int32 PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
            {
                for (int32 EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                {
                    const FStats& Stats = Cells[static_cast<size_t>(CellIndex(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic))];
                    Json += FString::Printf(TEXT("%s{\"playerRace\":\"%s\",\"enemyRace\":\"%s\","
                        "\"playerTactic\":\"%s\",\"enemyTactic\":\"%s\",\"stats\":%s}"),
                        bFirstPair ? TEXT("") : TEXT(","), *JsonEscape(Races[PlayerRace].Name),
                        *JsonEscape(Races[EnemyRace].Name), TacticKey(PlayerTactic), TacticKey(EnemyTactic),
                        *StatsJson(Stats));
                    bFirstPair = false;
                }
            }
        }
    }
    Json += TEXT("],\n  \"pathologies\": [");

    TArray<FString> Pathologies;
    const auto AddPathology = [&Pathologies](const FString& Id, const FString& Message)
    {
        Pathologies.Add(Id + TEXT(": ") + Message);
    };
    if (Invalid > 0) { AddPathology(TEXT("invalid-battles"), FString::Printf(TEXT("%d battles did not resolve"), Invalid)); }
    if (DeterminismFailures > 0)
    {
        AddPathology(TEXT("determinism"), FString::Printf(TEXT("%d/%d duplicate battles differ"),
            DeterminismFailures, DeterminismComparisons));
    }
    if (Totals.Draws > Totals.Battles / 20)
    {
        AddPathology(TEXT("draws"), FString::Printf(TEXT("%lld draws in %lld battles"), Totals.Draws, Totals.Battles));
    }
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            const FStats& Stats = RaceTactics[static_cast<size_t>(Race * TacticCount + Tactic)];
            if (Stats.Battles && (Stats.WinRate() < .35 || Stats.WinRate() > .65))
            {
                AddPathology(TEXT("race-tactic-dominance"), FString::Printf(TEXT("%s/%s = %.1f%%"),
                    *Races[Race].Name, TacticName(Tactic), Stats.WinRate() * 100.0));
            }
        }
    }
    for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        const FStats& Stats = TacticsStats[static_cast<size_t>(Tactic)];
        if (Stats.Battles && (Stats.WinRate() < .35 || Stats.WinRate() > .65))
        {
            AddPathology(TEXT("tactic-dominance"), FString::Printf(TEXT("%s = %.1f%%"),
                TacticName(Tactic), Stats.WinRate() * 100.0));
        }
    }
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        const FStats& Stats = RacesStats[static_cast<size_t>(Race)];
        if (Stats.Battles && (Stats.WinRate() < .35 || Stats.WinRate() > .65))
        {
            AddPathology(TEXT("race-dominance"), FString::Printf(TEXT("%s = %.1f%%"),
                *Races[Race].Name, Stats.WinRate() * 100.0));
        }
    }
    int32 ExtremeCells = 0;
    FString ExtremeEvidence;
    for (int32 PlayerRace = 0; PlayerRace < RaceCount; ++PlayerRace)
    {
        for (int32 EnemyRace = 0; EnemyRace < RaceCount; ++EnemyRace)
        {
            for (int32 PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
            {
                for (int32 EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                {
                    const FStats& Stats = Cells[static_cast<size_t>(CellIndex(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic))];
                    const FInterval CellCi = Wilson95(Stats.Wins, Stats.Battles);
                    // A raw 59/64 cell is not evidence of a 90%+ win rate: its
                    // interval still crosses the band. Only a cell whose whole
                    // 95% interval lies beyond the band is a regression-worthy
                    // hard counter. Zero-win cells still trip this rule.
                    if (Stats.Battles >= 16 && (CellCi.High < .10 || CellCi.Low > .90))
                    {
                        ++ExtremeCells;
                        if (ExtremeEvidence.IsEmpty())
                        {
                            ExtremeEvidence = FString::Printf(TEXT("%s/%s %s vs %s = %.1f%% [%.1f, %.1f]"),
                                *Races[PlayerRace].Name, *Races[EnemyRace].Name,
                                TacticName(PlayerTactic), TacticName(EnemyTactic), Stats.WinRate() * 100.0,
                                CellCi.Low * 100.0, CellCi.High * 100.0);
                        }
                    }
                }
            }
        }
    }
    if (ExtremeCells > 0)
    {
        AddPathology(TEXT("cell-extremes"), FString::Printf(TEXT("%d cells with 95%% CI outside 10-90%% (%s)"),
            ExtremeCells, *ExtremeEvidence));
    }
    if (Totals.TickSamples.size() > 1 && *std::min_element(Totals.TickSamples.begin(), Totals.TickSamples.end())
        == *std::max_element(Totals.TickSamples.begin(), Totals.TickSamples.end()))
    {
        AddPathology(TEXT("constant-round-length"), TEXT("every battle ended on the same tick"));
    }
    int32 ZeroDamageBattles = 0;
    for (const FStats& Stats : Cells)
    {
        // The cell only exposes samples through its distribution; use the p10 as
        // the lower-bound evidence. A zero minimum is explicit in the raw matrix.
        for (uint64 Damage : Stats.DamageSamples) { if (Damage == 0) { ++ZeroDamageBattles; } }
    }
    if (ZeroDamageBattles > 0)
    {
        AddPathology(TEXT("zero-damage"), FString::Printf(TEXT("%d battles ended without damage"), ZeroDamageBattles));
    }
    double TacticPairMin = 1.0, TacticPairMax = 0.0;
    for (const FStats& Stats : TacticPairs)
    {
        if (!Stats.Battles) { continue; }
        TacticPairMin = std::min(TacticPairMin, Stats.WinRate());
        TacticPairMax = std::max(TacticPairMax, Stats.WinRate());
    }
    if (TacticPairMax - TacticPairMin < .02)
    {
        AddPathology(TEXT("decisionless"), TEXT("every tactic pairing is within two percentage points"));
    }
    // Side agreement is reported as an audit signal, not a pass/fail rule: the
    // two sides deliberately field different races, so a lower agreement is
    // expected and must not be mistaken for nondeterminism. Determinism itself
    // is guaranteed above by the duplicate same-seed comparison.
    if (Options.SeedsPerCell < 2)
    {
        AddPathology(TEXT("low-sample"), TEXT("fewer than two seeds per cell cannot support a balance statement"));
    }

    for (int32 Index = 0; Index < Pathologies.Num(); ++Index)
    {
        if (Index) { Json += TEXT(","); }
        Json += TEXT("\"");
        Json += JsonEscape(Pathologies[Index]);
        Json += TEXT("\"");
    }
    Json += TEXT("],\n");
    Json += FString::Printf(TEXT("  \"pass\": %s\n}\n"),
        (Pathologies.Num() == 0 && Invalid == 0 && DeterminismFailures == 0) ? TEXT("true") : TEXT("false"));

    FString CellsCsv = TEXT("playerRace,enemyRace,playerTactic,enemyTactic,") + StatsCsvHeader() + TEXT("\r\n");
    for (int32 PlayerRace = 0; PlayerRace < RaceCount; ++PlayerRace)
    {
        for (int32 EnemyRace = 0; EnemyRace < RaceCount; ++EnemyRace)
        {
            for (int32 PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
            {
                for (int32 EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                {
                    const FStats& Stats = Cells[static_cast<size_t>(CellIndex(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic))];
                    CellsCsv += FString::Printf(TEXT("%s,%s,%s,%s,%s\r\n"), *CsvCell(Races[PlayerRace].Name),
                        *CsvCell(Races[EnemyRace].Name), TacticKey(PlayerTactic), TacticKey(EnemyTactic), *StatsCsv(Stats));
                }
            }
        }
    }
    FString RaceTacticCsv = TEXT("playerRace,playerTactic,") + StatsCsvHeader() + TEXT("\r\n");
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            RaceTacticCsv += FString::Printf(TEXT("%s,%s,%s\r\n"), *CsvCell(Races[Race].Name), TacticKey(Tactic),
                *StatsCsv(RaceTactics[static_cast<size_t>(Race * TacticCount + Tactic)]));
        }
    }
    FString TacticsCsv = TEXT("tactic,") + StatsCsvHeader() + TEXT("\r\n");
    for (int32 Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        TacticsCsv += FString::Printf(TEXT("%s,%s\r\n"), TacticKey(Tactic),
            *StatsCsv(TacticsStats[static_cast<size_t>(Tactic)]));
    }
    FString RacesCsv = TEXT("race,") + StatsCsvHeader() + TEXT("\r\n");
    for (int32 Race = 0; Race < RaceCount; ++Race)
    {
        RacesCsv += FString::Printf(TEXT("%s,%s\r\n"), *CsvCell(Races[Race].Name),
            *StatsCsv(RacesStats[static_cast<size_t>(Race)]));
    }

    IFileManager::Get().MakeDirectory(*Options.OutputDirectory, true);
    const FString JsonPath = FPaths::Combine(Options.OutputDirectory, TEXT("campaign-balance-summary.json"));
    const FString CellsPath = FPaths::Combine(Options.OutputDirectory, TEXT("campaign-balance-cells.csv"));
    const FString RaceTacticPath = FPaths::Combine(Options.OutputDirectory, TEXT("campaign-balance-race-tactics.csv"));
    const FString TacticsPath = FPaths::Combine(Options.OutputDirectory, TEXT("campaign-balance-tactics.csv"));
    const FString RacesPath = FPaths::Combine(Options.OutputDirectory, TEXT("campaign-balance-races.csv"));
    TestTrue(TEXT("The campaign matrix JSON is written"), FFileHelper::SaveStringToFile(Json, *JsonPath));
    TestTrue(TEXT("The campaign matrix cell CSV is written"), FFileHelper::SaveStringToFile(CellsCsv, *CellsPath));
    TestTrue(TEXT("The campaign matrix race/tactic CSV is written"), FFileHelper::SaveStringToFile(RaceTacticCsv, *RaceTacticPath));
    TestTrue(TEXT("The campaign matrix tactic CSV is written"), FFileHelper::SaveStringToFile(TacticsCsv, *TacticsPath));
    TestTrue(TEXT("The campaign matrix race CSV is written"), FFileHelper::SaveStringToFile(RacesCsv, *RacesPath));

    AddInfo(FString::Printf(TEXT("CAMPAIGN_MATRIX battles=%lld cells=%d seeds=%d sides=2 draws=%lld invalid=%d determinism=%d/%d sideSwap=%.1f%% path=%s"),
        static_cast<long long>(Totals.Battles), CellCount, Options.SeedsPerCell,
        static_cast<long long>(Totals.Draws), Invalid, DeterminismFailures, DeterminismComparisons,
        SideAgreement * 100.0, *JsonPath));
    for (const FString& Failure : Failures) { AddError(Failure); }
    TestEqual(TEXT("The full campaign matrix resolves"), Invalid, 0);
    TestEqual(TEXT("Same seed and side reproduce the same campaign state and result"), DeterminismFailures, 0);
    int32 IncompleteCells = 0;
    for (const FStats& Stats : Cells)
        if (Stats.Battles != static_cast<int64>(Options.SeedsPerCell) * 2) { ++IncompleteCells; }
    TestEqual(TEXT("Every matrix cell contains both sides of every seed"), IncompleteCells, 0);
    int32 EmptyRaceTactics = 0;
    for (const FStats& Stats : RaceTactics)
        if (Stats.Battles == 0 || Stats.Wins == 0 || Stats.Losses == 0) { ++EmptyRaceTactics; }
    TestEqual(TEXT("Every race/tactic combination has measured wins and losses"), EmptyRaceTactics, 0);
    TestTrue(TEXT("No matrix pathology is present"), Pathologies.IsEmpty());
    for (const FString& Pathology : Pathologies) { AddError(Pathology); }
    return Invalid == 0 && DeterminismFailures == 0 && Pathologies.IsEmpty();
}
