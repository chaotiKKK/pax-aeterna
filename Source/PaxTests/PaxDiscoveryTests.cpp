#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxShellActionButton.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Script.h"
#include <cstring>

namespace
{
FPaxCampaignSetup DiscoverySetup(int32 Profile = 1)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.DiscoveryVersion = Profile;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    return Setup;
}

int32 StoredFormat(const std::vector<uint8_t>& Bytes)
{
    int32 Version = 0;
    if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
    return Version;
}

FPaxCampaignCommand DiscoveryOrder(int32 EmpireId, int32 SystemId, int32 ShipId, EPaxDiscoveryChoice Choice)
{
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Discovery;
    Order.EmpireId = EmpireId;
    Order.DestinationSystemId = SystemId;
    Order.ShipId = ShipId;
    Order.DefinitionId = static_cast<int32>(Choice);
    return Order;
}

FPaxCampaignCommand NavigateOrder(int32 EmpireId, int32 ShipId, int32 X, int32 Y, int32 DestinationSystemId = 0)
{
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Navigate;
    Order.EmpireId = EmpireId;
    Order.ShipId = ShipId;
    Order.X = X;
    Order.Y = Y;
    Order.DestinationSystemId = DestinationSystemId;
    return Order;
}

int32 FirstOwnShip(const FPaxCampaign& Domain, int32 EmpireId)
{
    for (const auto& Ship : Domain.GetState().Ships)
        if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0) { return Ship.Id; }
    return 0;
}

bool AdvanceUntilArrived(FPaxCampaign& Domain, int32 ShipId)
{
    for (int32 Index = 0; Index < 2000; ++Index)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        if (!Ship) { return false; }
        if (Ship->TransitTicks == 0) { return true; }
        Domain.AdvanceTicks(1);
    }
    return false;
}

const FPaxCampaignDiscoverySite* FindSite(FPaxCampaign& Domain, int32 SystemId)
{
    for (const auto& Site : Domain.GetState().DiscoverySites)
        if (Site.SystemId == SystemId) { return &Site; }
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDiscoverySensorDecisionTest, "Pax.Campaign.Discovery.SensorAndMaterials",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDiscoverySensorDecisionTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Discovery campaign starts"), Game.NewGame(DiscoverySetup()).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive"), Game.SetEmpireAI(1, false).Ok());
    const int32 Player = 0;
    const auto& Sites = Game.GetState().DiscoverySites;
    if (!TestTrue(TEXT("Discovery sites are created deterministically"), Sites.size() >= 1 && Sites.size() <= FPaxCampaign::MaxDiscoverySites)) { return false; }
    for (const auto& Site : Sites)
    {
        TestTrue(TEXT("Discovery starts unresolved and uncovered"), Site.ResolvedByEmpireId == -1
            && Site.Choice == EPaxDiscoveryChoice::None && Site.DiscoveredEmpiresMask == 0 && Site.ResolvedTick == 0);
    }
    const int32 SystemId = Sites.front().SystemId;
    const int32 ShipId = FirstOwnShip(Game, Player);
    if (!TestTrue(TEXT("A player ship exists"), ShipId > 0)) { return false; }
    TestFalse(TEXT("A ship outside the target system cannot resolve an uncovered site"),
        Game.CanCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::Materials)).Ok());

    // Travel to the site with a real in-system approach. Uncovering happens
    // only once the ship is within its sensor range, not merely on arrival.
    if (!TestTrue(TEXT("Direct navigation to the signal is accepted"), Game.ApplyCommand(NavigateOrder(Player, ShipId, 0, 0, SystemId)).Ok())) { return false; }
    bool bUncovered = false;
    for (int32 Index = 0; Index < 2000 && !bUncovered; ++Index)
    {
        Game.AdvanceTicks(1);
        const auto* Site = FindSite(Game, SystemId);
        bUncovered = Site && (Site->DiscoveredEmpiresMask & 1u) != 0;
    }
    if (!TestTrue(TEXT("A ship approaching the signal uncovers it inside sensor range"), bUncovered)) { return false; }
    bool bFoundEvent = false;
    for (const auto& Event : Game.GetState().Events)
        if (Event.Kind == EPaxCampaignEventKind::DiscoverySiteFound && Event.SystemId == SystemId && Event.EmpireId == Player) { bFoundEvent = true; }
    TestTrue(TEXT("Uncovering emits a discovery event"), bFoundEvent);

    const auto* Site = FindSite(Game, SystemId);
    if (!TestNotNull(TEXT("Site remains present"), Site)) { return false; }
    TestFalse(TEXT("An already uncovered site still rejects a ship outside the target system"),
        Game.CanCommand(DiscoveryOrder(Player, SystemId, FirstOwnShip(Game, 1), EPaxDiscoveryChoice::Materials)).Ok());
    const int32 StockEnergy = Game.FindEmpire(Player)->Stock.Energy;
    const int32 StockAlloys = Game.FindEmpire(Player)->Stock.Alloys;
    const int32 StockInfluence = Game.FindEmpire(Player)->Stock.Influence;
    const uint64 ResolveTick = Game.GetState().Tick;
    const auto Result = Game.ApplyCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::Materials));
    if (!TestTrue(TEXT("Resolving with material is accepted"), Result.Ok())) { return false; }
    Site = FindSite(Game, SystemId);
    if (!TestNotNull(TEXT("Resolved site remains readable"), Site)) { return false; }
    TestTrue(TEXT("Resolved site records the decider and choice"), Site->ResolvedByEmpireId == Player
        && Site->Choice == EPaxDiscoveryChoice::Materials && Site->ResolvedTick == ResolveTick);
    const auto& Reward = FPaxCampaign::DiscoveryMaterialsReward;
    TestEqual(TEXT("Material pays energy immediately"), Game.FindEmpire(Player)->Stock.Energy, StockEnergy + Reward.Energy);
    TestEqual(TEXT("Material pays alloys immediately"), Game.FindEmpire(Player)->Stock.Alloys, StockAlloys + Reward.Alloys);
    TestEqual(TEXT("Material pays the campaign currency immediately"), Game.FindEmpire(Player)->Stock.Influence, StockInfluence + Reward.Influence);
    TestFalse(TEXT("A resolved site cannot be resolved again with material"),
        Game.CanCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::Materials)).Ok());
    TestFalse(TEXT("The alternative sensor decision is also rejected after resolution"),
        Game.CanCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::SensorData)).Ok());
    TestFalse(TEXT("A stale second click cannot pay twice"),
        Game.ApplyCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::Materials)).Ok());
    bool bResolvedEvent = false;
    for (const auto& Event : Game.GetState().Events)
        if (Event.Kind == EPaxCampaignEventKind::DiscoveryResolved && Event.SystemId == SystemId && Event.EmpireId == Player) { bResolvedEvent = true; }
    TestTrue(TEXT("Resolution emits a discovery resolved event"), bResolvedEvent);

    const auto Bytes = Game.Serialize();
    TestEqual(TEXT("Discovery campaigns use save format 23"), StoredFormat(Bytes), static_cast<int32>(FPaxCampaign::DiscoveryFormatVersion));
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 23 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("Save roundtrip keeps the exact state"), Loaded.StateHash(), Game.StateHash());
    TestEqual(TEXT("Save roundtrip keeps the resolved choice"), static_cast<int32>(Loaded.GetState().DiscoverySites.front().Choice), static_cast<int32>(EPaxDiscoveryChoice::Materials));
    TestEqual(TEXT("Save roundtrip keeps the resolving empire"), Loaded.GetState().DiscoverySites.front().ResolvedByEmpireId, Player);

    // An inactive discovery profile keeps the old format and no site list.
    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Legacy campaign starts"), Legacy.NewGame(DiscoverySetup(0)).Ok())) { return false; }
    TestTrue(TEXT("Legacy profile has no discovery sites"), Legacy.GetState().DiscoverySites.empty());
    TestTrue(TEXT("Legacy saves keep an older format"), StoredFormat(Legacy.Serialize()) < FPaxCampaign::DiscoveryFormatVersion);
    FPaxCampaign LegacyLoaded;
    if (!TestTrue(TEXT("Legacy save loads"), FPaxCampaign::Deserialize(Legacy.Serialize(), LegacyLoaded).Ok())) { return false; }
    TestTrue(TEXT("Legacy load keeps the discovery profile off"), LegacyLoaded.GetState().Setup.DiscoveryVersion == 0
        && LegacyLoaded.GetState().DiscoverySites.empty());

    FPaxCampaign Corrupt;
    if (!TestTrue(TEXT("Corruption fixture starts"), Corrupt.NewGame(DiscoverySetup()).Ok())) { return false; }
    auto& BadState = const_cast<FPaxCampaignState&>(Corrupt.GetState());
    BadState.DiscoverySites.front().ResolvedByEmpireId = 0;
    BadState.DiscoverySites.front().Choice = EPaxDiscoveryChoice::Materials;
    TestFalse(TEXT("A resolved site without its uncovering sensor bit is rejected"), Corrupt.ValidateState().Ok());
    BadState.DiscoverySites.front().DiscoveredEmpiresMask = 1;
    BadState.DiscoverySites.front().ResolvedTick = BadState.Tick + 50;
    TestFalse(TEXT("A resolution tick from the future is rejected"), Corrupt.ValidateState().Ok());
    BadState.DiscoverySites.clear();
    TestFalse(TEXT("An active discovery profile without its deterministic sites is rejected"), Corrupt.ValidateState().Ok());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDiscoverySensorDataTest, "Pax.Campaign.Discovery.SensorDataRevealsShips",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDiscoverySensorDataTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Discovery campaign starts"), Game.NewGame(DiscoverySetup()).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive"), Game.SetEmpireAI(1, false).Ok());
    const int32 Player = 0;
    const int32 SystemId = Game.GetState().DiscoverySites.front().SystemId;
    const int32 ShipId = FirstOwnShip(Game, Player);
    if (!TestTrue(TEXT("Direct navigation to the signal is accepted"), Game.ApplyCommand(NavigateOrder(Player, ShipId, 0, 0, SystemId)).Ok())) { return false; }
    bool bUncovered = false;
    for (int32 Index = 0; Index < 2000 && !bUncovered; ++Index)
    {
        Game.AdvanceTicks(1);
        const auto* Site = FindSite(Game, SystemId);
        bUncovered = Site && (Site->DiscoveredEmpiresMask & 1u) != 0;
    }
    if (!TestTrue(TEXT("Site is uncovered by sensor range"), bUncovered)) { return false; }

    const int32 Range = Game.GetShipSensorRange(ShipId);
    if (!TestTrue(TEXT("Ship stays active in the site system"), Range > 0)) { return false; }
    FPaxCampaignShip Hidden;
    Hidden.Id = 9999;
    Hidden.OwnerEmpireId = 1;
    Hidden.SystemId = SystemId;
    Hidden.Hull = 50;
    Hidden.TransitTicks = 0;
    Hidden.LocalX = Range + 1000;
    Hidden.LocalY = 0;
    TestTrue(TEXT("A distant ship in the same system is normally hidden"), Hidden.LocalX > Range
        && !Game.CanDetectGalaxyShip(Player, Hidden));

    const auto Result = Game.ApplyCommand(DiscoveryOrder(Player, SystemId, ShipId, EPaxDiscoveryChoice::SensorData));
    if (!TestTrue(TEXT("Resolving with sensor data is accepted"), Result.Ok())) { return false; }
    const auto* Site = FindSite(Game, SystemId);
    if (!TestNotNull(TEXT("Resolved site persists"), Site)) { return false; }
    TestTrue(TEXT("Sensor data choice is stored"), Site->ResolvedByEmpireId == Player && Site->Choice == EPaxDiscoveryChoice::SensorData);
    TestTrue(TEXT("Sensor data reveals ships beyond normal sensor range in that system"), Game.CanDetectGalaxyShip(Player, Hidden));
    FPaxCampaignShip InTransit = Hidden;
    InTransit.TransitTicks = 1;
    TestFalse(TEXT("Sensor data does not reveal ships in transit"), Game.CanDetectGalaxyShip(Player, InTransit));
    FPaxCampaignShip OtherSystem = Hidden;
    OtherSystem.SystemId = SystemId == 1 ? Game.GetState().Setup.SystemCount : 1;
    TestFalse(TEXT("Sensor data is scoped to the resolved system"), Game.CanDetectGalaxyShip(Player, OtherSystem));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDiscoveryShellTest, "Pax.Campaign.UI.DiscoveryDecision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxDiscoveryShellTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    const auto Setup = [] { auto Value = DiscoverySetup(); Value.GalaxyFogOfWarVersion = 0; return Value; }();
    if (!Session->NewCampaign(Setup))
    {
        AddError(TEXT("Campaign with discovery could not start: ") + Session->GetLastError());
        return false;
    }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    const int32 Player = Session->GetPlayerEmpireId();
    const auto Sites = Domain->GetState().DiscoverySites;
    if (!TestTrue(TEXT("Discovery campaign has a site"), !Sites.empty())) { return false; }
    const int32 SystemId = Sites.front().SystemId;

    auto* Map = World->SpawnActor<APaxGalaxyMapActor>();
    auto* Rig = World->SpawnActor<APaxGalaxyCameraRig>();
    if (!Map || !Rig) { return false; }
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    Map->SetOrbitCamera(Rig->GetOrbitComponent());
    TestEqual(TEXT("Every unresolved discovery signal is marked on the star map"),
        Map->GetDiscoveryMarkerCount(), static_cast<int32>(Domain->GetVisibleDiscoverySites(Player).size()));
    TestTrue(TEXT("The discovery marker points at the reported signal system"), Map->GetDiscoveryMarkerSystems().Contains(SystemId));

    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Campaign shell"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Galaxy);

    auto* Signal = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DiscoverySignal")));
    auto* SignalHint = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("DiscoverySignalHint")));
    if (!TestNotNull(TEXT("Discovery signal has a galaxy overview shortcut"), Signal)
        || !TestNotNull(TEXT("Signal previews the decision before travel"), SignalHint)) { return false; }
    const FString Preview = SignalHint->GetText().ToString();
    TestTrue(TEXT("The signal explains the sensor task and both real rewards"),
        Preview.Contains(TEXT("Schiff")) && Preview.Contains(TEXT("80 Energie"))
        && Preview.Contains(TEXT("60 Leg.")) && Preview.Contains(TEXT("15 Credits"))
        && Preview.Contains(TEXT("Sensordaten")) && Preview.Contains(TEXT("ODER")));
    int32 FocusRequested = 0;
    Shell->OnSystemFocusRequested.AddLambda([&FocusRequested](int32 Id) { FocusRequested = Id; });
    Signal->OnClicked.Broadcast();
    TestEqual(TEXT("Shortcut uses the existing system navigation route"), FocusRequested, SystemId);

    Map->EnterSystemView(SystemId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    auto* Panel = Shell->WidgetTree->FindWidget(TEXT("DiscoveryPanel"));
    auto* Choices = Shell->WidgetTree->FindWidget(TEXT("DiscoveryChoices"));
    auto* Navigate = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DiscoveryNavigate")));
    auto* NavigateHint = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("DiscoveryNavigateHint")));
    auto* Materials = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DiscoveryMaterials")));
    auto* SensorData = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("DiscoverySensorData")));
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("DiscoveryStatus")));
    if (!TestNotNull(TEXT("Actual discovery panel"), Panel)
        || !TestNotNull(TEXT("Discovery choices container"), Choices)
        || !TestNotNull(TEXT("Actual navigate action"), Navigate)
        || !TestNotNull(TEXT("Navigate hint is shown"), NavigateHint)
        || !TestNotNull(TEXT("Actual material action"), Materials)
        || !TestNotNull(TEXT("Actual sensor data action"), SensorData)
        || !TestNotNull(TEXT("Actual status readout"), Status)) { return false; }
    TestTrue(TEXT("Reported remote signal opens its panel"), Panel->IsVisible());
    TestFalse(TEXT("Before uncovering there is no decision yet"), Choices->IsVisible());
    TestTrue(TEXT("A ship can be sent to the signal"), Navigate->IsVisible() && Navigate->GetIsEnabled());
    TestTrue(TEXT("Uncovered state explains the sensor task"), Status->GetText().ToString().Contains(TEXT("Signal")));
    TestFalse(TEXT("A ship outside sensor range cannot resolve the site"), Materials->GetIsEnabled());

    const int32 SelectedShip = Navigate->Aux;
    if (!TestTrue(TEXT("Navigate action carries a real ship"), SelectedShip > 0)) { return false; }
    Navigate->OnClicked.Broadcast();
    const auto* Ship = Domain->FindShip(SelectedShip);
    TestTrue(TEXT("Click sends the ship toward the signal system"), Ship && (Ship->TransitTicks > 0 || Ship->OrderKind == EPaxCampaignOrderKind::Navigate));
    Session->SetUserPaused(false);
    bool bUncovered = false;
    for (int32 Step = 0; Step < 80 && !bUncovered; ++Step)
    {
        Session->AdvanceForTesting(2.0);
        const auto& Current = Session->GetCampaign()->GetState().DiscoverySites.front();
        bUncovered = (Current.DiscoveredEmpiresMask & 1u) != 0;
    }
    if (!TestTrue(TEXT("Ship arrival and in-system approach uncover the site"), bUncovered)) { return false; }
    Session->SetUserPaused(true);
    Map->LeaveSystemView();
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestTrue(TEXT("Overview signal reports the uncovered target"), SignalHint->GetText().ToString().Contains(TEXT("Ziel aufgedeckt"))
        || SignalHint->GetText().ToString().Contains(TEXT("Schiff bereit")));
    Map->EnterSystemView(SystemId);
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestTrue(TEXT("Uncovered site now offers both decisions"), Choices->IsVisible()
        && Materials->GetIsEnabled() && SensorData->GetIsEnabled());
    TestTrue(TEXT("On-site readiness is readable"), Status->GetText().ToString().Contains(TEXT("bereit")));

    const int32 EnergyBefore = Domain->FindEmpire(Player)->Stock.Energy;
    const int32 MarkersBefore = Map->GetDiscoveryMarkerCount();
    Materials->OnClicked.Broadcast();
    const auto& Resolved = Domain->GetState().DiscoverySites.front();
    TestEqual(TEXT("Click sent the material decision to the campaign"), static_cast<int32>(Resolved.Choice), static_cast<int32>(EPaxDiscoveryChoice::Materials));
    TestEqual(TEXT("Click pays the real material reward"), Domain->FindEmpire(Player)->Stock.Energy, EnergyBefore + FPaxCampaign::DiscoveryMaterialsReward.Energy);
    TestEqual(TEXT("Resolved signal marker disappears from the star map"), Map->GetDiscoveryMarkerCount(), MarkersBefore - 1);
    TestFalse(TEXT("The marker list no longer contains the resolved system"), Map->GetDiscoveryMarkerSystems().Contains(SystemId));
    TestTrue(TEXT("Resolved panel reports the decision"), Status->GetText().ToString().Contains(TEXT("Entscheidung getroffen")));
    TestFalse(TEXT("Resolved choice buttons are no longer actionable"), Materials->GetIsEnabled() || SensorData->GetIsEnabled());
    SensorData->OnClicked.Broadcast();
    TestEqual(TEXT("A stale sensor click cannot overwrite the material decision"),
        static_cast<int32>(Domain->GetState().DiscoverySites.front().Choice), static_cast<int32>(EPaxDiscoveryChoice::Materials));

    Map->LeaveSystemView();
    Shell->SetHoloContext(Map, Rig->GetOrbitComponent(), nullptr, nullptr);
    TestFalse(TEXT("Galaxy overview does not show system-local controls"), Panel->IsVisible());
    return true;
}
