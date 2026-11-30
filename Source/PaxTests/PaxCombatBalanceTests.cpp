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
    uint64 PlayerShots = 0, PlayerHits = 0, EnemyShots = 0, EnemyHits = 0;
};
bool RunTacticBattle(int32 RaceIndex, EPaxCampaignTactic PlayerTactic, EPaxCampaignTactic EnemyTactic,
    bool bMirrorRace, FPaxTacticBattleResult& Out, FString& Error, bool bSwapSides = false)
{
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
    const auto* PlayerDesign = Game.FindDesign(1, 1);
    // A mirrored matchup must differ only by tactic. Using the hostile starter
    // design here would silently mix hull and loadout differences into balance.
    const auto* EnemyDesign = bMirrorRace ? PlayerDesign : Game.FindDesign(3, 1);
    if (!PlayerDesign || !EnemyDesign) { Error = TEXT("Starter designs missing"); return false; }
    const int32 PlayerIdBase = bSwapSides ? 4 : 1;
    const int32 EnemyIdBase = bSwapSides ? 1 : 4;
    for (int32 ShipIndex = 0; ShipIndex != 6; ++ShipIndex)
    {
        const bool bPlayer = bSwapSides ? ShipIndex >= 3 : ShipIndex < 3;
        const int32 SideIndex = ShipIndex % 3;
        const auto* Design = bPlayer ? PlayerDesign : EnemyDesign;
        FPaxCampaignShip Ship;
        Ship.Id = (bPlayer ? PlayerIdBase : EnemyIdBase) + SideIndex;
        Ship.OwnerEmpireId = bPlayer ? PlayerEmpire : EnemyEmpire; Ship.SystemId = 1;
        Ship.DesignId = Design->Id; Ship.DesignRevision = Design->Revision;
        Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Design);
        Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Design);
        Ship.BattleX = (bPlayer ? PlayerSign : -PlayerSign) * (1000 + 200 * SideIndex);
        Ship.BattleY = (SideIndex - 1) * 500;
        State.Ships.push_back(Ship);
    }
    State.NextShipId = 7;
    Game.AdvanceTicks(1);
    // Battle assembly applies fleet formations. Re-anchor both sides inside the
    // shortest weapon envelope so the matrix measures tactics, not approach time.
    for (int32 ShipIndex = 0; ShipIndex != 6; ++ShipIndex)
    {
        auto& Ship = State.Ships[ShipIndex];
        const bool bPlayer = bSwapSides ? ShipIndex >= 3 : ShipIndex < 3;
        const int32 SideIndex = ShipIndex % 3;
        // Start outside the opening weapon envelope. A close start made the first
        // activation decide nearly every duel before a stance could express itself.
        Ship.BattleX = (bPlayer ? PlayerSign : -PlayerSign) * (1800 + 100 * SideIndex);
        Ship.BattleY = (SideIndex - 1) * 300;
    }
    for (int32 Offset = 0; Offset != 3; ++Offset)
    {
        const auto Result = Game.DoTactic(PlayerEmpire, PlayerIdBase + Offset, PlayerTactic);
        if (!Result.Ok()) { Error = UTF8_TO_TCHAR(Result.Message.c_str()); return false; }
    }
    for (int32 Offset = 0; Offset != 3; ++Offset)
    {
        const auto Result = Game.DoTactic(EnemyEmpire, EnemyIdBase + Offset, EnemyTactic);
        if (!Result.Ok()) { Error = UTF8_TO_TCHAR(Result.Message.c_str()); return false; }
    }
    for (int32 Tick = 0; Tick != 1920 && Game.GetBattleReports().empty(); ++Tick) { Game.AdvanceTicks(1); }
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
        TestEqual(TEXT("Catalog torpedo damage comes from the balance layer"), Torpedo8->Damage, BalanceTorpedo->Damage);
        TestEqual(TEXT("Catalog torpedo range comes from the balance layer"), Torpedo8->Range, BalanceTorpedo->Range);
        TestEqual(TEXT("Catalog torpedo cooldown comes from the balance layer"), Torpedo8->CooldownTicks, BalanceTorpedo->CooldownTicks);
    }

    const auto& Budget = FPaxCombatBalance::Budget();
    TestEqual(TEXT("Balance budget drives base hit"), Budget.BaseHitPercent, 76);
    TestTrue(TEXT("TTK target is a real combat length"), Budget.TtkRounds >= 4 && Budget.TtkRounds <= 10);

    FPaxCampaign Domain;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0; // Preserve this versioned format-12 compatibility fixture.
    if (!TestTrue(TEXT("Format-12 campaign starts"), Domain.NewGame(Setup).Ok())) { return false; }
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
    TestEqual(TEXT("Design hull follows the role base"), BaseHull, Corvette->Hull);
    TestEqual(TEXT("Design shield follows the role base"), BaseShield, Corvette->Shield);
    FPaxCampaignDesign Target = Design; Target.Name = "Balance Target";
    const auto Estimate = Domain.EstimateDesignCombat(Design, Target);
    TestTrue(TEXT("TTK estimate is bounded"), Estimate.RoundsToKill >= 1 && Estimate.RoundsToKill <= 999);
    TestTrue(TEXT("Hit chance is a percentage"), Estimate.HitChancePercent >= 0 && Estimate.HitChancePercent <= 100);
    TestEqual(TEXT("Estimate sees the target hull"), Estimate.TargetHull, BaseHull);
    TestEqual(TEXT("Estimate sees the target shield"), Estimate.TargetShield, BaseShield);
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
        TestTrue(FString::Printf(TEXT("%s remains a viable choice across races"), TacticNames[TacticIndex]),
            Wins[TacticIndex] > 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTacticCounterMatrixTest, "Pax.Campaign.Combat.TacticCounterMatrix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTacticCounterMatrixTest::RunTest(const FString&)
{
    const TCHAR* TacticNames[] = {TEXT("Halten"), TEXT("Durchbruch"), TEXT("Schirm"), TEXT("Distanz")};
    const TCHAR* RaceNames[] = {TEXT("Terranisch"), TEXT("Organisch"), TEXT("Kristallin")};
    int32 Wins[4][4] = {};
    int32 Resolved = 0;
    for (int32 RaceIndex = 0; RaceIndex != 3; ++RaceIndex)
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
                    if (!TestTrue(FString::Printf(TEXT("%s: %s against %s on side %d resolves"), RaceNames[RaceIndex],
                        TacticNames[PlayerTactic], TacticNames[EnemyTactic], Side),
                        RunTacticBattle(RaceIndex, static_cast<EPaxCampaignTactic>(PlayerTactic),
                            static_cast<EPaxCampaignTactic>(EnemyTactic), true, Result, Error, Side == 1)))
                    {
                        AddError(Error); return false;
                    }
                    ++Resolved;
                    const bool bPlayerWon = Result.Winner == Result.PlayerEmpire;
                    const bool bEnemyWon = Result.Winner == 1 - Result.PlayerEmpire;
                    if (bPlayerWon) { ++Wins[PlayerTactic][EnemyTactic]; }
                    Row += bPlayerWon ? TEXT("W") : bEnemyWon ? TEXT("L") : TEXT("D");
                    AddInfo(FString::Printf(TEXT("%s P%s/E%s side=%d winner=%d ticks=%llu damage=%llu playerShots=%llu/%llu enemyShots=%llu/%llu"),
                        RaceNames[RaceIndex], TacticNames[PlayerTactic], TacticNames[EnemyTactic], Side, Result.Winner,
                        Result.Ticks, Result.Damage, Result.PlayerShots, Result.PlayerHits, Result.EnemyShots, Result.EnemyHits));
                }
            }
            AddInfo(FString::Printf(TEXT("%s / %s: %s"), RaceNames[RaceIndex], TacticNames[PlayerTactic], *Row));
        }
    }
    TestEqual(TEXT("The complete side-swapped tactic matrix resolves"), Resolved, 96);
    for (int32 TacticIndex = 0; TacticIndex != 4; ++TacticIndex)
    {
        int32 PlayerWins = 0, EnemyWins = 0;
        for (int32 Other = 0; Other != 4; ++Other)
        {
            PlayerWins += Wins[TacticIndex][Other];
            EnemyWins += Wins[Other][TacticIndex];
        }
        const int32 Played = 24; // three races x four opposing stances x two sides
        AddInfo(FString::Printf(TEXT("%s: playerWins=%d/%d (%d%%) beatenBy=%d"), TacticNames[TacticIndex],
            PlayerWins, Played, PlayerWins * 100 / Played, EnemyWins));
        TestTrue(FString::Printf(TEXT("%s has at least one winning counter"), TacticNames[TacticIndex]), PlayerWins > 0);
        TestTrue(FString::Printf(TEXT("%s can be beaten by another tactic"), TacticNames[TacticIndex]), EnemyWins > 0);
        // A stance needs a real niche, not a coin-flip or a dominant pick.
        TestTrue(FString::Printf(TEXT("%s stays inside the 33-67%% viability band"), TacticNames[TacticIndex]),
            PlayerWins >= Played / 3 && PlayerWins <= Played * 2 / 3);
        TestTrue(FString::Printf(TEXT("%s is not unbeatable (at least a third of duels lost)"), TacticNames[TacticIndex]),
            EnemyWins >= Played / 3);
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
    Setup.GalaxyFogOfWarVersion = 0; // The save-header assertion deliberately covers format 12.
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
    if (!TestTrue(TEXT("Format-12 campaign serializes"), Bytes.size() > 28)) { return false; }
    int32 Version = 0;
    FMemory::Memcpy(&Version, Bytes.data() + 8, sizeof(Version));
    TestEqual(TEXT("Save header is format 12"), Version, FPaxCampaign::CombatBalanceFormatVersion);
    FPaxCampaign Reloaded;
    const auto Result = FPaxCampaign::Deserialize(Bytes, Reloaded);
    if (!TestTrue(TEXT("Format-12 campaign deserializes"), Result.Ok())) { AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
    const auto* ReloadedReport = Reloaded.GetBattleReport(Report.BattleId);
    if (!TestNotNull(TEXT("Reloaded per-ship report"), ReloadedReport)) { return false; }
    TestEqual(TEXT("Reloaded participant count"), static_cast<int32>(ReloadedReport->Participants.size()), 2);
    uint64 ReloadedShots = 0;
    for (const auto& Participant : ReloadedReport->Participants) ReloadedShots += Participant.Shots;
    TestEqual(TEXT("Reloaded per-ship shots survive"), ReloadedShots, Shots);
    return true;
}
