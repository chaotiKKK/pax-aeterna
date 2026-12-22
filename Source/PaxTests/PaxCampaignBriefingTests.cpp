#include "Misc/AutomationTest.h"
#include "PaxCampaignBriefing.h"

#include <string>

namespace
{
    const PaxBriefing::FPaxBriefingItem* FindBriefing(const TArray<PaxBriefing::FPaxBriefingItem>& Items,
        PaxBriefing::EPaxBriefingKind Kind, int32 EntityId = -1)
    {
        for (const auto& Item : Items)
        {
            if (Item.Kind == Kind && (EntityId < 0 || Item.EntityId == EntityId))
            {
                return &Item;
            }
        }
        return nullptr;
    }

    int32 FindBriefingIndex(const TArray<PaxBriefing::FPaxBriefingItem>& Items,
        PaxBriefing::EPaxBriefingKind Kind, int32 EntityId = -1)
    {
        for (int32 Index = 0; Index < Items.Num(); ++Index)
        {
            if (Items[Index].Kind == Kind && (EntityId < 0 || Items[Index].EntityId == EntityId))
            {
                return Index;
            }
        }
        return INDEX_NONE;
    }

    int32 FirstCanonicalTechId()
    {
        for (const auto& Tech : FPaxCampaignCatalog::Technologies())
        {
            if (FPaxResearchCatalog::Tech(Tech.Id))
            {
                return Tech.Id;
            }
        }
        return 0;
    }

    FString TechDisplayName(int32 TechId)
    {
        const auto* Tech = FPaxCampaignCatalog::Tech(TechId);
        return Tech ? UTF8_TO_TCHAR(Tech->Name.c_str()) : FString::Printf(TEXT("Projekt #%d"), TechId);
    }

    FString SystemDisplayName(const FPaxCampaign& Domain, int32 SystemId)
    {
        const auto* System = Domain.FindSystem(SystemId);
        return System ? UTF8_TO_TCHAR(System->Name.c_str()) : FString::Printf(TEXT("System #%d"), SystemId);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCommandBriefingTest, "Pax.Campaign.UI.CommandBriefing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCommandBriefingTest::RunTest(const FString&)
{
    FPaxCampaign Domain;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 8;
    Setup.Seed = 42;
    Setup.FrontierSectorVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.ResearchGoalVersion = 2;
    if (!TestTrue(TEXT("The expanded campaign starts for the briefing"), Domain.NewGame(Setup).Ok()))
    {
        return false;
    }

    // The frontier start already uses all available administration capacity.
    const TArray<PaxBriefing::FPaxBriefingItem> Fresh = PaxBriefing::BuildBriefing(Domain, 0, 8);
    TestTrue(TEXT("A blocked frontier start does not advertise an immediate colony"),
        FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::ColonyOpportunity) == nullptr);
    TestTrue(TEXT("Buildings, research and vitals are not invented while nothing is wrong"),
        FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::IncomingBattle) == nullptr
        && FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::LowHull) == nullptr
        && FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::LowSupply) == nullptr
        && FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::IdleShipyard) == nullptr
        && FindBriefing(Fresh, PaxBriefing::EPaxBriefingKind::Research) == nullptr);
    TestEqual(TEXT("A zero limit returns no briefing items"), PaxBriefing::BuildBriefing(Domain, 0, 0).Num(), 0);
    TestEqual(TEXT("A negative limit returns no briefing items"), PaxBriefing::BuildBriefing(Domain, 0, -4).Num(), 0);
    const TArray<PaxBriefing::FPaxBriefingItem> Repeat = PaxBriefing::BuildBriefing(Domain, 0, 8);
    if (!TestEqual(TEXT("Repeated calls return the same number of items"), Repeat.Num(), Fresh.Num()))
    {
        return false;
    }
    for (int32 Index = 0; Index < Fresh.Num(); ++Index)
    {
        TestTrue(TEXT("The briefing order is deterministic"),
            Fresh[Index].Kind == Repeat[Index].Kind && Fresh[Index].EntityId == Repeat[Index].EntityId
            && Fresh[Index].Severity == Repeat[Index].Severity && Fresh[Index].Title == Repeat[Index].Title);
    }

    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    FPaxCampaignEmpire* Player = nullptr;
    for (auto& Empire : State.Empires)
    {
        if (Empire.Id == 0) { Player = &Empire; break; }
    }
    if (!TestNotNull(TEXT("The player empire exists"), Player))
    {
        return false;
    }
    int32 LivingOwnShips = 0;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { ++LivingOwnShips; }
    }
    if (!TestTrue(TEXT("The campaign has at least two living player ships"), LivingOwnShips >= 2))
    {
        return false;
    }
    int32 BattleShipIndex = INDEX_NONE;
    int32 HurtShipIndex = INDEX_NONE;
    for (int32 Index = 0; Index < static_cast<int32>(State.Ships.size()); ++Index)
    {
        const auto& Ship = State.Ships[Index];
        if (Ship.OwnerEmpireId != 0 || Ship.Hull <= 0) { continue; }
        if (BattleShipIndex == INDEX_NONE) { BattleShipIndex = Index; }
        else if (HurtShipIndex == INDEX_NONE) { HurtShipIndex = Index; break; }
    }
    if (!TestTrue(TEXT("Two player ships were selected for staging"), BattleShipIndex != INDEX_NONE && HurtShipIndex != INDEX_NONE))
    {
        return false;
    }
    FPaxCampaignShip& BattleShip = State.Ships[BattleShipIndex];
    FPaxCampaignShip& HurtShip = State.Ships[HurtShipIndex];

    // Stage a damaged, low-supply ship outside combat.
    HurtShip.Hull = FMath::Max(1, HurtShip.MaxHull / 5);
    HurtShip.Ammo = 10;
    HurtShip.Fuel = 10;

    // Stage an active battle with a living player ship in the home system.
    FPaxCampaignBattle Battle;
    Battle.Id = State.NextBattleId++;
    Battle.SystemId = BattleShip.SystemId;
    Battle.bActive = true;
    Battle.WinnerEmpireId = -1;
    Battle.StartedTick = State.Tick;
    Battle.ShipIds = {BattleShip.Id};
    State.Battles.push_back(Battle);
    BattleShip.BattleId = Battle.Id;
    BattleShip.Hull = FMath::Max(1, BattleShip.MaxHull / 5);
    BattleShip.Ammo = 5;
    BattleShip.Fuel = 5;

    // Stage an idle shipyard on the player's home colony.
    FPaxCampaignPlanet* HomePlanet = nullptr;
    for (auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId == 0 && !Planet.bDestroyed) { HomePlanet = &Planet; break; }
    }
    if (!TestNotNull(TEXT("The home colony exists"), HomePlanet))
    {
        return false;
    }
    int32 YardBuildingId = 0;
    for (const auto& Building : FPaxCampaignCatalog::Buildings())
    {
        if (Building.Id == 5 || Building.Key.find("werft") != std::string::npos)
        {
            YardBuildingId = Building.Id;
            break;
        }
    }
    if (TestTrue(TEXT("A shipyard building exists in the catalog"), YardBuildingId > 0))
    {
        HomePlanet->Buildings.push_back({YardBuildingId, 1});
    }
    TestTrue(TEXT("The staged home colony owns a shipyard"), Domain.HasShipyard(0, HomePlanet->Id));

    // Stage a running research project and its goal queue entry.
    const int32 TechId = FirstCanonicalTechId();
    if (!TestTrue(TEXT("A canonical research project exists"), TechId > 0))
    {
        return false;
    }
    Player->ResearchTechId = TechId;
    Player->ResearchGoalQueue = {TechId};
    Player->bResearchPaused = false;

    // Stage short deadlines for both optional crisis systems.
    if (!TestTrue(TEXT("The frontier and free-port sites exist"),
        !State.FrontierSectors.empty() && !State.FreePorts.empty()))
    {
        return false;
    }
    State.FrontierSectors[0].State = EPaxFrontierSectorState::Open;
    State.FrontierSectors[0].DeadlineTick = State.Tick + 200;
    State.FreePorts[0].State = EPaxFreePortState::Contested;
    State.FreePorts[0].RaidDeadlineTick = State.Tick + 100;

    const TArray<PaxBriefing::FPaxBriefingItem> Full = PaxBriefing::BuildBriefing(Domain, 0, 20);
    const auto* BattleItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::IncomingBattle, Battle.Id);
    const auto* RaidItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::FreePortRaid);
    const auto* FrontierItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::FrontierCrisis);
    const auto* LowHullItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::LowHull, HurtShip.Id);
    const auto* LowSupplyItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::LowSupply, HurtShip.Id);
    const auto* YardItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::IdleShipyard, HomePlanet->Id);
    const auto* ResearchItem = FindBriefing(Full, PaxBriefing::EPaxBriefingKind::Research, TechId);
    if (!TestNotNull(TEXT("The active battle is reported"), BattleItem)
        || !TestNotNull(TEXT("The free-port raid deadline is reported"), RaidItem)
        || !TestNotNull(TEXT("The frontier deadline is reported"), FrontierItem)
        || !TestNotNull(TEXT("The damaged ship is reported"), LowHullItem)
        || !TestNotNull(TEXT("The low-supply ship is reported"), LowSupplyItem)
        || !TestNotNull(TEXT("The idle shipyard is reported"), YardItem)
        || !TestNotNull(TEXT("The running research project is reported"), ResearchItem))
    {
        return false;
    }

    TestTrue(TEXT("A battle over an own colony is critical"),
        BattleItem->Severity == PaxBriefing::EPaxBriefingSeverity::Critical
        && BattleItem->Target == PaxBriefing::EPaxBriefingTarget::Battle
        && BattleItem->ActionLabel == TEXT("Gefecht öffnen"));
    TestTrue(TEXT("The battle title names the system and the detail counts the ships"),
        BattleItem->Title.Contains(SystemDisplayName(Domain, Battle.SystemId))
        && BattleItem->Detail.Contains(TEXT("1 eigene Schiffe")));
    TestTrue(TEXT("A critical raid deadline is reported with its target"),
        RaidItem->Severity == PaxBriefing::EPaxBriefingSeverity::Critical
        && RaidItem->Target == PaxBriefing::EPaxBriefingTarget::Empire
        && RaidItem->ActionLabel == TEXT("Reich öffnen")
        && RaidItem->Detail.Contains(TEXT("s")));
    TestTrue(TEXT("A critical frontier deadline is reported with its target"),
        FrontierItem->Severity == PaxBriefing::EPaxBriefingSeverity::Critical
        && FrontierItem->Target == PaxBriefing::EPaxBriefingTarget::Empire
        && FrontierItem->ActionLabel == TEXT("Reich öffnen"));
    TestTrue(TEXT("A ship at 20 percent hull is critical and opens the ship"),
        LowHullItem->Severity == PaxBriefing::EPaxBriefingSeverity::Critical
        && LowHullItem->Target == PaxBriefing::EPaxBriefingTarget::Ship
        && LowHullItem->ActionLabel == TEXT("Schiff öffnen")
        && LowHullItem->Detail.Contains(TEXT("Hülle")));
    TestTrue(TEXT("Low ammunition and fuel are a separate supply warning"),
        LowSupplyItem->Severity == PaxBriefing::EPaxBriefingSeverity::Warning
        && LowSupplyItem->Target == PaxBriefing::EPaxBriefingTarget::Ship
        && LowSupplyItem->Detail.Contains(TEXT("Munition")) && LowSupplyItem->Detail.Contains(TEXT("Treibstoff")));
    TestTrue(TEXT("The idle shipyard opens its planet"),
        YardItem->Severity == PaxBriefing::EPaxBriefingSeverity::Opportunity
        && YardItem->Target == PaxBriefing::EPaxBriefingTarget::Planet
        && YardItem->SecondaryId == HomePlanet->SystemId
        && YardItem->ActionLabel == TEXT("Planet öffnen"));
    TestTrue(TEXT("Running research is informational and names the project and ETA"),
        ResearchItem->Severity == PaxBriefing::EPaxBriefingSeverity::Info
        && ResearchItem->Target == PaxBriefing::EPaxBriefingTarget::Research
        && ResearchItem->Detail.Contains(TechDisplayName(TechId))
        && ResearchItem->Detail.Contains(TEXT("ETA")));
    TestTrue(TEXT("A ship inside an active battle is covered by the battle entry only"),
        FindBriefing(Full, PaxBriefing::EPaxBriefingKind::LowHull, BattleShip.Id) == nullptr
        && FindBriefing(Full, PaxBriefing::EPaxBriefingKind::LowSupply, BattleShip.Id) == nullptr);

    const int32 BattleIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::IncomingBattle, Battle.Id);
    const int32 RaidIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::FreePortRaid);
    const int32 FrontierIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::FrontierCrisis);
    const int32 LowHullIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::LowHull, HurtShip.Id);
    const int32 LowSupplyIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::LowSupply, HurtShip.Id);
    const int32 YardIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::IdleShipyard, HomePlanet->Id);
    const int32 ResearchIndex = FindBriefingIndex(Full, PaxBriefing::EPaxBriefingKind::Research, TechId);
    TestTrue(TEXT("Urgent situations sort before routine items"),
        BattleIndex == 0 && RaidIndex >= 0 && FrontierIndex > RaidIndex && LowHullIndex > FrontierIndex
        && LowSupplyIndex > LowHullIndex && YardIndex > LowSupplyIndex
        && ResearchIndex > YardIndex);

    // Pausing research raises it above routine damage and keeps the paused warning clear.
    Player->bResearchPaused = true;
    const TArray<PaxBriefing::FPaxBriefingItem> Paused = PaxBriefing::BuildBriefing(Domain, 0, 20);
    const auto* PausedItem = FindBriefing(Paused, PaxBriefing::EPaxBriefingKind::Research, TechId);
    if (!TestNotNull(TEXT("Paused research stays in the briefing"), PausedItem))
    {
        return false;
    }
    TestTrue(TEXT("Paused research is a warning with the concrete state"),
        PausedItem->Severity == PaxBriefing::EPaxBriefingSeverity::Warning
        && PausedItem->Title == TEXT("Forschung pausiert")
        && PausedItem->Detail.Contains(TEXT("angehalten")));
    TestTrue(TEXT("Paused research surfaces before low hull and supply"),
        FindBriefingIndex(Paused, PaxBriefing::EPaxBriefingKind::Research, TechId)
        < FindBriefingIndex(Paused, PaxBriefing::EPaxBriefingKind::LowHull, HurtShip.Id));
    Player->bResearchPaused = false;

    const TArray<PaxBriefing::FPaxBriefingItem> TopTwo = PaxBriefing::BuildBriefing(Domain, 0, 2);
    if (!TestEqual(TEXT("MaxItems truncates the briefing"), TopTwo.Num(), 2))
    {
        return false;
    }
    TestTrue(TEXT("Truncation keeps the most urgent items in order"),
        TopTwo[0].Kind == Full[0].Kind && TopTwo[0].EntityId == Full[0].EntityId
        && TopTwo[1].Kind == Full[1].Kind && TopTwo[1].EntityId == Full[1].EntityId);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxActionableColonyBriefingTest, "Pax.Campaign.UI.ActionableColonyBriefing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxActionableColonyBriefingTest::RunTest(const FString&)
{
    for (int32 RaceId : {2, 3, 4})
    {
        FPaxCampaign Domain;
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = true;
        Setup.PhysicalWorldVersion = 1;
        Setup.SystemCount = 8;
        Setup.Seed = 42;
        Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(RaceId);
        if (!TestTrue(TEXT("A faction campaign starts"), Domain.NewGame(Setup).Ok())) { return false; }
        const auto Items = PaxBriefing::BuildBriefing(Domain, 0, 20);
        const auto* Colony = FindBriefing(Items, PaxBriefing::EPaxBriefingKind::ColonyOpportunity);
        if (!TestNotNull(TEXT("A usable starting colony is offered"), Colony)) { return false; }
        TestTrue(TEXT("The opportunity names the system and opens the planet"),
            Colony->Severity == PaxBriefing::EPaxBriefingSeverity::Opportunity
            && Colony->Target == PaxBriefing::EPaxBriefingTarget::Planet
            && Colony->ActionLabel == TEXT("Planet öffnen") && !Colony->Title.IsEmpty());
        int32 ReadyShipId = 0;
        for (const auto& Ship : Domain.GetState().Ships)
        {
            if (Ship.OwnerEmpireId == 0 && Domain.CanColonize(0, Colony->EntityId, Ship.Id).Ok())
            { ReadyShipId = Ship.Id; break; }
        }
        if (!TestTrue(TEXT("The suggested planet can actually be colonized"), ReadyShipId > 0)) { return false; }
        auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
        for (auto& Ship : State.Ships)
        {
            if (Ship.Id == ReadyShipId) { Ship.TransitTicks = 1; }
        }
        TestTrue(TEXT("A ship in transit does not produce an immediate opportunity"),
            FindBriefing(PaxBriefing::BuildBriefing(Domain, 0, 20), PaxBriefing::EPaxBriefingKind::ColonyOpportunity) == nullptr);
        for (auto& Ship : State.Ships)
        {
            if (Ship.Id == ReadyShipId) { Ship.TransitTicks = 0; Ship.BattleId = 1; }
        }
        TestTrue(TEXT("A ship in combat does not produce an immediate opportunity"),
            FindBriefing(PaxBriefing::BuildBriefing(Domain, 0, 20), PaxBriefing::EPaxBriefingKind::ColonyOpportunity) == nullptr);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignChronicleTest, "Pax.Campaign.UI.CampaignChronicle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignChronicleTest::RunTest(const FString&)
{
    FPaxCampaign Domain;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 8;
    Setup.Seed = 42;
    if (!TestTrue(TEXT("The expanded campaign starts for the chronicle"), Domain.NewGame(Setup).Ok()))
    {
        return false;
    }
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());

    const int32 TechId = FirstCanonicalTechId();
    if (!TestTrue(TEXT("A canonical research project exists for the chronicle"), TechId > 0))
    {
        return false;
    }
    const FString TechName = TechDisplayName(TechId);
    int32 BuildingId = 0;
    for (const auto& Building : FPaxCampaignCatalog::Buildings())
    {
        if (Building.Id > 0) { BuildingId = Building.Id; break; }
    }
    FPaxCampaignPlanet* HomePlanet = nullptr;
    for (auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId == 0 && !Planet.bDestroyed) { HomePlanet = &Planet; break; }
    }
    FPaxCampaignShip* PlayerShip = nullptr;
    for (auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { PlayerShip = &Ship; break; }
    }
    if (!TestNotNull(TEXT("The home planet exists"), HomePlanet)
        || !TestNotNull(TEXT("A player ship exists"), PlayerShip)
        || !TestTrue(TEXT("A building definition exists"), BuildingId > 0))
    {
        return false;
    }
    const int32 HomeSystemId = HomePlanet->SystemId;
    const FString HomeSystemName = SystemDisplayName(Domain, HomeSystemId);
    const int32 BattleId = 420;
    FPaxCampaignBattle Battle;
    Battle.Id = BattleId;
    Battle.SystemId = HomeSystemId;
    Battle.bActive = false;
    Battle.WinnerEmpireId = 1;
    Battle.StartedTick = 100;
    Battle.ShipIds = {PlayerShip->Id};
    State.Battles.push_back(Battle);
    FPaxCampaignBattleReport Report;
    Report.BattleId = BattleId;
    Report.SystemId = HomeSystemId;
    Report.WinnerEmpireId = 1;
    Report.EndedTick = 500;
    FPaxCampaignBattleParticipantReport Participant;
    Participant.ShipId = PlayerShip->Id;
    Participant.OwnerEmpireId = 0;
    Report.Participants.push_back(Participant);
    State.BattleReports.push_back(Report);

    State.Events.clear();
    uint64 NextSequence = 1;
    const auto AddEvent = [&](EPaxCampaignEventKind Kind, int32 EmpireId, int32 EntityId, int32 SystemId, uint64 Tick)
    {
        FPaxCampaignEvent Event;
        Event.Sequence = NextSequence++;
        Event.Tick = Tick;
        Event.Kind = Kind;
        Event.EmpireId = EmpireId;
        Event.EntityId = EntityId;
        Event.SystemId = SystemId;
        State.Events.push_back(Event);
        return Event.Sequence;
    };

    AddEvent(EPaxCampaignEventKind::ResearchCompleted, 0, TechId, 0, 50);          // 1 Research
    AddEvent(EPaxCampaignEventKind::BuildingCompleted, 0, BuildingId, HomeSystemId, 100); // 2 Empire
    AddEvent(EPaxCampaignEventKind::BattleStarted, -1, BattleId, HomeSystemId, 200);      // 3 Military
    AddEvent(EPaxCampaignEventKind::BattleEnded, 1, BattleId, HomeSystemId, 300);         // 4 Military (enemy winner, player participant)
    AddEvent(EPaxCampaignEventKind::ResearchCompleted, 1, TechId, 0, 350);         // 5 enemy -> excluded
    AddEvent(EPaxCampaignEventKind::JumpDetected, 0, PlayerShip->Id, HomeSystemId, 400);  // 6 Military
    AddEvent(EPaxCampaignEventKind::AbilityExecuted, 0, 8009, HomeSystemId, 500);  // 7 Military
    AddEvent(EPaxCampaignEventKind::Colonized, 0, HomePlanet->Id, HomeSystemId, 600);     // 8 Empire
    AddEvent(EPaxCampaignEventKind::FrontierCrisis, 0, HomeSystemId, HomeSystemId, 700);  // 9 Empire
    AddEvent(EPaxCampaignEventKind::FreePortDelivery, 0, HomeSystemId, HomeSystemId, 800); // 10 Empire
    AddEvent(EPaxCampaignEventKind::ShipDestroyed, 1, 9999, HomeSystemId, 900);    // 11 enemy -> excluded
    AddEvent(EPaxCampaignEventKind::DiplomacyChanged, 0, 2, 0, 1000);              // 12 Empire
    AddEvent(EPaxCampaignEventKind::Arrived, 0, PlayerShip->Id, HomeSystemId, 1100);      // 13 Empire
    AddEvent(EPaxCampaignEventKind::FreePortRaid, 0, HomeSystemId, HomeSystemId, 1200);   // 14 Empire
    AddEvent(EPaxCampaignEventKind::FrontierResolved, 0, HomeSystemId, HomeSystemId, 1300); // 15 Empire
    AddEvent(EPaxCampaignEventKind::FlagshipLost, 0, PlayerShip->Id, HomeSystemId, 1400); // 16 Military
    AddEvent(EPaxCampaignEventKind::ShipCompleted, 0, PlayerShip->Id, HomeSystemId, 1500); // 17 Empire
    AddEvent(EPaxCampaignEventKind::RefitCompleted, 0, PlayerShip->Id, HomeSystemId, 1600); // 18 Empire
    AddEvent(EPaxCampaignEventKind::AbilityFailed, 0, 8019, HomeSystemId, 1700);   // 19 Military
    AddEvent(EPaxCampaignEventKind::ShipDestroyed, 0, PlayerShip->Id, HomeSystemId, 1800); // 20 Military
    const uint64 NewestSequence = AddEvent(EPaxCampaignEventKind::ResearchCompleted, 0, TechId, 0, 6150); // 21 Research
    const uint64 ExcludedEnemySequence = 5;
    const uint64 ExcludedEnemyShipSequence = 11;

    const TArray<PaxChronicle::FPaxChronicleEntry> All = PaxChronicle::Build(
        Domain, 0, PaxChronicle::EPaxChronicleFilter::All, 64);
    if (!TestEqual(TEXT("Enemy-only events are excluded from the player chronicle"), All.Num(), 19))
    {
        return false;
    }
    TestEqual(TEXT("The newest event appears first"), All[0].Sequence, NewestSequence);
    TestEqual(TEXT("The chronicle keeps the newest event's timestamp"), All[0].TimeText, FString(TEXT("T+10:15")));
    TestEqual(TEXT("The oldest event appears last"), All.Last().Sequence, uint64(1));
    TestEqual(TEXT("The oldest event formats its play time"), All.Last().TimeText, FString(TEXT("T+00:05")));
    bool bDescending = true;
    for (int32 Index = 1; Index < All.Num(); ++Index)
    {
        if (All[Index - 1].Sequence <= All[Index].Sequence) { bDescending = false; break; }
    }
    TestTrue(TEXT("The chronicle is ordered newest first"), bDescending);
    for (const auto& Entry : All)
    {
        TestTrue(TEXT("No enemy-only event leaks into the chronicle"),
            Entry.Sequence != ExcludedEnemySequence && Entry.Sequence != ExcludedEnemyShipSequence);
        TestFalse(TEXT("Every chronicle entry carries a readable title"), Entry.Title.IsEmpty());
        TestFalse(TEXT("Every chronicle entry carries a readable detail"), Entry.Detail.IsEmpty());
    }

    const auto* Newest = &All[0];
    TestTrue(TEXT("A completed research names the project in its detail"),
        Newest->Kind == EPaxCampaignEventKind::ResearchCompleted
        && Newest->Category == PaxChronicle::EPaxChronicleFilter::Research
        && Newest->Title == TEXT("Forschung abgeschlossen")
        && Newest->Detail.Contains(TechName) && Newest->BattleId == 0);
    const auto* EnemyWin = [&]() -> const PaxChronicle::FPaxChronicleEntry*
    {
        for (const auto& Entry : All)
        {
            if (Entry.Sequence == 4) { return &Entry; }
        }
        return nullptr;
    }();
    if (!TestNotNull(TEXT("An enemy victory over the player is part of the chronicle"), EnemyWin))
    {
        return false;
    }
    TestTrue(TEXT("A finished battle keeps its battle id and player perspective"),
        EnemyWin->BattleId == BattleId && EnemyWin->Kind == EPaxCampaignEventKind::BattleEnded
        && EnemyWin->Title == TEXT("Gefecht beendet")
        && EnemyWin->Detail.Contains(HomeSystemName) && EnemyWin->Detail.Contains(TEXT("Niederlage")));
    const auto* Founded = [&]() -> const PaxChronicle::FPaxChronicleEntry*
    {
        for (const auto& Entry : All)
        {
            if (Entry.Sequence == 8) { return &Entry; }
        }
        return nullptr;
    }();
    TestTrue(TEXT("A colony foundation names the place"),
        Founded && Founded->Category == PaxChronicle::EPaxChronicleFilter::Empire
        && Founded->Title == TEXT("Kolonie gegründet") && Founded->Detail.Contains(HomeSystemName));

    const TArray<PaxChronicle::FPaxChronicleEntry> Military = PaxChronicle::Build(
        Domain, 0, PaxChronicle::EPaxChronicleFilter::Military, 64);
    const TArray<PaxChronicle::FPaxChronicleEntry> Research = PaxChronicle::Build(
        Domain, 0, PaxChronicle::EPaxChronicleFilter::Research, 64);
    const TArray<PaxChronicle::FPaxChronicleEntry> Empire = PaxChronicle::Build(
        Domain, 0, PaxChronicle::EPaxChronicleFilter::Empire, 64);
    TestEqual(TEXT("Military filter contains battles, losses and strategic orders"), Military.Num(), 7);
    TestEqual(TEXT("Research filter contains both player research events"), Research.Num(), 2);
    TestEqual(TEXT("Empire filter contains construction, colonies and diplomacy"), Empire.Num(), 10);
    bool bCategoriesMatch = true;
    for (const auto& Entry : Military) { if (Entry.Category != PaxChronicle::EPaxChronicleFilter::Military) { bCategoriesMatch = false; } }
    for (const auto& Entry : Research) { if (Entry.Category != PaxChronicle::EPaxChronicleFilter::Research) { bCategoriesMatch = false; } }
    for (const auto& Entry : Empire) { if (Entry.Category != PaxChronicle::EPaxChronicleFilter::Empire) { bCategoriesMatch = false; } }
    TestTrue(TEXT("Filtered entries all match the chosen category"), bCategoriesMatch);
    TestEqual(TEXT("The research filter is newest first"), Research[0].Sequence, NewestSequence);

    const TArray<PaxChronicle::FPaxChronicleEntry> Limited = PaxChronicle::Build(
        Domain, 0, PaxChronicle::EPaxChronicleFilter::All, 2);
    if (TestEqual(TEXT("MaxEntries limits the chronicle"), Limited.Num(), 2))
    {
        TestTrue(TEXT("The limited chronicle keeps the newest entries"),
            Limited[0].Sequence == All[0].Sequence && Limited[1].Sequence == All[1].Sequence);
    }
    TestEqual(TEXT("A zero limit returns no chronicle entries"),
        PaxChronicle::Build(Domain, 0, PaxChronicle::EPaxChronicleFilter::All, 0).Num(), 0);
    TestEqual(TEXT("A negative limit returns no chronicle entries"),
        PaxChronicle::Build(Domain, 0, PaxChronicle::EPaxChronicleFilter::All, -5).Num(), 0);
    TestEqual(TEXT("An oversized limit still returns only stored entries"),
        PaxChronicle::Build(Domain, 0, PaxChronicle::EPaxChronicleFilter::All, 500).Num(), All.Num());

    // Unknown empire IDs fail safely instead of reading outside the state.
    TestEqual(TEXT("An unknown player empire has no chronicle entries"),
        PaxChronicle::Build(Domain, 7, PaxChronicle::EPaxChronicleFilter::All, 8).Num(), 0);
    return true;
}
