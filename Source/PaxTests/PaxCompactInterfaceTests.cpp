#include "Misc/AutomationTest.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHullPanel.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "PaxShipIdentity.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "FPaxResearchCatalog.h"
#include "Engine/Engine.h"
#include "Engine/UserInterfaceSettings.h"
#include "Components/EditableTextBox.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"
#include "Misc/Guid.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Types/SlateAttributeMetaData.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Fonts/FontMeasure.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/World.h"
#include "Components/CheckBox.h"
#include "PaxGalaxyMapActor.h"
#include "PaxHoloSystemWidget.h"
#include "PaxOrbitCamera.h"
#include "UObject/Script.h"
#include "Widgets/Text/STextBlock.h"
#include "Components/ComboBoxString.h"
#include "UObject/GarbageCollection.h"
#include "Engine/Texture2D.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "PaxUiMotion.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
    bool CompactBounds(const TSharedRef<SWidget>& Branch,const FGeometry& Geometry,const TSharedRef<SWidget>& Target,FBox2D& Out,int32 Depth=0)
    {
        if (Depth>90) {return false;}
        if (Branch==Target) {Out=FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),Geometry.LocalToAbsolute(Geometry.GetLocalSize()));return true;}
        FArrangedChildren Children(EVisibility::Visible);Branch->ArrangeChildren(Geometry,Children);
        for (int32 Index=0;Index<Children.Num();++Index)
        {const auto& Child=Children[Index];if (CompactBounds(Child.Widget,Child.Geometry,Target,Out,Depth+1)) {return true;}}
        return false;
    }
    bool CompactWidgetBounds(UPaxAppShellWidget* Shell,UWidget* Widget,const FVector2D& Size,FBox2D& Out)
    {
        if (!Widget||!Widget->GetCachedWidget().IsValid()) {return false;}
        const auto Root=Shell->TakeWidget();Root->SlatePrepass(1.f);
        return CompactBounds(Root,FGeometry::MakeRoot(Size,FSlateLayoutTransform()),Widget->GetCachedWidget().ToSharedRef(),Out);
    }
    UPaxShellActionButton* CompactAction(UPaxAppShellWidget* Shell,FName Action,int32 Id=0,bool bRequireExactId=false)
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (auto* Widget:Widgets)
        {auto* Button=Cast<UPaxShellActionButton>(Widget);if (Button&&Button->Action==Action&&((!bRequireExactId&&Id==INDEX_NONE)||Button->Id==Id)) {return Button;}}
        return nullptr;
    }
    FORCENOINLINE uint32 ChurnThemeStack()
    {
        volatile uint8 Scratch[8192];uint32 Sum=0;
        for(int32 Index=0;Index<8192;++Index){Scratch[Index]=static_cast<uint8>(Index);Sum+=Scratch[Index];}
        return Sum;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignMapInstrumentStyleTest,"Pax.Campaign.UI.MapInstrumentStyle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignMapInstrumentStyleTest::RunTest(const FString& Parameters)
{
    const FButtonStyle Row = FPaxUiTheme::ButtonStyle(EPaxUiTone::Navigation);
    const FButtonStyle Selected = FPaxUiTheme::ButtonStyle(EPaxUiTone::Navigation, true);
    const FButtonStyle Action = FPaxUiTheme::ButtonStyle(EPaxUiTone::Action);
    TestEqual(TEXT("A resting navigation control has a visible touch surface"), Row.Normal.DrawAs, ESlateBrushDrawType::RoundedBox);
    TestTrue(TEXT("Selected controls have a stronger outline without changing layout"),Selected.Normal.OutlineSettings.Width > Row.Normal.OutlineSettings.Width && Row.NormalPadding == Selected.NormalPadding);
    TestTrue(TEXT("Hover and active navigation have visible surfaces"),
        Row.Hovered.DrawAs != ESlateBrushDrawType::NoDrawType && Selected.Normal.DrawAs != ESlateBrushDrawType::NoDrawType);
    TestTrue(TEXT("A primary action retains a visible surface"), Action.Normal.DrawAs != ESlateBrushDrawType::NoDrawType);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLanSnapshotUiStabilityTest, "Pax.Campaign.UI.LanSnapshotStability",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxLanSnapshotUiStabilityTest::RunTest(const FString&)
{
    if (!GEngine) { return false; }
    TStrongObjectPtr<UGameInstance> ClientInstance(NewObject<UGameInstance>(GEngine));
    UWorld* PreviousWorld = GWorld;
    ClientInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxLanSnapshotUi")));
    UWorld* ClientWorld = ClientInstance->GetWorld();
    ON_SCOPE_EXIT
    {
        if (ClientWorld) { ClientWorld->WorldType = EWorldType::Game; }
        ClientInstance->Shutdown();
        if (ClientWorld) { ClientWorld->DestroyWorld(false); GEngine->DestroyWorldContext(ClientWorld); }
        GWorld = PreviousWorld;
    };
    if (!TestNotNull(TEXT("The isolated client world exists"), ClientWorld)) { return false; }
    ClientWorld->WorldType = EWorldType::PIE;
    ClientWorld->SetPlayInEditorInitialNetMode(NM_Client);
    auto* Client = ClientInstance->GetSubsystem<UPaxCampaignSubsystem>();
    if (!TestTrue(TEXT("The real facade uses client mode without an external socket"), Client && Client->IsNetworkClient())) { return false; }

    auto* HostInstance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Host = NewObject<UPaxCampaignSubsystem>(HostInstance);
    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    const bool bHostStarted=Host->NewCampaign(Setup);
    if (!TestTrue(FString::Printf(TEXT("The host starts a valid modern campaign: %s"),*Host->GetLastError()),bHostStarted)) { return false; }
    const auto ApplyHostUpdate=[&](const TCHAR* Stage)
    {
        const TArray<uint8> Bytes=Host->BuildNetworkSnapshot();
        if(!TestTrue(FString::Printf(TEXT("%s: the host produces its real snapshot"),Stage),!Bytes.IsEmpty())) { return false; }
        return TestTrue(FString::Printf(TEXT("%s: the client accepts the real host snapshot"),Stage),Client->ApplyNetworkSnapshot(Bytes));
    };
    Host->SetAutoPauseMaskForTesting(0);
    Host->SetAuthorityPause(true);
    const auto Initial = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The actual host snapshot establishes the client campaign"), Client->ApplyNetworkSnapshot(Initial))) { return false; }
    auto* Shell = CreateWidget<UPaxAppShellWidget>(ClientInstance.Get(), UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("The campaign shell is present"), Shell)) { return false; }
    Shell->BindCampaign(Client);
    Shell->SkipStudioIntro();
    const auto Root = Shell->TakeWidget();
    const auto Geometry = FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform());

    int32 Changes = 0, Clocks = 0;
    const auto Changed = Client->OnCampaignChanged.AddLambda([&] { ++Changes; });
    const auto Clock = Client->OnClockChanged.AddLambda([&] { ++Clocks; });
    ON_SCOPE_EXIT { Client->OnCampaignChanged.Remove(Changed); Client->OnClockChanged.Remove(Clock); };
    struct FPage { EPaxAppScreen Screen; const TCHAR* Action; int32 Id; };
    for (const FPage Page : {FPage{EPaxAppScreen::Fleet, TEXT("FleetGroupAssignMode"), 0},
            FPage{EPaxAppScreen::Shipyard, TEXT("ShipyardView"), 0},
            FPage{EPaxAppScreen::Empire, TEXT("EmpireAbility"), INDEX_NONE}})
    {
        Shell->ShowScreen(Page.Screen);
        Shell->NativeTick(Geometry, .6f);
        auto* Before = CompactAction(Shell, Page.Action, Page.Id);
        if (!TestNotNull(TEXT("The normal page exposes its real interactive control"), Before)) { return false; }
        const int32 BeforeChanges = Changes, BeforeClocks = Clocks;
        if (!TestTrue(TEXT("An identical periodic host snapshot still decodes"), Client->ApplyNetworkSnapshot(Initial))) { return false; }
        Shell->NativeTick(Geometry, .6f);
        TestTrue(TEXT("A paused LAN heartbeat retains the real interactive widget"), CompactAction(Shell, Page.Action, Page.Id) == Before);
        TestEqual(TEXT("The heartbeat does not request a structural refresh"), Changes, BeforeChanges);
        TestEqual(TEXT("The heartbeat still delivers its clock notification"), Clocks, BeforeClocks + 1);
    }

    Host->SetAuthoritySpeed(2);
    const int32 BeforeTempo = Changes;
    if (!ApplyHostUpdate(TEXT("Host tempo change"))) { return false; }
    TestEqual(TEXT("Clock-only metadata still updates on the client"), Client->GetSpeed(), 2);
    TestEqual(TEXT("Changing only the pace does not replace the workspace"), Changes, BeforeTempo);

    Host->SetAuthoritySpeed(0);
    if (!ApplyHostUpdate(TEXT("Host half tempo change"))) { return false; }
    TestEqual(TEXT("Half tempo reaches the client as tempo code 0"), Client->GetSpeed(), 0);
    TestTrue(TEXT("Half tempo maps to a 0.5x multiplier on the client"), FMath::IsNearlyEqual(Client->GetSpeedFactor(), 0.5, 1.e-12));
    TestEqual(TEXT("Half tempo stays a clock-only update without a workspace refresh"), Changes, BeforeTempo);
    Shell->NativeTick(Geometry, .6f);
    auto* ClientTempo = CompactAction(Shell, TEXT("Speed"));
    if (!TestNotNull(TEXT("The client header exposes the real tempo button"), ClientTempo)) { return false; }
    const auto* ClientTempoLabel = Cast<UTextBlock>(ClientTempo->GetContent());
    TestTrue(TEXT("The client header shows 0,5× after the host half-tempo snapshot"),
        ClientTempoLabel && ClientTempoLabel->GetText().ToString() == FPaxLocalization::Translate(TEXT("0,5×")));
    Host->SetAuthoritySpeed(3);
    if (!ApplyHostUpdate(TEXT("Invalid host tempo ignored"))) { return false; }
    TestEqual(TEXT("An unsupported host tempo leaves the synced half tempo unchanged"), Client->GetSpeed(), 0);
    Host->SetAuthoritySpeed(2);
    if (!ApplyHostUpdate(TEXT("Host restores normal tempo"))) { return false; }
    TestEqual(TEXT("Restoring the host tempo reaches the client"), Client->GetSpeed(), 2);
    TestEqual(TEXT("Restoring the tempo stays a clock-only update"), Changes, BeforeTempo);

    Client->ReceiveCommandResult(false, TEXT("Test rejection"));
    TestEqual(TEXT("The real command result still sends its own notification"), Changes, BeforeTempo + 1);
    if (!ApplyHostUpdate(TEXT("Command rejection reconciliation"))) { return false; }
    TestTrue(TEXT("A snapshot still reconciles the preceding command error"), Client->GetLastError().IsEmpty());
    TestEqual(TEXT("Reconciled feedback is observable"), Changes, BeforeTempo + 2);

    Host->SetAuthorityPause(false);
    Host->AdvanceForTesting(FPaxCampaign::TickSeconds);
    if (!ApplyHostUpdate(TEXT("First authoritative tick"))) { return false; }
    TestEqual(TEXT("A genuinely changed authoritative payload reaches the client"), Client->GetCampaign()->StateHash(), Host->GetCampaign()->StateHash());
    TestEqual(TEXT("A changed authoritative campaign still invalidates the page"), Changes, BeforeTempo + 3);

    const FPage RunningPages[] = {
        {EPaxAppScreen::Fleet, TEXT("FleetGroupAssignMode"), 0},
        {EPaxAppScreen::Shipyard, TEXT("ShipyardView"), 0},
        {EPaxAppScreen::Empire, TEXT("EmpireAbility"), INDEX_NONE},
        {EPaxAppScreen::Galaxy, TEXT("OpeningToggle"), 0}
    };
    for (const FPage& Page : RunningPages)
    {
        Shell->ShowScreen(Page.Screen);
        Shell->NativeTick(Geometry, .6f);
        auto* Before = CompactAction(Shell, Page.Action, Page.Id);
        if (!TestNotNull(*FString::Printf(TEXT("The running workspace exposes %s"), Page.Action), Before)) { return false; }
        const uint64 Tick = Client->GetCampaign()->GetState().Tick;
        const int32 Notifications = Changes;
        Host->AdvanceForTesting(FPaxCampaign::TickSeconds);
        if (!ApplyHostUpdate(Page.Action)) { return false; }
        TestTrue(TEXT("An ordinary running snapshot changes real authority state"),
            Client->GetCampaign()->GetState().Tick > Tick && Changes > Notifications);
        Shell->NativeTick(Geometry, .6f);
        TestTrue(*FString::Printf(TEXT("Live %s remains the same interactive object"), Page.Action),
            CompactAction(Shell, Page.Action, Page.Id) == Before);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignTempoControlTest, "Pax.Campaign.UI.TempoControl",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignTempoControlTest::RunTest(const FString&)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;
    Setup.Seed = 23;
    if (!TestTrue(TEXT("Campaign starts for the tempo control"), Session->NewCampaign(Setup))) { return false; }
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    const auto Geometry = FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform());
    Shell->TakeWidget();
    Shell->NativeTick(Geometry, .1f);
    auto* Tempo = CompactAction(Shell, TEXT("Speed"));
    if (!TestNotNull(TEXT("The header exposes the real tempo button"), Tempo)) { return false; }
    const auto Label = [Tempo]() -> FString
    {
        const auto* Text = Cast<UTextBlock>(Tempo->GetContent());
        return Text ? Text->GetText().ToString() : FString();
    };
    TestEqual(TEXT("A new campaign shows 1×"), Label(), FString(TEXT("1×")));
    const int32 ExpectedTempo[] = {0, 4, 2, 1};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpectedTempo); ++Index)
    {
        Tempo->OnClicked.Broadcast();
        TestEqual(TEXT("The real tempo button cycles through the supported codes"), Session->GetSpeed(), ExpectedTempo[Index]);
        TestEqual(TEXT("The real tempo button paints the selected tempo"), Label(), UPaxCampaignSubsystem::SpeedLabel(ExpectedTempo[Index]));
    }
    Tempo->OnClicked.Broadcast();
    TestEqual(TEXT("One click from 1× selects half speed"), Session->GetSpeed(), 0);
    TestEqual(TEXT("The header shows the half-speed label"), Label(), FPaxLocalization::Translate(TEXT("0,5×")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCompactBattleOrdersTest,"Pax.Campaign.UI.CompactBattleOrders",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCompactBattleOrdersTest::RunTest(const FString&)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();

    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.FreeTravelVersion = Setup.RangeTacticsVersion = 1;
    Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.SalvageVersion = 1;
    if (!TestTrue(*Session->GetLastError(), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    if (!Session->SetEmpireAIForTesting(0, false) || !Session->SetEmpireAIForTesting(1, false)) { return false; }

    const auto& Domain = *Session->GetCampaign();
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    const auto Warrior = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    {
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        return Ship.OwnerEmpireId == 0 && Ship.Hull > 0 && Design && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0;
    });
    const auto Invader = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    {
        return Ship.Hull > 0 && Domain.IsHostile(0, Ship.OwnerEmpireId);
    });
    if (!TestTrue(TEXT("The real catalog supplies both sides"), Warrior != State.Ships.end()
        && Invader != State.Ships.end())) { return false; }

    // Arrange a large roster without advancing the campaign economy or the interface clock.
    const FPaxCampaignShip Template = *Warrior;
    Invader->SystemId = Template.SystemId;
    int32 Selected = Template.Id;
    for (int32 Index = 0; Index < 15; ++Index)
    {
        auto Reinforcement = Template;
        Reinforcement.Id = State.NextShipId++;
        Selected = Reinforcement.Id;
        State.Ships.push_back(Reinforcement);
    }
    Session->SetAuthorityPause(false);
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    Session->SetAuthorityPause(true);
    const auto* Ship = Domain.FindShip(Selected);
    const auto* Battle = Ship ? Domain.FindBattle(Ship->BattleId) : nullptr;
    if (!TestTrue(TEXT("Production simulation detects the live battle"), Battle && Battle->bActive)) { return false; }

    Shell->ShowScreen(EPaxAppScreen::Battle);
    Shell->SetFleetSelection({Selected});
    Shell->SetSelectedShipContext(Selected);
    const FVector2D Size(1280, 720);
    const auto Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
    const auto Root = Shell->TakeWidget();
    Shell->NativeTick(Geometry, 0.f);
    Shell->Refresh();
    Shell->NativeTick(Geometry, .6f);

    auto* Hold = CompactAction(Shell, TEXT("Tactic"), static_cast<int32>(EPaxCampaignTactic::Hold));
    auto* Retreat = CompactAction(Shell, TEXT("Retreat"));
    auto* FirstShip = CompactAction(Shell, TEXT("BattleShip"), Template.Id);
    auto* LastShip = CompactAction(Shell, TEXT("BattleShip"), Selected);
    if (!TestTrue(TEXT("The real large roster and individual commands exist"),
        Hold && Retreat && FirstShip && LastShip && Hold->GetIsEnabled() && Retreat->GetIsEnabled())) { return false; }

    const auto FindScroll = [](UWidget* Widget) -> UScrollBox*
    {
        for (auto* Parent = Widget->GetParent(); Parent; Parent = Parent->GetParent())
        {
            if (auto* Scroll = Cast<UScrollBox>(Parent)) { return Scroll; }
        }
        return nullptr;
    };
    auto* Roster = FindScroll(LastShip);
    TestTrue(TEXT("Every ship remains accessible in the scrolling roster"), Roster && Roster == FindScroll(FirstShip));
    TestTrue(TEXT("Tactical orders stay fixed outside the scrolling roster"), !FindScroll(Hold) && !FindScroll(Retreat));
    for (auto* Order : {Hold, Retreat})
    {
        FBox2D Bounds;
        TestTrue(TEXT("The tactical action is fully inside the initial 720p viewport"),
            CompactWidgetBounds(Shell, Order, Size, Bounds)
            && Bounds.Min.X > 0. && Bounds.Max.X <= Size.X && Bounds.Min.Y > 0. && Bounds.Max.Y < 660.);
    }

    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    auto* PausedHold = CompactAction(Shell, TEXT("Tactic"), static_cast<int32>(EPaxCampaignTactic::Hold));
    if (!TestNotNull(TEXT("The paused campaign still exposes Hold"), PausedHold)) { return false; }
    TestTrue(TEXT("A paused clock pulse does not discard the interactive tactic control"), PausedHold == Hold);
    Session->SetAuthorityPause(false);
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("During a running battle the authority clock also retains the roster and the same tactical control"),
        CompactAction(Shell, TEXT("Tactic"), static_cast<int32>(EPaxCampaignTactic::Hold)) == Hold
        && CompactAction(Shell, TEXT("BattleShip"), Selected) == LastShip);
    Session->SetAuthorityPause(true);
    PausedHold->OnClicked.Broadcast();
    Ship = Domain.FindShip(Selected);
    // "Halten" issues one fixed firing point: the current position, or, against a
    // distant contact, one point at standoff range nearer to that contact. The order
    // itself must set the manual hold pose on the selected participant.
    const bool bHoldOrdered = Ship && Ship->Tactic == EPaxCampaignTactic::Hold && Ship->bManualBattleMove;
    const bool bStandStill = Ship && Ship->MoveTargetX == Ship->BattleX && Ship->MoveTargetY == Ship->BattleY;
    bool bFirePoint = false;
    if (Ship && FMath::Abs(Ship->MoveTargetX) <= 12000 && FMath::Abs(Ship->MoveTargetY) <= 12000)
    {
        const int32 Range = Domain.GetBattleWeaponReach(*Ship);
        const auto Distance = [](int32 X0, int32 Y0, int32 X1, int32 Y1)
        {
            return FMath::Sqrt(FMath::Square(static_cast<double>(X1 - X0)) + FMath::Square(static_cast<double>(Y1 - Y0)));
        };
        for (const auto& Other : Domain.GetState().Ships)
        {
            if (Range <= 0 || Other.Hull <= 0 || Other.BattleId != Ship->BattleId
                || !Domain.IsHostile(Ship->OwnerEmpireId, Other.OwnerEmpireId)) { continue; }
            const double StartDistance = Distance(Ship->BattleX, Ship->BattleY, Other.BattleX, Other.BattleY);
            const double PointDistance = Distance(Ship->MoveTargetX, Ship->MoveTargetY, Other.BattleX, Other.BattleY);
            if (PointDistance <= static_cast<double>(Range) + 1. && PointDistance < StartDistance - 1.) { bFirePoint = true; break; }
        }
    }
    TestTrue(TEXT("The fixed button issues the actual hold order with one fixed fire point to the selected participant"),
        bHoldOrdered && (bStandStill || bFirePoint));
    Shell->NativeTick(Geometry, .6f);
    auto* UpdatedLastShip = CompactAction(Shell, TEXT("BattleShip"), Selected);
    TestTrue(TEXT("A live order and subsequent clock refresh retain the same visible battle roster surface"),
        UpdatedLastShip && FindScroll(UpdatedLastShip) == Roster);

    const int32 GroupBattleId = Battle->Id;
    Shell->SetFleetSelection({Template.Id, Selected});
    Shell->SetSelectedShipContext(Selected);
    Shell->Refresh(); Shell->NativeTick(Geometry, .6f);
    auto* GroupBreakthrough = CompactAction(Shell, TEXT("Tactic"), static_cast<int32>(EPaxCampaignTactic::Breakthrough));
    if (!TestTrue(TEXT("Group tactic button is available for two selected battle ships"),
        GroupBreakthrough && GroupBreakthrough->GetIsEnabled())) { return false; }
    GroupBreakthrough->OnClicked.Broadcast();
    const auto* First = Domain.FindShip(Template.Id);
    const auto* Last = Domain.FindShip(Selected);
    TestTrue(TEXT("One tactic order changes both selected ships atomically"), First && Last
        && First->Tactic == EPaxCampaignTactic::Breakthrough && Last->Tactic == EPaxCampaignTactic::Breakthrough);
    Shell->NativeTick(Geometry, .6f);
    int32 EnemyId = 0;
    Battle = Domain.FindBattle(GroupBattleId);
    if (!TestNotNull(TEXT("Battle remains after atomic group order"), Battle)) { return false; }
    for (int32 Id : Battle->ShipIds)
        if (const auto* Enemy = Domain.FindShip(Id))
            if (Enemy->Hull > 0 && Enemy->OwnerEmpireId != 0) { EnemyId = Id; break; }
    auto* GroupTarget = CompactAction(Shell, TEXT("Target"), EnemyId);
    if (!TestTrue(TEXT("A common target is available for the selected ships"),
        EnemyId > 0 && GroupTarget && GroupTarget->GetIsEnabled())) { return false; }
    GroupTarget->OnClicked.Broadcast();
    First = Domain.FindShip(Template.Id); Last = Domain.FindShip(Selected);
    TestTrue(TEXT("One target order reaches both selected ships"), First && Last
        && First->TargetShipId == EnemyId && Last->TargetShipId == EnemyId);
    Shell->NativeTick(Geometry, .6f);
    auto* GroupRetreat = CompactAction(Shell, TEXT("Retreat"));
    if (!TestTrue(TEXT("Group retreat is available"), GroupRetreat && GroupRetreat->GetIsEnabled())) { return false; }
    GroupRetreat->OnClicked.Broadcast();
    First = Domain.FindShip(Template.Id); Last = Domain.FindShip(Selected);
    TestTrue(TEXT("One retreat order reaches both selected ships"), First && Last && First->bRetreating && Last->bRetreating);
    return true;
}

// The inspector used to expose ship condition as a single quiet line of text.
// A real battle now carries one compact instrument card per hull with a live
// hull/shield bar, absolute numbers and a state tone that changes with damage.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleConditionMetersTest,"Pax.Campaign.UI.BattleConditionMeters",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxBattleConditionMetersTest::RunTest(const FString&)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign shell for the battle condition contract"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();

    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.FreeTravelVersion = Setup.RangeTacticsVersion = 1;
    Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.SalvageVersion = 1;
    if (!TestTrue(*Session->GetLastError(), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    if (!Session->SetEmpireAIForTesting(0, false) || !Session->SetEmpireAIForTesting(1, false)) { return false; }

    const auto& Domain = *Session->GetCampaign();
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    const auto Warrior = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    {
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        return Ship.OwnerEmpireId == 0 && Ship.Hull > 0 && Design && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0;
    });
    const auto Invader = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    {
        return Ship.Hull > 0 && Domain.IsHostile(0, Ship.OwnerEmpireId);
    });
    if (!TestTrue(TEXT("The real catalog supplies both sides for the meter contract"),
        Warrior != State.Ships.end() && Invader != State.Ships.end())) { return false; }
    const int32 OwnId = Warrior->Id;
    Invader->SystemId = Warrior->SystemId;
    Session->SetAuthorityPause(false);
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    Session->SetAuthorityPause(true);
    const auto* Own = Domain.FindShip(OwnId);
    const auto* Battle = Own ? Domain.FindBattle(Own->BattleId) : nullptr;
    if (!TestTrue(TEXT("Production detection opens the battle used by the meter contract"), Battle && Battle->bActive))
    { return false; }

    Shell->ShowScreen(EPaxAppScreen::Battle);
    Shell->SetFleetSelection({OwnId});
    Shell->SetSelectedShipContext(OwnId);
    const FVector2D Size(1280, 720);
    const auto Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
    Shell->NativeTick(Geometry, 0.f);
    Shell->Refresh();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("The live shell reserves both battle rails and leaves the centre free"),
        Shell->GetBattleViewportLeftInsetFraction() > 0.f
        && Shell->GetBattleViewportRightInsetFraction() > Shell->GetBattleViewportLeftInsetFraction()
        && Shell->GetBattleViewportLeftInsetFraction() + Shell->GetBattleViewportRightInsetFraction() < .5f);

    const auto Find = [Shell](const FString& Name) { return Shell->WidgetTree->FindWidget(FName(*Name)); };
    auto* OwnCard = Cast<UBorder>(Find(TEXT("BattleConditionCard")));
    auto* OwnState = Cast<UTextBlock>(Find(TEXT("BattleConditionState")));
    auto* OwnHullValue = Cast<UTextBlock>(Find(TEXT("BattleConditionHullValue")));
    auto* OwnShieldValue = Cast<UTextBlock>(Find(TEXT("BattleConditionShieldValue")));
    auto* OwnHullBar = Cast<UProgressBar>(Find(TEXT("BattleConditionHullBar")));
    auto* OwnShieldBar = Cast<UProgressBar>(Find(TEXT("BattleConditionShieldBar")));
    if (!TestNotNull(TEXT("The selected hull receives a fixed condition card"), OwnCard)
        || !TestNotNull(TEXT("The selected hull receives a state readout"), OwnState)
        || !TestNotNull(TEXT("The selected hull receives absolute hull numbers"), OwnHullValue)
        || !TestNotNull(TEXT("The selected hull receives absolute shield numbers"), OwnShieldValue)
        || !TestNotNull(TEXT("The selected hull receives a hull bar"), OwnHullBar)
        || !TestNotNull(TEXT("The selected hull receives a shield bar"), OwnShieldBar)) { return false; }
    Own = Domain.FindShip(OwnId);
    TestEqual(TEXT("The hull numbers are the live authority values"), OwnHullValue->GetText().ToString(),
        FString::Printf(TEXT("HÜLLE %d/%d"), Own->Hull, Own->MaxHull));
    TestFalse(TEXT("The state readout is never an empty decorative caption"), OwnState->GetText().ToString().IsEmpty());
    TestTrue(TEXT("Both live meters are normalized"), OwnHullBar->GetPercent() >= 0.f && OwnHullBar->GetPercent() <= 1.f
        && OwnShieldBar->GetPercent() >= 0.f && OwnShieldBar->GetPercent() <= 1.f);
    FBox2D CardBounds;
    TestTrue(TEXT("The condition card is arranged and visible inside the inspector"),
        CompactWidgetBounds(Shell, OwnCard, Size, CardBounds) && CardBounds.GetSize().X > 100.);

    int32 EnemyId = 0;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        if (Ship && Ship->Hull > 0 && Ship->OwnerEmpireId != 0) { EnemyId = ShipId; break; }
    }
    TestTrue(TEXT("The battle exposes an enemy condition readout as well"), EnemyId > 0
        && Find(FString::Printf(TEXT("BattleVitalReadout_%d"), EnemyId)) != nullptr);

    auto* FireSource = const_cast<FPaxCampaignShip*>(Domain.FindShip(OwnId));
    auto* FireTarget = const_cast<FPaxCampaignShip*>(Domain.FindShip(EnemyId));
    if (!TestNotNull(TEXT("The battle exposes a real hostile fire-control contact"), FireTarget)) { return false; }
    const int32 Reach = Domain.GetBattleWeaponReach(*FireSource);
    if (!TestTrue(TEXT("The fixture has finite, operational weapons"), Reach > 0 && Reach < 20000)) { return false; }
    FireSource->BattleX = -10000; FireSource->BattleY = 0;
    FireTarget->BattleX = 10000; FireTarget->BattleY = 0; FireTarget->bCloaked = false;
    FPaxCampaignCommand Focus;
    Focus.Kind = EPaxCampaignCommandKind::Target; Focus.ShipId = OwnId; Focus.TargetShipId = EnemyId;
    if (!TestTrue(TEXT("An explicit attack remains valid beyond current weapon reach"),
        Session->ApplyAuthorityCommand(Focus, 0).Ok())) { return false; }
    Shell->Refresh();
    auto* FireState = Cast<UTextBlock>(Find(TEXT("BattleFireControlTarget")));
    if (!TestNotNull(TEXT("The inspector shows the ordered contact"), FireState)) { return false; }
    TestTrue(TEXT("A tracked but distant priority contact is visibly out of range"),
        FireState->GetText().ToString().Contains(FPaxLocalization::Translate(TEXT("Außer Reichweite"))));
    FireTarget->BattleX = FireSource->BattleX + Reach / 2;
    Shell->Refresh();
    FireState = Cast<UTextBlock>(Find(TEXT("BattleFireControlTarget")));
    if (!TestNotNull(TEXT("The inspector retains the live fire-control line"), FireState)) { return false; }
    TestTrue(TEXT("The same ordered target is marked acquired once it is in range"),
        FireState->GetText().ToString().Contains(FPaxLocalization::Translate(TEXT("Ziel erfasst"))));

    auto* Damaged = const_cast<FPaxCampaignShip*>(Domain.FindShip(OwnId));
    Damaged->Hull = 1;
    Damaged->Shield = 0;
    Damaged->ShieldOfflineUntilTick = State.Tick + 50;
    // Refresh the real battle page after the authoritative damage mutation. The
    // shared readout updater must show the new values instead of the build-time
    // snapshot.
    Shell->Refresh();
    Shell->NativeTick(Geometry, .6f);
    OwnState = Cast<UTextBlock>(Find(TEXT("BattleConditionState")));
    OwnHullValue = Cast<UTextBlock>(Find(TEXT("BattleConditionHullValue")));
    OwnShieldValue = Cast<UTextBlock>(Find(TEXT("BattleConditionShieldValue")));
    if (!TestNotNull(TEXT("The live condition card survives a damage refresh"), OwnState)
        || !TestNotNull(TEXT("The live hull values survive a damage refresh"), OwnHullValue)
        || !TestNotNull(TEXT("The live shield values survive a damage refresh"), OwnShieldValue)) { return false; }
    TestEqual(TEXT("The condition state names the real shield outage"), OwnState->GetText().ToString(), FString(TEXT("SCHILD OFFLINE")));
    TestTrue(TEXT("A critical condition uses the coral warning tone"),
        OwnState->GetColorAndOpacity().GetSpecifiedColor().Equals(FPaxUiTheme::Coral(), .001f));
    TestEqual(TEXT("The damage refresh writes the fresh hull fraction to the readout"),
        OwnHullValue->GetText().ToString(), FString::Printf(TEXT("HÜLLE 1/%d"), Damaged->MaxHull));
    TestEqual(TEXT("The damage refresh writes the collapsed shield to the readout"),
        OwnShieldValue->GetText().ToString(), FString::Printf(TEXT("SCHILD 0/%d"), Damaged->MaxShield));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipInspectorNameSyncTest,"Pax.Campaign.UI.InspectorShipNameSync",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShipInspectorNameSyncTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Campaign shell for the live inspector title"),Shell.Get())){return false;}
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if(!TestTrue(*Session->GetLastError(),Session->NewCampaign(Setup))){return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    const auto* Domain=Session->GetCampaign();
    auto& State=const_cast<FPaxCampaignState&>(Domain->GetState());
    const int32 Player=Session->GetPlayerEmpireId();
    TArray<int32> Candidates;TSet<FString> SeenNames;
    for(const auto& Ship:State.Ships)
    {
        if(Ship.OwnerEmpireId!=Player||Ship.Hull<=0){continue;}
        const auto* Design=Domain->FindDesign(Ship.DesignId,Ship.DesignRevision);
        if(!Design){continue;}
        const FString Name=UTF8_TO_TCHAR(Design->Name.c_str());
        if(!SeenNames.Contains(Name)){SeenNames.Add(Name);Candidates.Add(Ship.Id);}
    }
    if(!TestTrue(TEXT("The start supplies own ships with two distinct design names"),Candidates.Num()>=2)){return false;}
    const auto DesignName=[Domain](int32 ShipId)
    {
        const auto* Ship=Domain->FindShip(ShipId);const auto* Design=Ship?Domain->FindDesign(Ship->DesignId,Ship->DesignRevision):nullptr;
        return Design?FString(UTF8_TO_TCHAR(Design->Name.c_str())):FString();
    };
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const auto Root=Shell->TakeWidget();Root->SlatePrepass(1.f);
    const FGeometry Geometry=FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform());
    Shell->NativeTick(Geometry,.6f);
    const auto InspectorContains=[&](const FString& Value)
    {
        auto* Inspector=Shell->WidgetTree->FindWidget(TEXT("CampaignInspector"));
        if(!Inspector){return false;}
        TArray<FString> Texts;
        TArray<UWidget*> Pending{Inspector};
        while(!Pending.IsEmpty())
        {
            UWidget* Widget=Pending.Pop();
            if(auto* Text=Cast<UTextBlock>(Widget)){Texts.Add(Text->GetText().ToString());}
            if(auto* Panel=Cast<UPanelWidget>(Widget))
            {
                for(int32 Index=0;Index<Panel->GetChildrenCount();++Index){Pending.Add(Panel->GetChildAt(Index));}
            }
        }
        return Texts.Contains(Value);
    };
    const FString NameA=DesignName(Candidates[0]);const FString NameB=DesignName(Candidates[1]);
    if(!TestTrue(TEXT("Both real ship titles are non-empty and distinct"),!NameA.IsEmpty()&&!NameB.IsEmpty()&&NameA!=NameB)){return false;}
    // The live inspector title is the shared ship identity: class name plus callsign.
    const FString LabelA=FPaxShipIdentity::Label(*Domain,Candidates[0],NameA);
    const FString LabelB=FPaxShipIdentity::Label(*Domain,Candidates[1],NameB);
    if(!TestTrue(TEXT("Both ship identities carry their own class name and differ"),
        LabelA.StartsWith(NameA+TEXT(" "))&&LabelB.StartsWith(NameB+TEXT(" "))&&LabelA!=LabelB)){return false;}

    Shell->SetSelectedShipContext(Candidates[0]);Shell->NativeTick(Geometry,.6f);
    if(!TestTrue(TEXT("The inspector shows the first selected ship identity"),InspectorContains(LabelA)&&!InspectorContains(LabelB)))return false;

    Shell->SetSelectedShipContext(Candidates[1]);Shell->NativeTick(Geometry,.6f);
    if(!TestTrue(TEXT("Switching the selected ship replaces the inspector title immediately with the new identity"),
        InspectorContains(LabelB)&&!InspectorContains(LabelA)))return false;

    // A refit changes the selected ship's design while keeping its ship ID.
    // The live header refresh must update the name label without waiting for a
    // later page rebuild or dirty tick.
    const auto* ShipA=Domain->FindShip(Candidates[0]);const auto* DesignA=ShipA?Domain->FindDesign(ShipA->DesignId,ShipA->DesignRevision):nullptr;
    FPaxCampaignShip* ShipB=nullptr;
    for(auto& Ship:State.Ships){if(Ship.Id==Candidates[1]){ShipB=&Ship;break;}}
    if(!TestTrue(TEXT("The selected ship and the first ship design are available for the refit check"),ShipB&&DesignA)){return false;}
    ShipB->DesignId=DesignA->Id;ShipB->DesignRevision=DesignA->Revision;
    const FString LabelRefit=FPaxShipIdentity::Label(*Domain,Candidates[1],NameA);
    Session->OnClockChanged.Broadcast();Shell->NativeTick(Geometry,.6f);
    TestTrue(TEXT("A refit without a ship-ID change updates the inspector title on the live refresh"),
        LabelRefit.StartsWith(NameA+TEXT(" "))&&LabelRefit!=LabelB
        &&InspectorContains(LabelRefit)&&!InspectorContains(LabelB));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetLiveInspectorTest,"Pax.Campaign.UI.PlanetLiveInspector",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPlanetLiveInspectorTest::RunTest(const FString& Parameters)
{
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(*Session->GetLastError(), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    const auto* Domain = Session->GetCampaign();
    const int32 Player = Session->GetPlayerEmpireId();
    const auto Home = std::find_if(Domain->GetState().Planets.begin(), Domain->GetState().Planets.end(),
        [Player](const auto& Planet) { return Planet.OwnerEmpireId == Player; });
    if (!TestTrue(TEXT("The campaign provides a home planet"), Home != Domain->GetState().Planets.end())) { return false; }
    Shell->ShowPlanet(Home->Id);
    const auto Root = Shell->TakeWidget();
    Root->SlatePrepass(1.f);
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280,720), FSlateLayoutTransform());
    Shell->NativeTick(Geometry, .6f);
    auto* Before = CompactAction(Shell, TEXT("BuildingScope"), 0);
    if (!TestNotNull(TEXT("Planet construction controls exist"), Before)) { return false; }
    const uint64 Tick = Domain->GetState().Tick;
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("Real campaign time advanced"), Domain->GetState().Tick > Tick);
    TestTrue(TEXT("A clock update preserves the live construction controls"), Before == CompactAction(Shell, TEXT("BuildingScope"), 0));

    const auto* Yard = FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!TestNotNull(TEXT("The planetary shipyard is in the actual catalog"), Yard)) { return false; }
    FPaxCampaignCommand Build;
    Build.Kind = EPaxCampaignCommandKind::Building;
    Build.EmpireId = Player;
    Build.PlanetId = Home->Id;
    Build.DefinitionId = Yard->Id;
    // The shell already carries a research banner bar; the job bar is the one that
    // appears in the planet inspector with the accepted order.
    const auto CollectProgressBars = [Shell]()
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        TArray<UProgressBar*> Bars;
        for (UWidget* Widget : Widgets)
        {
            if (auto* Progress = Cast<UProgressBar>(Widget)) { Bars.Add(Progress); }
        }
        return Bars;
    };
    const TArray<UProgressBar*> BarsBeforeOrder = CollectProgressBars();
    if (!TestTrue(TEXT("The campaign accepts the real planetary shipyard order"), Session->SubmitCommand(Build))) { return false; }
    Shell->NativeTick(Geometry, .6f);
    UProgressBar* BuildProgress = nullptr;
    for (UProgressBar* Bar : CollectProgressBars())
    {
        if (!BarsBeforeOrder.Contains(Bar)) { BuildProgress = Bar; break; }
    }
    if (!TestNotNull(TEXT("Accepted order has a new live job progress bar"), BuildProgress)) { return false; }
    const float InitialProgress = BuildProgress->GetPercent();
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds * 4);
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("The existing job bar advances without being rebuilt"), CollectProgressBars().Contains(BuildProgress)
        && BuildProgress->GetPercent() > InitialProgress);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOpeningShipyardProgressTest,"Pax.Campaign.UI.OpeningShipyardProgress",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOpeningShipyardProgressTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Opening-goal shell"),Shell.Get())) {return false;}
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("A real opening campaign is created"),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    const auto* Domain=Session->GetCampaign();
    const int32 Player=Session->GetPlayerEmpireId();
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!TestNotNull(TEXT("Actual planetary shipyard definition"),Yard)) {return false;}
    const FVector2D LayoutSize(1280,720);
    const FGeometry Geometry=FGeometry::MakeRoot(LayoutSize,FSlateLayoutTransform());
    const auto Galaxy=[&]() {Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->NativeTick(Geometry,.6f);};
    const auto HasArrangedText=[&](const FString& Caption)
    {
        SlateRoot->SlatePrepass(1.f);
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            const auto* Label=Cast<UTextBlock>(Widget);FBox2D Bounds;
            if (Label&&Label->GetText().ToString()==Caption&&CompactWidgetBounds(Shell.Get(),Widget,LayoutSize,Bounds)
                &&Bounds.GetSize().X>0.&&Bounds.GetSize().Y>0.) {return true;}
        }
        return false;
    };
    const auto GoalEta=[](int32 Ticks)
    {
        const int64 Seconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds);
        return FString::Printf(TEXT("%lld:%02lld Spielzeit"),Seconds/60,Seconds%60);
    };
    Galaxy();
    auto* InitialGoal=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestTrue(TEXT("The initial goal offers an enabled real shipyard location"),InitialGoal&&InitialGoal->Id>0&&InitialGoal->GetIsEnabled())) {return false;}
    const int32 HomeId=InitialGoal->Id;
    const auto* Home=Domain->FindPlanet(HomeId);
    if (!TestTrue(TEXT("The opening goal targets an owned, buildable planet without a shipyard"),Home&&Home->OwnerEmpireId==Player
        &&!Domain->HasShipyard(Player,HomeId)&&Domain->CanBuilding(Player,HomeId,Yard->Id).Ok())) {return false;}
    InitialGoal->OnClicked.Broadcast();
    TestEqual(TEXT("The initial goal opens the actual planet construction workspace"),Shell->GetScreen(),EPaxAppScreen::Planet);
    TestEqual(TEXT("The initial goal selects its exact planet"),Shell->GetSelectedPlanetId(),HomeId);
    auto* Build=CompactAction(Shell.Get(),TEXT("Build"),Yard->Id,true);
    if (!TestTrue(TEXT("The linked workspace exposes the enabled catalog shipyard build command"),Build&&Build->GetIsEnabled())) {return false;}
    const FPaxCampaignStock StockBefore=Domain->FindEmpire(Player)->Stock;
    const FPaxCampaignStock Cost=Domain->GetBuildingCost(Player,HomeId,Yard->Id);
    const size_t JobsBefore=Domain->GetState().Jobs.size();
    const uint64 TickBefore=Domain->GetState().Tick;
    Build->OnClicked.Broadcast();
    const auto FindYardJob=[&]() -> const FPaxCampaignJob*
    {
        for (const auto& Job:Domain->GetState().Jobs)
        {if (Job.OwnerEmpireId==Player&&Job.PlanetId==HomeId&&Job.Kind==EPaxCampaignJobKind::Building&&Job.DefinitionId==Yard->Id) {return &Job;}}
        return nullptr;
    };
    const auto* Job=FindYardJob();
    if (!TestTrue(TEXT("The real build click creates exactly one paid shipyard job"),Job&&Domain->GetState().Jobs.size()==JobsBefore+1)) {return false;}
    const int32 JobId=Job->Id,InitialTicks=Job->RemainingTicks;
    const FPaxCampaignStock StockAfter=Domain->FindEmpire(Player)->Stock;
    TestTrue(TEXT("The command pays the actual catalog costs without advancing time"),Cost.Energy>0&&Cost.Alloys>0
        &&StockAfter.Energy==StockBefore.Energy-Cost.Energy&&StockAfter.Alloys==StockBefore.Alloys-Cost.Alloys
        &&StockAfter.Influence==StockBefore.Influence-Cost.Influence&&StockAfter.Research==StockBefore.Research-Cost.Research
        &&Domain->GetState().Tick==TickBefore);
    TestFalse(TEXT("An accepted construction job is not a completed shipyard"),Domain->HasShipyard(Player,HomeId));

    const auto CheckPendingGoal=[&](int32 RemainingTicks,const TCHAR* Phase)
    {
        auto* Goal=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
        if (!TestNotNull(*FString::Printf(TEXT("%s: the shipyard opening action remains present"),Phase),Goal)) {return;}
        TestEqual(*FString::Printf(TEXT("%s: the pending goal keeps the actual job planet"),Phase),Goal->Id,HomeId);
        TestTrue(*FString::Printf(TEXT("%s: the pending goal stays clickable"),Phase),Goal->GetIsEnabled());
        const FString Status=Goal->GetToolTipText().ToString();
        TestTrue(*FString::Printf(TEXT("%s: the goal names the running shipyard and its real remaining ETA (expected %s, got %s)"),
            Phase,*GoalEta(RemainingTicks),*Status),
            Status.Contains(UTF8_TO_TCHAR(Yard->Name.c_str()))&&Status.Contains(GoalEta(RemainingTicks)));
        TestTrue(*FString::Printf(TEXT("%s: that job status is visible on the galaxy, not only in a tooltip"),Phase),HasArrangedText(Status));
    };
    Galaxy();
    CheckPendingGoal(InitialTicks,TEXT("After payment"));
    if (auto* Pending=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE)) {Pending->OnClicked.Broadcast();}
    TestEqual(TEXT("Clicking the pending opening goal navigates to the live planet job"),Shell->GetScreen(),EPaxAppScreen::Planet);
    TestEqual(TEXT("Pending-job navigation preserves its exact construction planet"),Shell->GetSelectedPlanetId(),HomeId);
    if (Shell->GetScreen()==EPaxAppScreen::Planet)
    {
        Shell->NativeTick(Geometry,.6f);
        const FString Remaining=FString::Printf(TEXT("%.1f s verbleibend"),InitialTicks*FPaxCampaign::TickSeconds);
        TestTrue(TEXT("The navigation destination shows the accepted job"),HasArrangedText(UTF8_TO_TCHAR(Yard->Name.c_str())));
        TestTrue(*FString::Printf(TEXT("The navigation destination shows the accepted job's countdown (%s)"),*Remaining),
            HasArrangedText(Remaining));
    }
    Galaxy();
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds*8);
    Session->OnClockChanged.Broadcast();Shell->NativeTick(Geometry,.6f);
    Job=FindYardJob();
    if (!TestTrue(TEXT("The same paid shipyard job advances on the actual campaign clock"),Job&&Job->Id==JobId
        &&Job->RemainingTicks>0&&Job->RemainingTicks<InitialTicks)) {return false;}
    CheckPendingGoal(Job->RemainingTicks,TEXT("After clock progress"));
    // A bounded deterministic simulation advance, with no sleeps or synthetic completion.
    for (int32 Step=0;Step<2048&&FindYardJob();++Step) {Session->AdvanceForTesting(FPaxCampaign::TickSeconds);}
    if (!TestTrue(TEXT("The paid job genuinely completes into a working shipyard"),!FindYardJob()&&Domain->HasShipyard(Player,HomeId))) {return false;}
    Galaxy();
    auto* Ready=CompactAction(Shell.Get(),TEXT("OpeningYard"),INDEX_NONE);
    if (!TestTrue(TEXT("The completed yard goal offers its enabled real build-workspace command"),Ready&&Ready->GetIsEnabled())) {return false;}
    Ready->OnClicked.Broadcast();
    TestEqual(TEXT("The completed-yard goal opens ship construction"),Shell->GetScreen(),EPaxAppScreen::Shipyard);
    TestEqual(TEXT("Ship construction retains the yard's planet"),Shell->GetSelectedPlanetId(),HomeId);
    TestNotNull(TEXT("The completed-yard goal opens Bau & Umrüstung with the actual ship-build command"),CompactAction(Shell.Get(),TEXT("BuildShip")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOpeningShipyardJobRevealTest,"Pax.Campaign.UI.OpeningShipyardJobReveal",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOpeningShipyardJobRevealTest::RunTest(const FString&)
{
    if (!GEngine || !FSlateApplication::IsInitialized()) {return false;}
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetInterfaceTheme(0);Settings->SetReducedMenuMotion(false);
    GEngine->GameUserSettings=Settings.Get();
    PaxUiMotion::SetIntensityOverrideForTesting(1.f);
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(1);
    ON_SCOPE_EXIT
    {
        GEngine->GameUserSettings=PreviousSettings.Get();
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);
        PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
    };
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The real opening-goal shell is created"),Shell.Get())) {return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    const FVector2D LayoutSize(1280,720);
    const FGeometry Geometry=FGeometry::MakeRoot(LayoutSize,FSlateLayoutTransform());
    auto Window=SNew(SVirtualWindow).Size(LayoutSize);
    Window->SetContent(Shell->TakeWidget());
    FSlateApplication& Slate=FSlateApplication::Get();
    Slate.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT {Slate.ClearKeyboardFocus();Slate.UnregisterVirtualWindow(Window);};
    double Clock=100.;
    const auto Settle=[&]()
    {
        for (int32 Frame=0;Frame<10;++Frame)
        {
            Clock+=.05;Shell->SetCueClockForTesting(Clock);
            Shell->NativeTick(Geometry,.05f);
            FPaxScreenSwitchTestAccess::BeginFrame(*Shell);
            Shell->ForceLayoutPrepass();
            Slate.Tick(ESlateTickType::Widgets);
            Window->ProcessWindowInvalidation();Window->SlatePrepass(1.f);
            FSlateWindowElementList Elements(Window);
            Window->PaintWindow(Slate.GetCurrentTime(),.05f,Elements,FWidgetStyle(),true);
        }
    };
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("A real opening campaign is created"),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);Session->SetAuthorityPause(true);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);Settle();
    auto* Initial=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestTrue(TEXT("The initial enabled goal supplies a buildable planet"),Initial&&Initial->GetIsEnabled()&&Initial->Id>0)) {return false;}
    const int32 PlanetId=Initial->Id;
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!TestNotNull(TEXT("The actual planetary shipyard definition exists"),Yard)) {return false;}
    Initial->OnClicked.Broadcast();Settle();
    auto* Build=CompactAction(Shell.Get(),TEXT("Build"),Yard->Id,true);
    if (!TestTrue(TEXT("The goal exposes the real enabled build command"),Build&&Build->GetIsEnabled())) {return false;}
    UScrollBox* OfferScroll=nullptr;
    for (UWidget* Parent=Build;Parent;Parent=Parent->GetParent())
    { if (auto* Candidate=Cast<UScrollBox>(Parent)) {OfferScroll=Candidate;break;} }
    FBox2D OfferBounds,OfferViewport;
    if (TestNotNull(TEXT("The linked build offer belongs to the planet scroll area"),OfferScroll)
        && TestTrue(TEXT("The offer and its viewport have arranged geometry"),
            CompactWidgetBounds(Shell.Get(),Build,LayoutSize,OfferBounds)
            && CompactWidgetBounds(Shell.Get(),OfferScroll,LayoutSize,OfferViewport)))
    {
        TestTrue(TEXT("The opening goal reveals the shipyard offer without manual scrolling"),
            OfferBounds.Min.Y>=OfferViewport.Min.Y-2. && OfferBounds.Max.Y<=OfferViewport.Max.Y+2.);
    }
    Build->OnClicked.Broadcast();Settle();
    const auto* Domain=Session->GetCampaign();
    const FPaxCampaignJob* Job=nullptr;
    for (const auto& Candidate:Domain->GetState().Jobs)
    {
        if (Candidate.OwnerEmpireId==Session->GetPlayerEmpireId()&&Candidate.PlanetId==PlanetId
            &&Candidate.Kind==EPaxCampaignJobKind::Building&&Candidate.DefinitionId==Yard->Id) {Job=&Candidate;break;}
    }
    if (!TestNotNull(TEXT("The real build click created the associated paid yard job"),Job)) {return false;}
    const int32 JobId=Job->Id;
    const FString Remaining=FString::Printf(TEXT("%.1f s verbleibend"),Job->RemainingTicks*FPaxCampaign::TickSeconds);
    // A job consists of its name, countdown and bar in the actual queue, rather
    // than the identically named construction offer farther down the page.
    UWidget* JobName=nullptr;UWidget* JobBar=nullptr;UScrollBox* Scroll=nullptr;
    const auto FindJobWidgets=[&]()
    {
        JobName=nullptr;JobBar=nullptr;Scroll=nullptr;
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Label=Cast<UTextBlock>(Widget);
            auto* Queue=Label?Cast<UPanelWidget>(Label->GetParent()):nullptr;
            if (!Label||Label->GetText().ToString()!=Remaining||!Queue) {continue;}
            const int32 Index=Queue->GetChildIndex(Label);
            if (Index<1||Index+1>=Queue->GetChildrenCount()) {continue;}
            auto* Name=Cast<UTextBlock>(Queue->GetChildAt(Index-1));
            auto* Height=Cast<USizeBox>(Queue->GetChildAt(Index+1));
            if (!Name||Name->GetText().ToString()!=UTF8_TO_TCHAR(Yard->Name.c_str())
                ||!Height||!Cast<UProgressBar>(Height->GetContent())) {continue;}
            for (UWidget* Parent=Queue;Parent;Parent=Parent->GetParent())
            {
                if (auto* Owner=Cast<UScrollBox>(Parent)) {Scroll=Owner;break;}
            }
            if (Scroll) {JobName=Name;JobBar=Height;return true;}
        }
        return false;
    };
    const auto MeasureJob=[&](double& Top,double& Bottom,double& ViewHeight)
    {
        if (!JobName||!JobBar||!Scroll) {return false;}
        // Arrange the actual live Slate tree: offscreen children can retain stale
        // paint geometry after being culled. SScrollPanel's arranged positions
        // already include the physical offset advanced by the painted frames.
        FBox2D View,Name,Bar;
        if (!CompactWidgetBounds(Shell.Get(),Scroll,LayoutSize,View)
            ||!CompactWidgetBounds(Shell.Get(),JobName,LayoutSize,Name)
            ||!CompactWidgetBounds(Shell.Get(),JobBar,LayoutSize,Bar)
            ||View.GetSize().Y<=1.||Name.GetSize().Y<=1.||Bar.GetSize().Y<=1.) {return false;}
        Top=Name.Min.Y-View.Min.Y;Bottom=Bar.Max.Y-View.Min.Y;ViewHeight=View.GetSize().Y;
        return true;
    };
    const auto JobIsInsideViewport=[&]()
    {
        double Top=0.,Bottom=0.,ViewHeight=0.;
        return MeasureJob(Top,Bottom,ViewHeight)&&Top>=-2.&&Bottom<=ViewHeight+2.;
    };
    if (!TestTrue(TEXT("The associated queue row has measured name, countdown and progress geometry"),FindJobWidgets())) {return false;}
    if (!TestTrue(TEXT("The actual planet detail panel has a real scroll range"),Scroll->GetScrollOffsetOfEnd()>1.f)) {return false;}
    Scroll->SetScrollOffset(Scroll->GetScrollOffsetOfEnd());Settle();
    if (!TestTrue(TEXT("The fixture starts with the associated job outside the viewport"),FindJobWidgets()&&!JobIsInsideViewport())) {return false;}
    const float RetainedOffset=Scroll->GetScrollOffset();
    if (!TestTrue(TEXT("The fixture genuinely scrolled down"),RetainedOffset>1.f)) {return false;}
    const uint64 StateBefore=Domain->StateHash();

    Shell->ShowScreen(EPaxAppScreen::Galaxy);Settle();
    Shell->ShowPlanet(PlanetId);Settle();
    if (!TestTrue(TEXT("Ordinary planet navigation still exposes the real queue"),FindJobWidgets())) {return false;}
    TestTrue(TEXT("Ordinary navigation preserves the player's scroll position"),FMath::IsNearlyEqual(Scroll->GetScrollOffset(),RetainedOffset,.5f));
    TestFalse(TEXT("Ordinary navigation does not silently reveal the job"),JobIsInsideViewport());

    Shell->ShowScreen(EPaxAppScreen::Galaxy);Settle();
    auto* Pending=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),PlanetId,true);
    if (!TestTrue(TEXT("The running-job opening goal is enabled for the associated planet"),Pending&&Pending->GetIsEnabled())) {return false;}
    Pending->OnClicked.Broadcast();Settle();
    TestEqual(TEXT("The goal opens the actual planet workspace"),Shell->GetScreen(),EPaxAppScreen::Planet);
    TestEqual(TEXT("The goal retains the associated job's planet"),Shell->GetSelectedPlanetId(),PlanetId);
    if (!TestTrue(TEXT("The goal destination contains the associated live job widgets"),FindJobWidgets())) {return false;}
    double Top=0.,Bottom=0.,ViewHeight=0.;
    if (!TestTrue(TEXT("The navigation result has actual arranged job geometry"),MeasureJob(Top,Bottom,ViewHeight))) {return false;}
    AddInfo(FString::Printf(TEXT("OPENING_JOB_REVEAL job=%d planet=%d offset=%.2f prior=%.2f top=%.2f bottom=%.2f viewport=%.2f"),
        JobId,PlanetId,Scroll->GetScrollOffset(),RetainedOffset,Top,Bottom,ViewHeight));
    TestTrue(TEXT("Clicking the running opening goal reveals that job's name, countdown and bar inside the viewport"),JobIsInsideViewport());
    TestTrue(TEXT("The targeted navigation leaves the authoritative paid job and campaign untouched"),Domain->StateHash()==StateBefore);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOpeningGoalChainTest,"Pax.Campaign.UI.OpeningGoalChain",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOpeningGoalChainTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    for (int32 RacePreset=2;RacePreset<=4;++RacePreset)
    {
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Opening-goal chain shell"),Shell.Get())) {return false;}
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(RacePreset);
    if (!TestTrue(TEXT("A real opening campaign is created"),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    auto* Domain=Session->GetCampaign();
    const int32 Player=Session->GetPlayerEmpireId();
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!TestNotNull(TEXT("Actual planetary shipyard definition"),Yard)) {return false;}
    const FVector2D LayoutSize(1280,720);
    const FGeometry Geometry=FGeometry::MakeRoot(LayoutSize,FSlateLayoutTransform());
    const auto Galaxy=[&]() {Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->NativeTick(Geometry,.6f);};
    const auto HasArrangedText=[&](const FString& Caption)
    {
        SlateRoot->SlatePrepass(1.f);
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            const auto* Label=Cast<UTextBlock>(Widget);FBox2D Bounds;
            if (Label&&Label->GetText().ToString()==Caption&&CompactWidgetBounds(Shell.Get(),Widget,LayoutSize,Bounds)
                &&Bounds.GetSize().X>0.&&Bounds.GetSize().Y>0.) {return true;}
        }
        return false;
    };
    const auto ToggleCaption=[&](UPaxAppShellWidget* Target)
    {
        const auto* Toggle=CompactAction(Target,TEXT("OpeningToggle"));
        const auto* Caption=Toggle?Cast<UTextBlock>(Toggle->GetContent()):nullptr;
        return Caption?Caption->GetText().ToString():FString();
    };
    Galaxy();
    auto* Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    auto* Research=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    auto* Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestNotNull(TEXT("Fresh colony goal exists"),Colony)||!TestNotNull(TEXT("Fresh research goal exists"),Research)
        ||!TestNotNull(TEXT("Fresh ship goal exists"),Ship)) {return false;}
    if (!TestTrue(TEXT("The first executable colony goal is recommended as Now with its visible destination"),
        Colony->GetIsEnabled()&&Colony->IsSelectionMarked()&&Colony->Id>0
        &&Colony->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · "))
        &&Colony->GetToolTipText().ToString().Contains(TEXT("eigene Arche einsetzen"))
        &&HasArrangedText(Colony->GetToolTipText().ToString()))) {return false;}
    TestTrue(TEXT("The following research goal is available and visibly marked as Next"),
        Research->GetIsEnabled()&&!Research->IsSelectionMarked()
        &&Research->GetToolTipText().ToString().StartsWith(TEXT("Danach · "))
        &&HasArrangedText(Research->GetToolTipText().ToString()));
    TestTrue(TEXT("The following ship goal is available and visibly marked as Next"),
        Ship->GetIsEnabled()&&!Ship->IsSelectionMarked()
        &&Ship->GetToolTipText().ToString().StartsWith(TEXT("Danach · "))
        &&HasArrangedText(Ship->GetToolTipText().ToString()));
    TestTrue(TEXT("Fresh opening goals recommend exactly one step"),
        Colony->IsSelectionMarked()&&!Research->IsSelectionMarked()&&!Ship->IsSelectionMarked());
    TestTrue(TEXT("The fresh chain starts at zero of three"),ToggleCaption(Shell.Get()).Contains(TEXT("Startziele · 0/3")));

    const int32 ColonyPlanet=Colony->Id;
    Colony->OnClicked.Broadcast();
    TestEqual(TEXT("Clicking the recommended colony goal opens its planet"),Shell->GetScreen(),EPaxAppScreen::Planet);
    TestEqual(TEXT("The colony goal selects the exact colonizable planet"),Shell->GetSelectedPlanetId(),ColonyPlanet);
    int32 ArkId=0;
    for (const auto& ShipState:Domain->GetState().Ships)
    {
        if (ShipState.OwnerEmpireId==Player&&Domain->CanColonize(Player,ColonyPlanet,ShipState.Id).Ok()) {ArkId=ShipState.Id;break;}
    }
    if (!TestTrue(TEXT("A real ready ark can colonize the recommended planet"),ArkId>0)) {return false;}
    FPaxCampaignCommand ColonyCmd;ColonyCmd.Kind=EPaxCampaignCommandKind::Colonize;ColonyCmd.EmpireId=Player;
    ColonyCmd.PlanetId=ColonyPlanet;ColonyCmd.ShipId=ArkId;
    if (!TestTrue(TEXT("The real colonization command completes the first opening goal"),
        Session->ApplyAuthorityCommand(ColonyCmd,0).Ok()&&(Domain->FindEmpire(Player)->OpeningMilestones&OpeningColony)!=0)) {return false;}
    Galaxy();
    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    Research=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestTrue(TEXT("Completed colony becomes a disabled Completed goal"),
        Colony&&!Colony->GetIsEnabled()&&!Colony->IsSelectionMarked()&&Colony->GetToolTipText().ToString()==TEXT("Erreicht"))) {return false;}
    TestTrue(TEXT("The completed colony status is visible"),HasArrangedText(TEXT("Erreicht")));
    if (!TestTrue(TEXT("The follow-up research goal advances to Now"),
        Research&&Research->GetIsEnabled()&&Research->IsSelectionMarked()
        &&Research->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · "))
        &&HasArrangedText(Research->GetToolTipText().ToString()))) {return false;}
    TestTrue(TEXT("The ship goal stays available as Next while research is Now"),
        Ship&&Ship->GetIsEnabled()&&!Ship->IsSelectionMarked()&&Ship->GetToolTipText().ToString().StartsWith(TEXT("Danach · ")));
    TestTrue(TEXT("Progress updates the chain to one of three"),ToggleCaption(Shell.Get()).Contains(TEXT("Startziele · 1/3")));

    const int32 ResearchId=Research->Id;
    if (!TestTrue(TEXT("The recommended research goal carries a real project"),ResearchId>0)) {return false;}
    Research->OnClicked.Broadcast();
    TestEqual(TEXT("Clicking the recommended research goal opens research"),Shell->GetScreen(),EPaxAppScreen::Research);
    FPaxCampaignCommand ResearchCmd;ResearchCmd.Kind=EPaxCampaignCommandKind::Research;ResearchCmd.EmpireId=Player;ResearchCmd.DefinitionId=ResearchId;
    if (!TestTrue(TEXT("The recommended project starts through the real research command"),Session->ApplyAuthorityCommand(ResearchCmd,0).Ok())) {return false;}
    for (int32 Guard=0;Guard<4&&!(Domain->FindEmpire(Player)->OpeningMilestones&OpeningResearch);++Guard)
    {
        const int64 Eta=Domain->GetResearchEtaTicks(Player);
        if (Eta<=0) {break;}
        Session->AdvanceForTesting((Eta+1)*FPaxCampaign::TickSeconds);
    }
    if (!TestTrue(TEXT("Research completes through the real clock"),(Domain->FindEmpire(Player)->OpeningMilestones&OpeningResearch)!=0)) {return false;}
    Galaxy();
    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    Research=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestTrue(TEXT("Completed research becomes a disabled Completed goal"),
        Research&&!Research->GetIsEnabled()&&!Research->IsSelectionMarked()&&Research->GetToolTipText().ToString()==TEXT("Erreicht"))) {return false;}
    if (!TestTrue(TEXT("The follow-up ship goal advances to Now"),
        Ship&&Ship->GetIsEnabled()&&Ship->IsSelectionMarked()
        &&Ship->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · "))
        &&HasArrangedText(Ship->GetToolTipText().ToString()))) {return false;}
    TestTrue(TEXT("Completed goals stay visible while ship is Now"),
        Colony&&Colony->GetToolTipText().ToString()==TEXT("Erreicht")&&HasArrangedText(TEXT("Erreicht")));
    TestTrue(TEXT("Progress updates the chain to two of three"),ToggleCaption(Shell.Get()).Contains(TEXT("Startziele · 2/3   −")));

    const int32 HomeId=Ship->Id;
    FPaxCampaignCommand BuildCmd;BuildCmd.Kind=EPaxCampaignCommandKind::Building;BuildCmd.EmpireId=Player;BuildCmd.PlanetId=HomeId;BuildCmd.DefinitionId=Yard->Id;
    if (!TestTrue(TEXT("The real shipyard job is accepted for the goal planet"),HomeId>0&&Session->ApplyAuthorityCommand(BuildCmd,0).Ok())) {return false;}
    for (int32 Step=0;Step<2048&&!Domain->HasShipyard(Player,HomeId);++Step) {Session->AdvanceForTesting(FPaxCampaign::TickSeconds);}
    if (!TestTrue(TEXT("The real shipyard completes on the goal planet"),Domain->HasShipyard(Player,HomeId))) {return false;}
    Galaxy();
    auto* ReadyYard=CompactAction(Shell.Get(),TEXT("OpeningYard"),INDEX_NONE);
    if (!TestNotNull(TEXT("The completed yard opens the ship construction screen"),ReadyYard)) {return false;}
    ReadyYard->OnClicked.Broadcast();
    TestEqual(TEXT("The yard goal opens construction"),Shell->GetScreen(),EPaxAppScreen::Shipyard);
    const FPaxCampaignDesign* Chosen=nullptr;
    for (const auto& Design:Domain->GetState().Designs)
    {
        if (Design.OwnerEmpireId==Player&&Domain->CanShip(Player,HomeId,Design.Id,Design.Revision).Ok()) {Chosen=&Design;break;}
    }
    if (!TestNotNull(TEXT("A real starter design can be built in the completed yard"),Chosen)) {return false;}
    FPaxCampaignCommand ShipCmd;ShipCmd.Kind=EPaxCampaignCommandKind::Ship;ShipCmd.EmpireId=Player;ShipCmd.PlanetId=HomeId;
    ShipCmd.DesignId=Chosen->Id;ShipCmd.Revision=Chosen->Revision;
    if (!TestTrue(TEXT("The real ship build order is accepted"),Session->ApplyAuthorityCommand(ShipCmd,0).Ok())) {return false;}
    int32 ShipJobId=0;
    for (const auto& Job:Domain->GetState().Jobs)
    {if (Job.OwnerEmpireId==Player&&Job.PlanetId==HomeId&&Job.Kind==EPaxCampaignJobKind::Ship) {ShipJobId=Job.Id;break;}}
    Shell->NativeTick(Geometry,.6f);
    auto* JobLabel=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("ShipyardJob%d"),ShipJobId))));
    const auto* Home=Domain->FindPlanet(HomeId);
    const auto* HomeSystem=Home?Domain->FindSystem(Home->SystemId):nullptr;
    const FString Location=Home&&HomeSystem?FString::Printf(TEXT("%s %d"),UTF8_TO_TCHAR(HomeSystem->Name.c_str()),Home->OrbitIndex+1):FString();
    if (TestNotNull(TEXT("The real ship order has a visible named readout"),JobLabel))
    {
        const FString Before=JobLabel->GetText().ToString();
        TestTrue(TEXT("The readout identifies the actual design, revision, planet and remaining time"),
            Before.Contains(UTF8_TO_TCHAR(Chosen->Name.c_str()))&&Before.Contains(TEXT("R1"))
            &&!Location.IsEmpty()&&Before.Contains(Location)&&Before.EndsWith(TEXT(" s")));
        // AdvanceForTesting does not emit the realtime UI clock notification.
        Session->AdvanceForTesting(1.0);Session->OnClockChanged.Broadcast();Shell->NativeTick(Geometry,.6f);
        JobLabel=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("ShipyardJob%d"),ShipJobId))));
        TestTrue(FString::Printf(TEXT("The displayed remaining time updates while construction runs: %s -> %s"),
            *Before,JobLabel?*JobLabel->GetText().ToString():TEXT("missing")),JobLabel&&JobLabel->GetText().ToString()!=Before);
    }
    for (int32 Step=0;Step<4096&&!(Domain->FindEmpire(Player)->OpeningMilestones&OpeningShip);++Step) {Session->AdvanceForTesting(FPaxCampaign::TickSeconds);}
    if (!TestTrue(TEXT("The ship completes through the real clock"),(Domain->FindEmpire(Player)->OpeningMilestones&OpeningShip)!=0)) {return false;}
    Galaxy();
    auto* Toggle=CompactAction(Shell.Get(),TEXT("OpeningToggle"),INDEX_NONE);
    if (!TestTrue(TEXT("The completed opening chain collapses once into the completion header"),
        Toggle&&!Toggle->IsSelectionMarked()&&ToggleCaption(Shell.Get()).Contains(TEXT("Startphase · 3/3 ✓   +"))
        &&Toggle->GetToolTipText().ToString().Contains(TEXT("Startphase abgeschlossen")))) {return false;}
    TestFalse(TEXT("Collapsed completed goals do not occupy arranged galaxy space"),HasArrangedText(TEXT("Erreicht")));
    Toggle->OnClicked.Broadcast();Shell->NativeTick(Geometry,.6f);
    auto* ColonyFinal=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    auto* ResearchFinal=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    auto* ShipFinal=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestTrue(TEXT("Reopening completed goals shows all three as Completed without another automatic collapse"),
        ToggleCaption(Shell.Get()).Contains(TEXT("Startphase · 3/3 ✓   −"))
        &&ColonyFinal&&!ColonyFinal->GetIsEnabled()&&ColonyFinal->GetToolTipText().ToString()==TEXT("Erreicht")
        &&ResearchFinal&&!ResearchFinal->GetIsEnabled()&&ResearchFinal->GetToolTipText().ToString()==TEXT("Erreicht")
        &&ShipFinal&&!ShipFinal->GetIsEnabled()&&ShipFinal->GetToolTipText().ToString()==TEXT("Erreicht")
        &&!ColonyFinal->IsSelectionMarked()&&!ResearchFinal->IsSelectionMarked()&&!ShipFinal->IsSelectionMarked()
        &&HasArrangedText(TEXT("Erreicht")))) {return false;}
    Shell->NativeTick(Geometry,.6f);
    TestTrue(TEXT("The reopened completion list stays open on later refreshes"),
        ToggleCaption(Shell.Get()).Contains(TEXT("Startphase · 3/3 ✓   −"))&&HasArrangedText(TEXT("Erreicht")));

    const FString Directory=FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/OpeningGoalChain")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
    ON_SCOPE_EXIT {IFileManager::Get().DeleteDirectory(*Directory,false,true);};
    Session->SetSaveDirectoryForTesting(Directory);
    if (!TestTrue(TEXT("The completed opening chain saves"),Session->SaveSlot(2))) {AddError(Session->GetLastError());return false;}
    UGameInstance* RestartInstance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Loaded=NewObject<UPaxCampaignSubsystem>(RestartInstance);
    UPaxAppShellWidget* LoadedShell=CreateWidget<UPaxAppShellWidget>(RestartInstance,UPaxAppShellWidget::StaticClass());
    Loaded->SetSaveDirectoryForTesting(Directory);
    if (!TestNotNull(TEXT("Loaded shell for the completed opening chain"),LoadedShell)
        ||!TestTrue(TEXT("The saved opening chain loads on a fresh start"),Loaded->LoadSlot(2))) {if (Loaded) {AddError(Loaded->GetLastError());}return false;}
    Loaded->SetAutoPauseMaskForTesting(0);Loaded->SetEmpireAIForTesting(1,false);
    LoadedShell->TakeWidget();LoadedShell->BindCampaign(Loaded);LoadedShell->SkipStudioIntro();
    const FGeometry LoadedGeometry=FGeometry::MakeRoot(LayoutSize,FSlateLayoutTransform());
    LoadedShell->ShowScreen(EPaxAppScreen::Galaxy);LoadedShell->NativeTick(LoadedGeometry,.6f);
    TestTrue(TEXT("A loaded completed chain opens collapsed with the completion header"),
        ToggleCaption(LoadedShell).Contains(TEXT("Startphase · 3/3 ✓   +")));
    auto* LoadedToggle=CompactAction(LoadedShell,TEXT("OpeningToggle"),INDEX_NONE);
    if (!TestNotNull(TEXT("Loaded completion header remains clickable"),LoadedToggle)) {return false;}
    LoadedToggle->OnClicked.Broadcast();LoadedShell->NativeTick(LoadedGeometry,.6f);
    TestTrue(TEXT("The loaded completed chain reopens with all goals Completed"),
        ToggleCaption(LoadedShell).Contains(TEXT("Startphase · 3/3 ✓   −"))
        &&CompactAction(LoadedShell,TEXT("OpeningColony"),INDEX_NONE)
        &&CompactAction(LoadedShell,TEXT("OpeningResearch"),INDEX_NONE)
        &&CompactAction(LoadedShell,TEXT("OpeningBuildYard"),INDEX_NONE));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOpeningGoalBlockedHintsTest,"Pax.Campaign.UI.OpeningGoalBlockedHints",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOpeningGoalBlockedHintsTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Opening-goal blocked-hint shell"),Shell.Get())) {return false;}
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("A real opening campaign is created"),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    auto* Domain=Session->GetCampaign();
    const int32 Player=Session->GetPlayerEmpireId();
    auto* Empire=Domain->FindEmpire(Player);
    if (!TestNotNull(TEXT("Player empire exists"),Empire)) {return false;}
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!TestNotNull(TEXT("Actual planetary shipyard definition"),Yard)) {return false;}
    const FVector2D LayoutSize(1280,720);
    const FGeometry Geometry=FGeometry::MakeRoot(LayoutSize,FSlateLayoutTransform());
    const auto Galaxy=[&]() {Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->NativeTick(Geometry,.6f);};
    const auto HasArrangedText=[&](const FString& Caption)
    {
        SlateRoot->SlatePrepass(1.f);
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            const auto* Label=Cast<UTextBlock>(Widget);FBox2D Bounds;
            if (Label&&Label->GetText().ToString()==Caption&&CompactWidgetBounds(Shell.Get(),Widget,LayoutSize,Bounds)
                &&Bounds.GetSize().X>0.&&Bounds.GetSize().Y>0.) {return true;}
        }
        return false;
    };
    Galaxy();
    auto* Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    auto* Research=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    auto* Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    if (!TestNotNull(TEXT("Colony goal exists"),Colony)||!TestNotNull(TEXT("Research goal exists"),Research)
        ||!TestNotNull(TEXT("Ship goal exists"),Ship)) {return false;}
    if (!TestTrue(TEXT("The fresh executable colony goal is recommended as Now with a visible destination"),
        Colony->GetIsEnabled()&&Colony->IsSelectionMarked()&&Colony->Id>0
        &&Colony->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · "))
        &&Colony->GetToolTipText().ToString().Contains(TEXT("eigene Arche einsetzen"))
        &&HasArrangedText(Colony->GetToolTipText().ToString()))) {return false;}
    TestTrue(TEXT("Research and ship start as visible Next goals"),
        Research->GetIsEnabled()&&!Research->IsSelectionMarked()
        &&Research->GetToolTipText().ToString().StartsWith(TEXT("Danach · "))
        &&Ship->GetIsEnabled()&&!Ship->IsSelectionMarked()
        &&Ship->GetToolTipText().ToString().StartsWith(TEXT("Danach · ")));

    const int32 HomeId=Ship->Id;
    int32 FillerId=0;
    for (const auto& Building:FPaxResearchCatalog::Buildings())
    {
        if (Building.Id==Yard->Id||!Domain->CanBuilding(Player,HomeId,Building.Id).Ok()) {continue;}
        FillerId=Building.Id;break;
    }
    if (!TestTrue(TEXT("A real starter building can occupy the home planet"),FillerId>0&&HomeId>0)) {return false;}
    FPaxCampaignCommand FillerCmd;FillerCmd.Kind=EPaxCampaignCommandKind::Building;FillerCmd.EmpireId=Player;
    FillerCmd.PlanetId=HomeId;FillerCmd.DefinitionId=FillerId;
    if (!TestTrue(TEXT("A real building job blocks the home construction queue"),
        Session->ApplyAuthorityCommand(FillerCmd,0).Ok())) {return false;}
    Galaxy();
    Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    const FString BusyReason=Ship?Ship->GetToolTipText().ToString():FString();
    if (!TestTrue(TEXT("A blocked shipyard goal states its concrete building-queue reason visibly"),
        Ship&&!Ship->GetIsEnabled()&&!Ship->IsSelectionMarked()
        &&BusyReason==TEXT("Gesperrt · Der Planet bearbeitet bereits einen anderen Auftrag.")
        &&HasArrangedText(BusyReason))) {return false;}
    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    TestTrue(TEXT("The colony goal remains the recommended step while the ship goal is locked"),
        Colony&&Colony->GetIsEnabled()&&Colony->IsSelectionMarked());

    const auto HasBuildingJob=[&]()
    {
        for (const auto& Job:Domain->GetState().Jobs)
        {if (Job.OwnerEmpireId==Player&&Job.PlanetId==HomeId&&Job.Kind==EPaxCampaignJobKind::Building) {return true;}}
        return false;
    };
    for (int32 Step=0;Step<2048&&HasBuildingJob();++Step) {Session->AdvanceForTesting(FPaxCampaign::TickSeconds);}
    if (!TestTrue(TEXT("The real blocking job finishes on the clock and frees the planet"),!HasBuildingJob())) {return false;}
    Galaxy();
    Ship=CompactAction(Shell.Get(),TEXT("OpeningBuildYard"),INDEX_NONE);
    TestTrue(TEXT("Finishing the blocking job unlocks the same ship goal again"),
        Ship&&Ship->GetIsEnabled()&&Ship->GetToolTipText().ToString().StartsWith(TEXT("Danach · "))
        &&HasArrangedText(Ship->GetToolTipText().ToString()));

    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    const int32 ColonyPlanet=Colony?Colony->Id:0;
    int32 ArkId=0;
    for (const auto& ShipState:Domain->GetState().Ships)
    {
        if (ShipState.OwnerEmpireId==Player&&Domain->CanColonize(Player,ColonyPlanet,ShipState.Id).Ok()) {ArkId=ShipState.Id;break;}
    }
    if (!TestTrue(TEXT("A real ready ark is available for the colony goal"),ArkId>0)) {return false;}
    int32 Destination=0;
    for (int32 SystemId:Domain->GetReachableSystemIds(Player,1))
    {
        if (SystemId==1||SystemId==Setup.SystemCount) {continue;}
        bool bHasClassOneWorld=false;
        for (const auto& Planet:Domain->GetState().Planets)
        {
            if (Planet.SystemId==SystemId&&Planet.OwnerEmpireId==-1&&!Planet.bDestroyed
                &&Domain->GetColonyClassRequirement(Planet.Id)<=1) {bHasClassOneWorld=true;break;}
        }
        if (bHasClassOneWorld&&Domain->CanMove(Player,ArkId,SystemId).Ok()) {Destination=SystemId;break;}
    }
    if (!TestTrue(TEXT("A reachable neighboring system with a class-1 world exists for the ark"),Destination>0)) {return false;}
    FPaxCampaignCommand MoveCmd;MoveCmd.Kind=EPaxCampaignCommandKind::Move;MoveCmd.EmpireId=Player;
    MoveCmd.ShipId=ArkId;MoveCmd.DestinationSystemId=Destination;
    if (!TestTrue(TEXT("The real ark move order is accepted"),Session->ApplyAuthorityCommand(MoveCmd,0).Ok())) {return false;}
    if (!TestTrue(TEXT("The real ark is in transit"),Domain->FindShip(ArkId)&&Domain->FindShip(ArkId)->TransitTicks>0)) {return false;}
    Galaxy();
    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    Research=CompactAction(Shell.Get(),TEXT("OpeningResearch"),INDEX_NONE);
    if (!TestTrue(TEXT("A moving ark locks the colony goal with a visible concrete reason"),
        Colony&&!Colony->GetIsEnabled()&&!Colony->IsSelectionMarked()
        &&Colony->GetToolTipText().ToString().StartsWith(TEXT("Gesperrt · "))
        &&Colony->GetToolTipText().ToString().Contains(TEXT("nicht einsatzbereit"))
        &&HasArrangedText(Colony->GetToolTipText().ToString()))) {return false;}
    TestTrue(TEXT("Research becomes the recommended executable goal while the colony is locked"),
        Research&&Research->GetIsEnabled()&&Research->IsSelectionMarked()
        &&Research->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · ")));

    for (int32 Step=0;Step<4096&&Domain->FindShip(ArkId)&&Domain->FindShip(ArkId)->TransitTicks>0;++Step)
    {Session->AdvanceForTesting(FPaxCampaign::TickSeconds);}
    if (!TestTrue(TEXT("The ark arrives in the reachable neighboring system"),
        Domain->FindShip(ArkId)&&Domain->FindShip(ArkId)->TransitTicks==0)) {return false;}
    Galaxy();
    Colony=CompactAction(Shell.Get(),TEXT("OpeningColony"),INDEX_NONE);
    if (!TestTrue(TEXT("The arrived ark unlocks and recommends the colony goal again"),
        Colony&&Colony->GetIsEnabled()&&Colony->IsSelectionMarked()&&Colony->Id>0
        &&Colony->GetToolTipText().ToString().StartsWith(TEXT("Jetzt · "))
        &&HasArrangedText(Colony->GetToolTipText().ToString()))) {return false;}
    const int32 TargetPlanet=Colony->Id;
    Colony->OnClicked.Broadcast();
    TestEqual(TEXT("The unlocked colony goal opens its real target planet"),Shell->GetScreen(),EPaxAppScreen::Planet);
    TestEqual(TEXT("The colony goal selects the exact colonizable planet"),Shell->GetSelectedPlanetId(),TargetPlanet);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxEditableThemeLifetimeTest,"Pax.Campaign.UI.EditableThemeLifetime",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxEditableThemeLifetimeTest::RunTest(const FString& Parameters)
{
    if(!GEngine||!FSlateApplication::IsInitialized()){return false;}
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/(TEXT("editable-theme-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    // Public Slate border output must reference the UWidget-owned style after
    // theming an already-built control. Compare addresses before any old
    // dangling style can be dereferenced by text layout or painting.
    for(bool ReadOnly:{false,true})
    {
        TStrongObjectPtr<UEditableTextBox> Edit(NewObject<UEditableTextBox>());
        Edit->SetText(FText::FromString(TEXT("Seed 42")));Edit->SetIsReadOnly(ReadOnly);
        const TSharedRef<SEditableTextBox> Slate=StaticCastSharedRef<SEditableTextBox>(Edit->TakeWidget());
        FPaxUiTheme::ApplyInput(Edit.Get());
        FSlateAttributeMetaData::UpdateAllAttributes(Slate.Get(),FSlateAttributeMetaData::EInvalidationPermission::AllowInvalidation);
        const auto& Owned=Edit->GetWidgetStyle();
        const FSlateBrush* Expected=ReadOnly?&Owned.BackgroundImageReadOnly:&Owned.BackgroundImageNormal;
        if(!TestTrue(TEXT("Live Slate border retains the editable widget's persistent style"),Slate->GetBorderImage()==Expected)){return false;}
        TestTrue(TEXT("Independent stack churn executes after the theme call returns"),ChurnThemeStack()>0);
        Slate->SlatePrepass(1.f);
        const FVector2D Measured=FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Edit->GetText(),Owned.TextStyle.Font);
        TestTrue(TEXT("Themed text still has finite positive metrics after stack reuse"),FMath::IsFinite(Measured.X)&&FMath::IsFinite(Measured.Y)&&Measured.X>0&&Measured.Y>0);
    }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Cold shell for the actual Shipping capture route"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    for(int32 Theme:{1,0})
    {
        Shell->ShowScreen(EPaxAppScreen::Options);
        auto* Choice=CompactAction(Shell.Get(),TEXT("InterfaceTheme"),Theme);
        if(!TestNotNull(TEXT("Actual options theme action"),Choice)){return false;}
        Choice->OnClicked.Broadcast();Shell->ShowScreen(EPaxAppScreen::NewGame);
        auto* Seed=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("SetupSeed")));
        if(!TestNotNull(TEXT("The cold NewGame route keeps its real seed field"),Seed)){return false;}
        const auto Slate=StaticCastSharedRef<SEditableTextBox>(Seed->TakeWidget());
        FSlateAttributeMetaData::UpdateAllAttributes(Slate.Get(),FSlateAttributeMetaData::EInvalidationPermission::AllowInvalidation);
        if(!TestTrue(TEXT("The theme action also preserves the hidden setup field's owned style"),Slate->GetBorderImage()==&Seed->GetWidgetStyle().BackgroundImageNormal)){return false;}
        TestTrue(TEXT("Theme routing leaves the initial campaign inactive"),!Session->HasActiveGame());
        ChurnThemeStack();
        for(const FVector2D Size:{FVector2D(1280,720),FVector2D(1920,1080)})
        {
            FBox2D Bounds;auto* Start=CompactAction(Shell.Get(),TEXT("AskStart"));
            TestTrue(TEXT("NewGame seed survives actual arranged layout after restyling"),CompactWidgetBounds(Shell.Get(),Seed,Size,Bounds));
            TestTrue(TEXT("NewGame start survives actual arranged layout after restyling"),CompactWidgetBounds(Shell.Get(),Start,Size,Bounds));
        }
        TestEqual(TEXT("Restyling preserves the setup seed"),Seed->GetText().ToString(),FString(TEXT("42")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNavigationCaptionContainmentTest,"Pax.Campaign.UI.NavigationCaptionContainment",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxNavigationCaptionContainmentTest::RunTest(const FString&)
{
    if (!GEngine||!FSlateApplication::IsInitialized()) {return false;}
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetReducedMenuMotion(true);GEngine->GameUserSettings=Settings.Get();
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT
    {
        GEngine->GameUserSettings=PreviousSettings.Get();
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);
        PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
    };
    TFunction<bool(const TSharedRef<SWidget>&,const FGeometry&,const SWidget*,FGeometry&,int32)> FindGeometry;
    FindGeometry=[&](const TSharedRef<SWidget>& Branch,const FGeometry& Geometry,const SWidget* Target,FGeometry& Out,int32 Depth)
    {
        if (&Branch.Get()==Target) {Out=Geometry;return true;}
        if (Depth>90) {return false;}
        FArrangedChildren Children(EVisibility::Visible);Branch->ArrangeChildren(Geometry,Children);
        for (int32 Index=0;Index<Children.Num();++Index)
        {
            const auto& Child=Children[Index];
            if (FindGeometry(Child.Widget,Child.Geometry,Target,Out,Depth+1)) {return true;}
        }
        return false;
    };
    const auto FontMeasure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    for (int32 Theme:{0,1})
    {
        Settings->SetInterfaceTheme(Theme);
        TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
        TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
        TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
        if (!TestNotNull(TEXT("Actual campaign shell for sidebar caption geometry"),Shell.Get())) {return false;}
        Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
        FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
        Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
        const bool bStarted=Session->NewCampaign(Setup);
        if (!TestTrue(FString::Printf(TEXT("A real campaign supplies both sidebar destinations: %s"),*Session->GetLastError()),bStarted)) {return false;}
        Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
        const auto* Domain=Session->GetCampaign();
        const int32 Player=Session->GetPlayerEmpireId();
        int32 Home=0;
        for (const auto& Planet:Domain->GetState().Planets)
        {if (Planet.OwnerEmpireId==Player&&!Planet.bDestroyed) {Home=Planet.Id;break;}}
        if (!TestTrue(TEXT("The fixture has an actual owned planet"),Home>0)) {return false;}
        const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
        const uint64 Before=Domain->StateHash();
        for (const FIntPoint Pixels:{FIntPoint(960,540),FIntPoint(1280,720),FIntPoint(1920,1080)})
        {
            const float Dpi=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Pixels);
            const FVector2D Logical=FVector2D(Pixels.X,Pixels.Y)/Dpi;
            const FGeometry RootGeometry=FGeometry::MakeRoot(Logical,FSlateLayoutTransform(Dpi));
            Shell->NativeTick(RootGeometry,.6f);
            for (const EPaxAppScreen Screen:{EPaxAppScreen::Research,EPaxAppScreen::Planet})
            {
                if (Screen==EPaxAppScreen::Planet) {Shell->ShowPlanet(Home);}
                else {Shell->ShowScreen(Screen);}
                Shell->NativeTick(RootGeometry,.6f);SlateRoot->SlatePrepass(Dpi);
                auto* Rail=Shell->GetWidgetFromName(TEXT("DomainNavigation"));
                FGeometry RailGeometry;
                if (!TestTrue(TEXT("The real navigation rail is arranged"),Rail&&Rail->GetCachedWidget().IsValid()
                    &&FindGeometry(SlateRoot,RootGeometry,Rail->GetCachedWidget().Get(),RailGeometry,0))) {return false;}
                TestTrue(TEXT("Caption fitting preserves the original compact and wide rail widths"),
                    FMath::IsNearlyEqual(RailGeometry.GetLocalSize().X,Logical.X<1550.?64.:88.,.1));
                TArray<UPaxShellActionButton*> Rows;
                UWidgetTree::ForWidgetAndChildren(Rail,[&](UWidget* Widget)
                {if (auto* Button=Cast<UPaxShellActionButton>(Widget)) {Rows.Add(Button);}});
                bool bResearch=false;
                for (auto* Row:Rows)
                {
                    UTextBlock* Caption=nullptr;
                    UWidgetTree::ForWidgetAndChildren(Row->GetContent(),[&](UWidget* Widget)
                    {if (auto* Text=Cast<UTextBlock>(Widget)) {Caption=Text;}});
                    if (!TestNotNull(TEXT("Each sidebar action retains a real caption"),Caption)) {return false;}
                    FGeometry ButtonGeometry,CaptionGeometry;
                    if (!TestTrue(TEXT("The actual sidebar button and caption are both arranged"),
                        Row->GetCachedWidget().IsValid()&&Caption->GetCachedWidget().IsValid()
                        &&FindGeometry(SlateRoot,RootGeometry,Row->GetCachedWidget().Get(),ButtonGeometry,0)
                        &&FindGeometry(SlateRoot,RootGeometry,Caption->GetCachedWidget().Get(),CaptionGeometry,0))) {return false;}
                    const auto* Slot=Cast<UButtonSlot>(Row->GetContentSlot());
                    if (!TestNotNull(TEXT("The actual button exposes its content padding"),Slot)) {return false;}
                    const FMargin Padding=Slot->GetPadding();
                    const double InnerLeft=ButtonGeometry.LocalToAbsolute(FVector2D(Padding.Left,0.)).X;
                    const double InnerRight=ButtonGeometry.LocalToAbsolute(FVector2D(ButtonGeometry.GetLocalSize().X-Padding.Right,0.)).X;
                    // Measure the complete text independently of its allotted box.
                    // Its effective transform includes DPI and any local fit scale.
                    const double NaturalWidth=FMath::Max<double>(FontMeasure->Measure(Caption->GetText(),Caption->GetFont()).X,Caption->GetDesiredSize().X);
                    const double EffectiveScale=(CaptionGeometry.LocalToAbsolute(FVector2D(1.,0.))
                        -CaptionGeometry.LocalToAbsolute(FVector2D::ZeroVector)).Length();
                    const double RenderedWidth=NaturalWidth*EffectiveScale;
                    const double CaptionLeft=CaptionGeometry.LocalToAbsolute(FVector2D::ZeroVector).X;
                    const double CaptionRight=CaptionGeometry.LocalToAbsolute(FVector2D(CaptionGeometry.GetLocalSize().X,0.)).X;
                    const FString Context=FString::Printf(TEXT("%s %dx%d theme%d screen%d"),*Caption->GetText().ToString(),Pixels.X,Pixels.Y,Theme,static_cast<int32>(Screen));
                    TestTrue(*FString::Printf(TEXT("%s: the complete caption fits the actual padded button width"),*Context),
                        NaturalWidth>0.&&FMath::IsFinite(EffectiveScale)&&EffectiveScale>0.&&RenderedWidth<=InnerRight-InnerLeft+.75);
                    TestTrue(*FString::Printf(TEXT("%s: caption layout stays inside the button's padded edges"),*Context),
                        CaptionLeft>=InnerLeft-.75&&CaptionRight<=InnerRight+.75);
                    if (Row->Action==TEXT("Route")&&Row->Id==static_cast<int32>(EPaxAppScreen::Research))
                    {
                        bResearch=true;
                        TestEqual(TEXT("The research caption remains completely spelled out"),Caption->GetText().ToString(),FString(TEXT("Forschung")));
                        AddInfo(FString::Printf(TEXT("NAV_CAPTION %s natural=%.3f effectiveScale=%.4f dpi=%.3f rendered=%.3f available=%.3f"),
                            *Context,NaturalWidth,EffectiveScale,Dpi,RenderedWidth,InnerRight-InnerLeft));
                    }
                }
                TestTrue(TEXT("The actual research action is included in every measured sidebar"),bResearch);
            }
        }
        TestTrue(TEXT("Sidebar caption fitting does not alter campaign state"),Domain->StateHash()==Before);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCompactChromeTest,"Pax.Campaign.UI.CompactChrome",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCompactChromeTest::RunTest(const FString& Parameters)
{
    for (const FVector2D Size:{FVector2D(1920,1080),FVector2D(1280,720)})
    {
        auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
        auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
        auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
        if (!TestNotNull(TEXT("Actual compact campaign shell"),Shell)) {return false;}
        Shell->BindCampaign(Session);Shell->SkipStudioIntro();
        FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
        if (!Session->NewCampaign(Setup)) {return false;}Shell->ShowScreen(EPaxAppScreen::Galaxy);
        // UWidget caches Slate children weakly. Retain the entire actual tree
        // across measurements, as a live viewport does, rather than destroying
        // it after the first helper call and then examining expired children.
        const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
        const uint64 Before=Session->GetCampaign()->StateHash();Shell->SetInspectorExpanded(false);
        for (const FName Name:{FName(TEXT("ShellHeader")),FName(TEXT("DomainNavigation")),FName(TEXT("FleetTray"))})
        {
            auto* Widget=Shell->WidgetTree->FindWidget(Name);FBox2D Bounds;
            if (!TestTrue(*FString::Printf(TEXT("%s has real arranged bounds at %.0fx%.0f"),*Name.ToString(),Size.X,Size.Y),CompactWidgetBounds(Shell,Widget,Size,Bounds))) {continue;}
            TestTrue(TEXT("Compact chrome stays inside the real viewport"),Bounds.Min.X>=0&&Bounds.Min.Y>=0&&Bounds.Max.X<=Size.X+.1&&Bounds.Max.Y<=Size.Y+.1);
            AddInfo(FString::Printf(TEXT("%s %.0fx%.0f: rect(%.1f,%.1f)-(%.1f,%.1f)"),*Name.ToString(),Size.X,Size.Y,Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y));
            if (Name==TEXT("ShellHeader")) {TestTrue(TEXT("Resource/time header occupies at most forty pixels"),Bounds.GetSize().Y<=40.5);}
            if (Name==TEXT("DomainNavigation")) {TestTrue(TEXT("Labeled navigation stays within ninety-six pixels"),Bounds.GetSize().X<=96.5);}
            if (Name==TEXT("FleetTray")) {TestTrue(TEXT("Nine groups share a compact floating dock"),Bounds.GetSize().Y<=36.5&&Bounds.GetSize().X<=420.);}
            TestFalse(TEXT("Chrome leaves the central map unobstructed"),Bounds.Intersect(FBox2D(FVector2D(Size.X*.30,Size.Y*.22),FVector2D(Size.X*.70,Size.Y*.78))));
        }
        for (int32 Number=1;Number<=9;++Number)
        {
            auto* Group=CompactAction(Shell,TEXT("FleetGroup"),Number);FBox2D Bounds;
            if (TestTrue(TEXT("Every real group has an arranged compact target"),CompactWidgetBounds(Shell,Group,Size,Bounds)))
            {TestTrue(TEXT("Group target remains readable and compact"),Bounds.GetSize().X>=28&&Bounds.GetSize().X<=44.5&&Bounds.GetSize().Y>=24&&Bounds.GetSize().Y<=34.5);}
        }
        Shell->SetInspectorExpanded(true);TestTrue(TEXT("Context inspector can expand"),Shell->IsInspectorExpanded());
        Shell->SetInspectorExpanded(false);TestFalse(TEXT("Context inspector can return the map area"),Shell->IsInspectorExpanded());
        TestTrue(TEXT("Chrome and drawer state never mutate simulation"),Session->GetCampaign()->StateHash()==Before);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSplitFleetOrbitDefenseTest,"Pax.Campaign.UI.SplitFleetOrbitDefense",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSplitFleetOrbitDefenseTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    for (const EPaxAppScreen Screen : {EPaxAppScreen::Galaxy, EPaxAppScreen::Fleet})
    {
        auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
        auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
        auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
        if (!TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }
        Shell->BindCampaign(Session);
        Shell->SkipStudioIntro();
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = true;
        if (!Session->NewCampaign(Setup)) { return false; }

        const auto* Domain = Session->GetCampaign();
        const int32 Player = Session->GetPlayerEmpireId();
        TArray<int32> OwnShips;
        for (const auto& Ship : Domain->GetState().Ships)
        {
            if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { OwnShips.Add(Ship.Id); }
        }
        if (!TestEqual(TEXT("Two live starter ships"), OwnShips.Num(), 2)) { return false; }
        const int32 LocalShipId = OwnShips[0];
        const int32 TransitShipId = OwnShips[1];
        const int32 HomeSystemId = Domain->FindShip(LocalShipId)->SystemId;
        const auto* Home = Domain->FindPlanet(HomeSystemId * 10 + 1);
        if (!TestTrue(TEXT("The starting planet belongs to the player"), Home && Home->OwnerEmpireId == Player)) { return false; }
        const int32 HomeId = Home->Id;

        FPaxCampaignCommand Assign;
        Assign.Kind = EPaxCampaignCommandKind::FleetAssign;
        Assign.DefinitionId = 4;
        Assign.ShipIds = {LocalShipId, TransitShipId};
        if (!TestTrue(TEXT("Both ships join the same control group"), Session->SubmitCommand(Assign))) { return false; }

        const auto Reachable = Domain->GetReachableSystemIds(Player, HomeSystemId);
        if (!TestFalse(TEXT("There is a reachable destination for the departing member"), Reachable.empty())) { return false; }
        FPaxCampaignCommand Move;
        Move.Kind = EPaxCampaignCommandKind::Move;
        Move.ShipId = TransitShipId;
        Move.DestinationSystemId = Reachable.front();
        if (!TestTrue(TEXT("The other fleet member starts a real intersystem journey"), Session->SubmitCommand(Move))) { return false; }
        const int32 TransitBefore = Domain->FindShip(TransitShipId)->TransitTicks;
        if (!TestTrue(TEXT("The other member is in transit"), TransitBefore > 0)) { return false; }

        // Map glyphs pass the actual cohort and separately retain its control group.
        Shell->SetSelectedShipContext(LocalShipId);
        Shell->SetFleetSelection({LocalShipId});
        Shell->SetSelectedFleetNumber(4);
        Shell->ShowScreen(Screen);
        const auto* Route = Screen == EPaxAppScreen::Galaxy ? TEXT("Galaxy") : TEXT("Fleet");
        auto* Defend = CompactAction(Shell, TEXT("DefendOrbit"), HomeId);
        if (!TestNotNull(FString::Printf(TEXT("%s exposes the actual orbit defense action"), Route), Defend)
            || !TestTrue(FString::Printf(TEXT("%s enables defense for the local cohort"), Route), Defend->GetIsEnabled())) { return false; }
        Defend->OnClicked.Broadcast();

        TestEqual(TEXT("The selected member receives the orbit defense order"), Domain->FindShip(LocalShipId)->DefensePlanetId, HomeId);
        const auto* TransitShip = Domain->FindShip(TransitShipId);
        TestEqual(TEXT("The other member's travel destination is preserved"), TransitShip->DestinationSystemId, Move.DestinationSystemId);
        TestEqual(TEXT("The other member's journey keeps its progress"), TransitShip->TransitTicks, TransitBefore);
        TestEqual(TEXT("The other member receives no orbit defense order"), TransitShip->DefensePlanetId, 0);
        const auto* Fleet = Domain->GetFleet(Player, 4);
        TestTrue(TEXT("The order leaves group membership and standing defense unchanged"),
            Fleet && Fleet->ShipIds.size() == 2 && Fleet->DefensePlanetId == 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignResourceHeaderTest,"Pax.Campaign.UI.ResourceHeader",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignResourceHeaderTest::RunTest(const FString& Parameters)
{
    for (const bool bExpanded : {false, true})
    {
        auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
        auto* Session = NewObject<UPaxCampaignSubsystem>(Instance);
        auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
        if (!TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }
        Shell->BindCampaign(Session);
        Shell->SkipStudioIntro();
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = bExpanded;
        if (!Session->NewCampaign(Setup)) { return false; }
        Shell->ShowScreen(EPaxAppScreen::Galaxy);

        const auto* Label = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignResearchValue")));
        const auto* Currency = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignCurrencyLabel")));
        if (!TestNotNull(TEXT("Actual research stock or rate"), Label)
            || !TestNotNull(TEXT("Actual currency heading"), Currency)) { return false; }
        const FString CurrencyCaption = bExpanded ? TEXT("Credits") : TEXT("Einfluss");
        TestEqual(TEXT("The campaign header uses the current profile's currency"), Currency->GetText().ToString(), CurrencyCaption);
        const FName Names[] = {TEXT("CampaignEnergyValue"), TEXT("CampaignAlloysValue"),
            TEXT("CampaignInfluenceValue"), TEXT("CampaignResearchValue")};
        const EPaxUiMetric Roles[] = {EPaxUiMetric::Energy, EPaxUiMetric::Alloys, EPaxUiMetric::Influence, EPaxUiMetric::Research};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
        {
            const auto* Value = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(Names[Index]));
            if (TestNotNull(TEXT("Each resource has its own readable value"), Value))
            {
                TestTrue(TEXT("The resource value uses its semantic accent"),
                    Value->GetColorAndOpacity().GetSpecifiedColor().Equals(FPaxUiTheme::MetricColor(Roles[Index])));
            }
        }
        const auto* Domain = Session->GetCampaign();
        const int32 Player = Session->GetPlayerEmpireId();
        const auto* Empire = Domain->FindEmpire(Player);
        if (!TestNotNull(TEXT("Player empire"), Empire)) { return false; }
        const FString Caption = Label->GetText().ToString();
        if (bExpanded)
        {
            const double Rate = Domain->GetResearchRateFPPerMinute(Player) / 100.0;
            TestTrue(TEXT("Expanded campaigns start with active research production"), Rate > 0.0);
            TestTrue(TEXT("Expanded campaigns show the actual FP per minute"),
                Caption == FString::Printf(TEXT("%s FP/Spielmin"), *FString::SanitizeFloat(Rate, 0)));
        }
        else
        {
            TestTrue(TEXT("Legacy campaigns show their spendable research balance"),
                Caption == FString::Printf(TEXT("%d FP"), Empire->Stock.Research));

            const FPaxCampaignPlanet* Home = nullptr;
            for (const auto& Planet : Domain->GetState().Planets)
                if (Planet.OwnerEmpireId == Player) { Home = &Planet; break; }
            if (!TestNotNull(TEXT("Own planet for real building costs"), Home)) { return false; }
            Shell->ShowPlanet(Home->Id);
            TArray<UWidget*> PlanetWidgets;
            Shell->WidgetTree->GetAllWidgets(PlanetWidgets);
            bool bHasInfluenceCost = false;
            for (const UWidget* Item : PlanetWidgets)
                if (const auto* CostLabel = Cast<UTextBlock>(Item);
                    CostLabel && CostLabel != Currency && CostLabel->GetText().ToString() == CurrencyCaption)
                    bHasInfluenceCost = true;
            TestTrue(TEXT("A legacy planet building cost is denominated in influence"), bHasInfluenceCost);
        }

        Shell->ShowScreen(EPaxAppScreen::Shipyard);
        const auto* ShipyardCurrency = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ShipyardCurrencyCostLabel")));
        const auto* ShipyardCost = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ShipyardCurrencyCostValue")));
        if (!TestNotNull(TEXT("Named currency caption in the actual designer cost panel"), ShipyardCurrency)
            || !TestNotNull(TEXT("Actual designer cost amount"), ShipyardCost)) { return false; }
        TestEqual(TEXT("Shipyard cost uses the same profile currency as the header"),
            ShipyardCurrency->GetText().ToString(), CurrencyCaption);
        TestTrue(TEXT("The currency label keeps the authoritative design cost"),
            ShipyardCost->GetText().EqualTo(FText::AsNumber(Domain->DesignCost(Shell->GetDraftDesign()).Influence)));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOptionsRetainTogglesTest,"Pax.Campaign.UI.OptionsRetainToggles",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOptionsRetainTogglesTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    // A transient, uninitialized subsystem keeps this preference test in memory.
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    Session->SetAutoPauseMaskForTesting(0);
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual options shell"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Options);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    const int32 Kind=static_cast<int32>(EPaxCampaignEventKind::ResearchCompleted);
    auto* Enable=CompactAction(Shell.Get(),TEXT("AutoPause"),Kind);
    auto* Quality=CompactAction(Shell.Get(),TEXT("Quality"));
    auto* Scroll=Cast<UScrollBox>(Shell->WidgetTree->FindWidget(TEXT("OptionsMenuScroll")));
    if(!TestNotNull(TEXT("Actual enable-autopause action"),Enable)
        ||!TestNotNull(TEXT("Actual quality action"),Quality)
        ||!TestNotNull(TEXT("Options keeps its single scroll surface"),Scroll)){return false;}
    auto* EventLabel=CastChecked<UTextBlock>(Enable->GetContent());
    auto* QualityLabel=CastChecked<UTextBlock>(Quality->GetContent());
    const TSharedRef<SWidget> FocusTarget=Enable->TakeWidget();
    const FString EventName=EventLabel->GetText().ToString();
    const FString PriorQuality=QualityLabel->GetText().ToString();
    TestFalse(TEXT("Disabled preference is not selected"),Enable->IsSelectionMarked());
    TestFalse(TEXT("The event caption has no checkbox prefix"),EventName.StartsWith(TEXT("[")));
    Enable->OnClicked.Broadcast();
    TestTrue(TEXT("The real action enables the session preference"),Session->GetAutoPause(Kind));
    TestTrue(TEXT("Enabled autopause owns the active shell style"),Enable->IsSelectionMarked());
    TestEqual(TEXT("Selection keeps the plain event label"),EventLabel->GetText().ToString(),EventName);
    auto* Disable=CompactAction(Shell.Get(),TEXT("AutoPause"),Kind);
    if(!TestTrue(TEXT("The keyboard target is the same UMG and Slate control after toggling"),Disable==Enable&&Disable->TakeWidget()==FocusTarget)){return false;}
    Quality->OnClicked.Broadcast();
    TestTrue(TEXT("Quality updates its live value without replacing the command"),
        CompactAction(Shell.Get(),TEXT("Quality"))==Quality&&Quality->GetContent()==QualityLabel&&QualityLabel->GetText().ToString()!=PriorQuality);
    TestTrue(TEXT("Options retains the same scroll control across several preference changes"),Shell->WidgetTree->FindWidget(TEXT("OptionsMenuScroll"))==Scroll);
    Disable->OnClicked.Broadcast();
    TestFalse(TEXT("The real action disables the preference again"),Session->GetAutoPause(Kind));
    TestFalse(TEXT("Disabled preference clears the selected state"),Disable->IsSelectionMarked());
    TestFalse(TEXT("Changing a preference cannot create a campaign"),Session->HasActiveGame());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrameRateOptionTest,"Pax.Campaign.UI.FrameRateOption",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFrameRateOptionTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UPaxGameUserSettings* Settings=UPaxGameUserSettings::GetPaxSettings();
    if(!TestNotNull(TEXT("Options uses the real Pax game user settings"),Settings)){return false;}
    const float OriginalLimit=Settings->GetFrameRateLimit();
    const bool bOriginalVSync=Settings->IsVSyncEnabled();
    ON_SCOPE_EXIT
    {
        Settings->SetFrameRateLimit(OriginalLimit);
        Settings->SetVSyncEnabled(bOriginalVSync);
        Settings->ValidateSettings();
        Settings->SaveSettings();
    };
    Settings->SetFrameRateLimit(60.f);Settings->SetVSyncEnabled(true);Settings->ValidateSettings();
    TestEqual(TEXT("Default frame rate is 60 fps"),FMath::RoundToInt(Settings->GetFrameRateLimit()),60);
    TestTrue(TEXT("VSync stays enabled with the default limit"),Settings->IsVSyncEnabled());
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual options shell"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Options);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    auto* FrameRate=CompactAction(Shell.Get(),TEXT("FrameRate"));
    auto* FrameRateLabel=FrameRate?Cast<UTextBlock>(FrameRate->GetContent()):nullptr;
    if(!TestNotNull(TEXT("Options exposes the frame rate action"),FrameRate)
        ||!TestNotNull(TEXT("Frame rate action has a live label"),FrameRateLabel)){return false;}
    const FString Prefix=FPaxLocalization::CurrentLanguage()==1?TEXT("Frame rate · "):TEXT("Bildrate · ");
    TestEqual(TEXT("Frame rate option starts at 60 fps"),FrameRateLabel->GetText().ToString(),Prefix+TEXT("60 fps"));
    const TSharedRef<SWidget> FocusTarget=FrameRate->TakeWidget();
    const int32 Expected[]={120,144,30,60};
    for(int32 Value:Expected)
    {
        FrameRate->OnClicked.Broadcast();
        TestEqual(TEXT("Frame rate option cycles through the allowed limits"),FMath::RoundToInt(Settings->GetFrameRateLimit()),Value);
        TestTrue(TEXT("Frame rate keeps the same interactive control"),CompactAction(Shell.Get(),TEXT("FrameRate"))==FrameRate&&FrameRate->TakeWidget()==FocusTarget);
        TestEqual(TEXT("Frame rate label updates immediately"),FrameRateLabel->GetText().ToString(),Prefix+FString::Printf(TEXT("%d fps"),Value));
        TestTrue(TEXT("VSync remains enabled after a frame rate change"),Settings->IsVSyncEnabled());
    }
    TestTrue(TEXT("30 fps is supported"),UPaxGameUserSettings::IsAllowedFrameRateLimit(30.f));
    TestTrue(TEXT("60 fps is supported"),UPaxGameUserSettings::IsAllowedFrameRateLimit(60.f));
    TestTrue(TEXT("120 fps is supported"),UPaxGameUserSettings::IsAllowedFrameRateLimit(120.f));
    TestTrue(TEXT("144 fps is supported"),UPaxGameUserSettings::IsAllowedFrameRateLimit(144.f));
    TestFalse(TEXT("Unsupported limits are rejected"),UPaxGameUserSettings::IsAllowedFrameRateLimit(75.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMenuConsistencyTest,"Pax.Campaign.UI.MenuConsistency",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMenuConsistencyTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual campaign shell for menu routing"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    const FVector2D SmallWindow(960,540);
    const auto CheckVisible=[&](UWidget* Widget,const TCHAR* Message)
    {
        FBox2D Bounds;
        const bool bArranged=Widget&&CompactWidgetBounds(Shell.Get(),Widget,SmallWindow,Bounds);
        return TestTrue(Message,bArranged&&Bounds.Min.X>=-.5&&Bounds.Max.X<=SmallWindow.X+.5&&Bounds.Min.Y>=-.5&&Bounds.Max.Y<=SmallWindow.Y+.5);
    };
    Shell->ShowScreen(EPaxAppScreen::NewGame);
    const auto* SetupBody=Cast<UPaxHullPanel>(Shell->WidgetTree->FindWidget(TEXT("NewGamePage")));
    TestTrue(TEXT("New-game surface is an opaque shared hull"),SetupBody&&SetupBody->GetBrushColor().A>=.99f);
    CheckVisible(Shell->WidgetTree->FindWidget(TEXT("SetupSeed")),TEXT("Seed control fits the small window"));
    CheckVisible(CompactAction(Shell.Get(),TEXT("AskStart")),TEXT("Campaign start stays on screen below the scrolling form"));
    auto* OwnRace=CompactAction(Shell.Get(),TEXT("Race"),-1,true);
    if(!TestNotNull(TEXT("New game exposes the real custom-race action"),OwnRace)){return false;}
    OwnRace->OnClicked.Broadcast();
    OwnRace=CompactAction(Shell.Get(),TEXT("Race"),-1,true);
    TestTrue(TEXT("Custom race uses the same selected-bezel state as a preset"),OwnRace&&OwnRace->IsSelectionMarked());

    Shell->ShowScreen(EPaxAppScreen::Options);
    const auto* OptionsBody=Cast<UPaxHullPanel>(Shell->WidgetTree->FindWidget(TEXT("OptionsPage")));
    TestTrue(TEXT("Options surface is an opaque shared hull"),OptionsBody&&OptionsBody->GetBrushColor().A>=.99f);
    CheckVisible(CompactAction(Shell.Get(),TEXT("ApplyOptions")),TEXT("Apply display settings fits the same small window"));

    Shell->ShowScreen(EPaxAppScreen::Title);
    auto* Quit=CompactAction(Shell.Get(),TEXT("AskQuit"));
    if(!TestNotNull(TEXT("Title has a real quit command to request confirmation"),Quit)){return false;}
    Quit->OnClicked.Broadcast();
    auto* Layer=Shell->WidgetTree->FindWidget(TEXT("ShellConfirmationLayer"));
    auto* Frame=Cast<UPaxHullPanel>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation")));
    TestTrue(TEXT("Confirmation owns a visible blocker and a solid shared hull"),Layer&&Layer->IsVisible()&&Frame&&Frame->GetBrushColor().A>=.99f);
    auto* Cancel=CompactAction(Shell.Get(),TEXT("CloseModal"));
    if(CheckVisible(Cancel,TEXT("Cancel remains a visible themed command"))){Cancel->OnClicked.Broadcast();}
    TestTrue(TEXT("Cancel hides the full confirmation layer"),Layer&&!Layer->IsVisible());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTextLeafSlateLifetimeTest,"Pax.Campaign.UI.TextLeafSlateLifetime",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTextLeafSlateLifetimeTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual options shell for abandoned-label lifetime"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::NewGame);
    TSharedPtr<STextBlock> OldSlate;TWeakObjectPtr<UTextBlock> OldLabel;TWeakObjectPtr<UTexture2D> BrushResource;const FSlateBrush* OldOwnedBrush=nullptr;FSlateBrush Expected;
    {
        auto* Control=CompactAction(Shell.Get(),TEXT("Race"),-1,true);auto* Label=Control?Cast<UTextBlock>(Control->GetContent()):nullptr;
        if(!TestNotNull(TEXT("Actual custom race control's text leaf"),Label)){return false;}
        // A later nonvirtual base setter must also be snapshotted on release.
        // This object has no initialized GPU resource; only its GC lifetime is tested.
        auto* Resource=NewObject<UTexture2D>(GetTransientPackage());BrushResource=Resource;
        FSlateBrush WithResource=Label->GetStrikeBrush();WithResource.SetResourceObject(Resource);Label->SetStrikeBrush(WithResource);
        OldLabel=Label;OldOwnedBrush=&Label->GetStrikeBrush();Expected=Label->GetStrikeBrush();
        OldSlate=StaticCastSharedRef<STextBlock>(Label->TakeWidget());
        // Keep only Slate, exactly as a retained layout/focus path may do;
        // changing the custom-race form removes the old UMG control hierarchy.
        Control->OnClicked.Broadcast();
    }
    CollectGarbage(RF_NoFlags);
    TestFalse(TEXT("Rebuilding the custom-race form releases the abandoned UMG text leaf"),OldLabel.IsValid());
    const FSlateBrush* LiveBrush=OldSlate->GetStrikeBrush();
    const bool OwnedBySlate=LiveBrush&&LiveBrush!=OldOwnedBrush;
    if(!TestTrue(TEXT("Retained Slate text must not reference a destroyed UMG StrikeBrush"),OwnedBySlate))
    {OldSlate.Reset();return false;} // Do not dereference the known old dangling address in RED.
    TestEqual(TEXT("Retained Slate preserves the former brush drawing mode"),static_cast<int32>(LiveBrush->DrawAs),static_cast<int32>(Expected.DrawAs));
    TestTrue(TEXT("Retained Slate preserves the former brush size"),FVector2D(LiveBrush->ImageSize).Equals(FVector2D(Expected.ImageSize)));
    TestTrue(TEXT("Slate-owned brush keeps its resource alive without retaining its former widget"),BrushResource.IsValid()&&LiveBrush->GetResourceObject()==BrushResource.Get());
    ChurnThemeStack();OldSlate->SlatePrepass(1.f);
    const FVector2D Desired=OldSlate->GetDesiredSize();
    TestTrue(TEXT("Retained Slate remains measurable after real UMG garbage collection"),FMath::IsFinite(Desired.X)&&FMath::IsFinite(Desired.Y)&&Desired.X>0&&Desired.Y>0);
    OldSlate.Reset();CollectGarbage(RF_NoFlags);
    TestFalse(TEXT("Slate-owned brush metadata cannot retain the abandoned UMG leaf"),OldLabel.IsValid());
    TestFalse(TEXT("Releasing Slate releases the brush resource without a retention cycle"),BrushResource.IsValid());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxComboGeneratedRowLifetimeTest,"Pax.Campaign.UI.ComboGeneratedRowLifetime",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxComboGeneratedRowLifetimeTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual shell for its two combo-row generators"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();
    for(bool Research:{false,true})
    {
        if(Research)
        {
            FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
            if(!TestTrue(TEXT("Actual campaign unlocks the research page"),Session->NewCampaign(Setup))){return false;}
            Shell->ShowScreen(EPaxAppScreen::Research);
        }
        else{Shell->ShowScreen(EPaxAppScreen::NewGame);}
        auto* Choice=Research?Cast<UComboBoxString>(Shell->WidgetTree->FindWidget(TEXT("ResearchCategoryChoice"))):nullptr;
        if(!Research)
        {
            TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
            for(auto* Widget:Widgets){if(auto* Candidate=Cast<UComboBoxString>(Widget);Candidate&&Candidate->GetOptionCount()==3&&Candidate->GetOptionAtIndex(0)==TEXT("8")){Choice=Candidate;break;}}
        }
        if(!TestNotNull(TEXT("Actual bound combo generator"),Choice)||!TestTrue(TEXT("Production row delegate is bound"),Choice->OnGenerateWidgetEvent.IsBound())){return false;}
        TSharedPtr<SWidget> SlateRow;TWeakObjectPtr<UWidget> GeneratedRow;TWeakObjectPtr<UTextBlock> GeneratedLabel;
        const FString Option=Research?TEXT("Alle Bereiche"):TEXT("8");
        {
            // This is the exact public callback then TakeWidget sequence used
            // by UComboBoxString::HandleGenerateWidget, without retaining UMG.
            UWidget* Row=Choice->OnGenerateWidgetEvent.Execute(Option);
            if(!TestNotNull(TEXT("Production generator returns a real row"),Row)){return false;}
            GeneratedRow=Row;SlateRow=Row->TakeWidget();
            UWidget* Root=Row;if(auto* User=Cast<UUserWidget>(Row)){Root=User->WidgetTree?User->WidgetTree->RootWidget.Get():nullptr;}
            if(Root){UWidgetTree::ForWidgetAndChildren(Root,[&](UWidget* Widget){if(auto* Text=Cast<UTextBlock>(Widget);Text&&Text->GetText().ToString()==Option){GeneratedLabel=Text;}});}
        }
        if(!TestTrue(TEXT("Generated row owns the actual requested label"),GeneratedLabel.IsValid())){return false;}
        CollectGarbage(RF_NoFlags);
        const bool Alive=GeneratedRow.IsValid()&&GeneratedLabel.IsValid();
        TestTrue(Research?TEXT("Research row and wrapped label survive while their actual Slate row is retained"):TEXT("Regular combo row and label survive while their actual Slate row is retained"),Alive);
        if(Alive)
        {
            ChurnThemeStack();SlateRow->SlatePrepass(1.f);
            TestEqual(TEXT("Garbage collection preserves the row's actual text"),GeneratedLabel->GetText().ToString(),Option);
            TestTrue(TEXT("Live generated Slate row retains measurable content"),SlateRow->GetDesiredSize().Y>0);
            TestTrue(TEXT("Generated row preserves the effective compact thirteen-pixel font"),FMath::IsNearlyEqual(GeneratedLabel->GetFont().Size,13.f));
            TestEqual(TEXT("Generated row preserves the original complete tooltip"),GeneratedLabel->GetToolTipText().ToString(),Option);
            if(Research){TestTrue(TEXT("Research row preserves its bounded wrapped width"),FMath::IsNearlyEqual(SlateRow->GetDesiredSize().X,212.,.5));}
            else{TestTrue(TEXT("Regular row remains bounded without forcing a wide short label"),SlateRow->GetDesiredSize().X<=290.5);}
        }
        SlateRow.Reset();CollectGarbage(RF_NoFlags);
        TestFalse(TEXT("Releasing Slate releases its generated UMG row without a retention cycle"),GeneratedRow.IsValid());
        TestFalse(TEXT("Releasing the generated row also releases its label"),GeneratedLabel.IsValid());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloLayerClearanceTest,"Pax.Campaign.UI.HoloLayerClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHoloLayerClearanceTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World){return false;}
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if(!TestTrue(TEXT("Actual physical campaign for instrument layout"),Session->NewCampaign(Setup))){return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetUserPaused(true);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->EnterSystemView(1);
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();Map->SetOrbitCamera(Rig->GetOrbitComponent());
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if(!TestNotNull(TEXT("Actual shell containing both inspector and holotable"),Shell.Get())){return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),nullptr,nullptr);
    for(const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {if(Ship.OwnerEmpireId==0&&Ship.Hull>0){Shell->SetSelectedShipContext(Ship.Id);break;}}
    Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),nullptr,nullptr);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();
    auto* Holo=Shell->GetHoloSystemWidget();
    if(!TestNotNull(TEXT("Actual nested system instruments"),Holo)||!TestTrue(TEXT("System instruments are active"),Holo->IsActiveSystem())){return false;}
    auto* Menu=Cast<UPaxShellActionButton>(Holo->WidgetTree->FindWidget(TEXT("HoloLayerMenu")));
    auto* FirstLayer=Cast<UCheckBox>(Holo->WidgetTree->FindWidget(TEXT("HoloLayer0")));
    if(!TestNotNull(TEXT("Actual display-menu action"),Menu)||!TestNotNull(TEXT("Actual first layer toggle"),FirstLayer)){return false;}
    Menu->OnClicked.Broadcast();
    UWidget* Popup=FirstLayer->GetParent();while(Popup&&!Cast<UBorder>(Popup)){Popup=Popup->GetParent();}
    auto* Inspector=Shell->WidgetTree->FindWidget(TEXT("CampaignInspector"));auto* Tray=Shell->WidgetTree->FindWidget(TEXT("FleetTray"));
    const uint64 Before=Session->GetCampaign()->StateHash();
    for(const FVector2D Size:{FVector2D(960,540),FVector2D(1280,720),FVector2D(1920,1080)})
    {
        Shell->NativeTick(FGeometry::MakeRoot(Size,FSlateLayoutTransform()),0.f);Shell->SetInspectorExpanded(true);
        FBox2D MenuBounds,PopupBounds,InspectorBounds,TrayBounds;
        if(!TestTrue(TEXT("Display action has real arranged bounds"),CompactWidgetBounds(Shell.Get(),Menu,Size,MenuBounds))
            ||!TestTrue(TEXT("Open layer popup has real arranged bounds"),CompactWidgetBounds(Shell.Get(),Popup,Size,PopupBounds))
            ||!TestTrue(TEXT("Expanded ship inspector has real arranged bounds"),CompactWidgetBounds(Shell.Get(),Inspector,Size,InspectorBounds))
            ||!TestTrue(TEXT("Floating fleet tray has real arranged bounds"),CompactWidgetBounds(Shell.Get(),Tray,Size,TrayBounds))){continue;}
        for(const FBox2D& Bounds:{MenuBounds,PopupBounds})
        {
            TestTrue(TEXT("Display controls remain fully inside the real viewport"),Bounds.Min.X>=0&&Bounds.Min.Y>=0&&Bounds.Max.X<=Size.X+.1&&Bounds.Max.Y<=Size.Y+.1);
            TestFalse(TEXT("Display controls cannot be covered by the expanded right inspector"),Bounds.Intersect(InspectorBounds));
            TestFalse(TEXT("Display controls do not collide with the floating fleet tray"),Bounds.Intersect(TrayBounds));
        }
        AddInfo(FString::Printf(TEXT("Layer clearance %.0fx%.0f: action(%.1f,%.1f)-(%.1f,%.1f), popup(%.1f,%.1f)-(%.1f,%.1f), inspector(%.1f,%.1f)-(%.1f,%.1f), tray(%.1f,%.1f)-(%.1f,%.1f)"),Size.X,Size.Y,
            MenuBounds.Min.X,MenuBounds.Min.Y,MenuBounds.Max.X,MenuBounds.Max.Y,PopupBounds.Min.X,PopupBounds.Min.Y,PopupBounds.Max.X,PopupBounds.Max.Y,
            InspectorBounds.Min.X,InspectorBounds.Min.Y,InspectorBounds.Max.X,InspectorBounds.Max.Y,TrayBounds.Min.X,TrayBounds.Min.Y,TrayBounds.Max.X,TrayBounds.Max.Y));
    }
    TestTrue(TEXT("Layer-menu layout cannot mutate authoritative state"),Before==Session->GetCampaign()->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStudioFrontEndTest,"Pax.Campaign.UI.StudioFrontEnd",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxStudioFrontEndTest::RunTest(const FString& Parameters)
{
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!Shell) {return false;}Shell->BindCampaign(Session);const auto SlateRoot=Shell->TakeWidget();
    TStrongObjectPtr<UGameInstance> KeepInstance(Instance);
    TStrongObjectPtr<UPaxCampaignSubsystem> KeepSession(Session);
    TestTrue(TEXT("Normal application starts with a dedicated studio phase"),Shell->IsStudioIntroActive());
    TestTrue(TEXT("Studio phase requests the front-end presentation"),Shell->IsFrontEndPresentationActive());
    auto* IntroFrame=Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("StudioIntro")));
    auto* IntroLogo=Cast<UImage>(Shell->WidgetTree->FindWidget(TEXT("StudioIntroLogo")));
    auto* IntroFit=Cast<UScaleBox>(Shell->WidgetTree->FindWidget(TEXT("StudioIntroFit")));
    if(TestNotNull(TEXT("Studio has its full-viewport backdrop"),IntroFrame))
    {
        TestTrue(TEXT("Studio backdrop is opaque black"),IntroFrame->GetBrushColor().Equals(FLinearColor::Black,.001f));
        TestTrue(TEXT("Studio backdrop has no inset padding"),IntroFrame->GetPadding()==FMargin(0));
    }
    TestNotNull(TEXT("Studio has the actual logo image control"),IntroLogo);
    if(TestNotNull(TEXT("Studio has an aspect-preserving image fit"),IntroFit))
    {
        TestEqual(TEXT("Whole logo fits without cropping"),IntroFit->GetStretch(),EStretch::ScaleToFit);
        TestEqual(TEXT("Logo can scale both up and down"),IntroFit->GetStretchDirection(),EStretchDirection::Both);
    }
    if(IntroLogo&&IntroFit&&IntroFrame)
    {
        // Canonical texture presence is a separate native import/capture gate.
        // This transient fixture tests the production layout at the actual
        // supplied image dimensions without inventing an imported asset.
        TStrongObjectPtr<UTexture2D> LayoutTexture(UTexture2D::CreateTransient(2560,1440));
        if(TestNotNull(TEXT("Source-size texture for actual Slate layout"),LayoutTexture.Get()))
        {
            IntroLogo->SetBrushFromTexture(LayoutTexture.Get(),true);
            IntroLogo->SetVisibility(ESlateVisibility::HitTestInvisible);
            if(auto* Fallback=Shell->WidgetTree->FindWidget(TEXT("StudioIntroName"))){Fallback->SetVisibility(ESlateVisibility::Collapsed);}
            TestTrue(TEXT("Logo has no image color tint"),IntroLogo->GetColorAndOpacity().Equals(FLinearColor::White,.001f));
            TestTrue(TEXT("Logo brush has no color tint"),IntroLogo->GetBrush().TintColor.GetSpecifiedColor().Equals(FLinearColor::White,.001f));
            for(const FVector2D Size:{FVector2D(1280,720),FVector2D(1920,1080),FVector2D(1280,800)})
            {
                FBox2D FrameBounds,LogoBounds;
                if(TestTrue(TEXT("Opaque studio backdrop has actual arranged geometry"),CompactWidgetBounds(Shell,IntroFrame,Size,FrameBounds))
                    &&TestTrue(TEXT("Logo has actual arranged geometry"),CompactWidgetBounds(Shell,IntroLogo,Size,LogoBounds)))
                {
                    const double Scale=FMath::Min(Size.X/2560.,Size.Y/1440.);
                    const FVector2D ExpectedSize(2560.*Scale,1440.*Scale);
                    TestTrue(TEXT("Black backdrop covers the entire viewport"),FrameBounds.Min.Equals(FVector2D::ZeroVector,1.)&&FrameBounds.Max.Equals(Size,1.));
                    TestTrue(TEXT("Every logo edge remains visible at the original aspect ratio"),LogoBounds.GetSize().Equals(ExpectedSize,1.)
                        &&LogoBounds.GetCenter().Equals(Size*.5,1.)&&LogoBounds.Min.X>=-.5&&LogoBounds.Min.Y>=-.5
                        &&LogoBounds.Max.X<=Size.X+.5&&LogoBounds.Max.Y<=Size.Y+.5);
                }
            }
        }
    }
    Shell->NativeTick(FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform()),0.f);
    Shell->NativeTick(FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform()),2.9f);
    TestTrue(TEXT("The studio is still visible before three seconds"),Shell->IsStudioIntroActive());
    const FKeyEvent Skip(EKeys::SpaceBar,FModifierKeysState(),0,false,0,0);
    TestTrue(TEXT("Skipping consumes the key at the actual Slate boundary"),SlateRoot->OnPreviewKeyDown(FGeometry(),Skip).IsEventHandled());
    TestFalse(TEXT("Skip dismisses the studio phase"),Shell->IsStudioIntroActive());
    TestEqual(TEXT("Skip reaches the title without starting a campaign"),Shell->GetScreen(),EPaxAppScreen::Title);
    TestFalse(TEXT("Skip cannot activate the title action behind it"),Session->HasActiveGame());
    if (const auto* MenuBackdrop=Shell->WidgetTree->FindWidget(TEXT("MeshyMenuBackdrop")))
    {
        TestEqual(TEXT("The dense menu backdrop never obscures the title composition"),
            MenuBackdrop->GetVisibility(),ESlateVisibility::Collapsed);
    }
    if (auto* Panorama=Shell->WidgetTree->FindWidget(TEXT("TitleFallbackBackdrop")))
    {
        TestEqual(TEXT("The title artwork is available before the orbital camera takes over"),
            Panorama->GetVisibility(),ESlateVisibility::HitTestInvisible);
        Shell->SetTitleSceneVisible(true);
        TestEqual(TEXT("The illustration gives way to the live orbital camera"),
            Panorama->GetVisibility(),ESlateVisibility::Collapsed);
        Shell->SetTitleSceneVisible(false);
        TestEqual(TEXT("The illustration returns when the orbital view is unavailable"),
            Panorama->GetVisibility(),ESlateVisibility::HitTestInvisible);
    }
    auto* Timed=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());Timed->BindCampaign(Session);const auto TimedRoot=Timed->TakeWidget();
    Timed->NativeTick(FGeometry::MakeRoot(FVector2D::ZeroVector,FSlateLayoutTransform()),90.f);
    TestTrue(TEXT("Unarranged cold startup cannot consume the intro"),Timed->IsStudioIntroActive());
    TestEqual(TEXT("Unarranged time is not visible logo time"),Timed->GetStudioIntroElapsedSeconds(),0.f);
    const FGeometry VisibleGeometry=FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform());
    Timed->NativeTick(VisibleGeometry,20.f);
    TestTrue(TEXT("A slow first visible frame still presents the logo"),Timed->IsStudioIntroActive());
    TestEqual(TEXT("Visible presentation clock begins at the first actual layout tick"),Timed->GetStudioIntroElapsedSeconds(),0.f);
    Timed->NativeTick(VisibleGeometry,2.9f);
    TestTrue(TEXT("Automatic intro lasts at least three visible seconds"),Timed->IsStudioIntroActive());
    Timed->NativeTick(VisibleGeometry,.11f);
    TestFalse(TEXT("Studio automatically ends after three visible seconds"),Timed->IsStudioIntroActive());
    TestEqual(TEXT("Automatic transition reaches the existing title"),Timed->GetScreen(),EPaxAppScreen::Title);
    Timed->ShowScreen(EPaxAppScreen::Options);Timed->ShowScreen(EPaxAppScreen::Title);Timed->NativeTick(VisibleGeometry,0.f);
    TestFalse(TEXT("Returning to the menu cannot replay the once-only intro"),Timed->IsStudioIntroActive());
    auto* MouseSkipped=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());MouseSkipped->BindCampaign(Session);const auto MouseRoot=MouseSkipped->TakeWidget();
    const FKeyEvent Repeat(EKeys::SpaceBar,FModifierKeysState(),0,true,0,0);
    TestTrue(TEXT("Held repeat key is consumed by the intro"),MouseRoot->OnPreviewKeyDown(FGeometry(),Repeat).IsEventHandled());
    TestTrue(TEXT("Held repeat alone cannot skip the studio"),MouseSkipped->IsStudioIntroActive());
    const TSet<FKey> Pressed={EKeys::LeftMouseButton};const FPointerEvent Mouse(0,FVector2D(20,20),FVector2D(20,20),Pressed,EKeys::LeftMouseButton,0.f,FModifierKeysState());
    TestTrue(TEXT("Studio consumes the mouse-down used to skip"),MouseRoot->OnPreviewMouseButtonDown(FGeometry(),Mouse).IsEventHandled());
    TestTrue(TEXT("Mouse skip reaches title without starting the action beneath"),!MouseSkipped->IsStudioIntroActive()&&!Session->HasActiveGame());
    auto* Studio=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("TitleStudio")));
    auto* Version=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("TitleVersion")));
    if (TestNotNull(TEXT("Title has an actual studio credit"),Studio)) {TestEqual(TEXT("Studio spelling is exact"),Studio->GetText().ToString(),FString(TEXT("SeBBos chaotiKKK Game Studio")));}
    FString ConfiguredVersion;
    const bool bVersionConfigured = GConfig && GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"),
        TEXT("ProjectVersion"), ConfiguredVersion, GGameIni) && !ConfiguredVersion.IsEmpty();
    if (TestNotNull(TEXT("Title shows the configured release version"),Version)
        && TestTrue(TEXT("The active project config declares a release version"), bVersionConfigured))
    {
        TestEqual(TEXT("The title version matches the active project configuration"),
            Version->GetText().ToString(), FString(TEXT("Version ")) + ConfiguredVersion);
    }
    for (const FVector2D Size:{FVector2D(1920,1080),FVector2D(1280,720)})
    {
        FBox2D MenuBounds,NewBounds;auto* Menu=Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("TitleMenu")));
        if (TestNotNull(TEXT("Native title menu"),Menu))
        {
            TestTrue(TEXT("Title menu has a readable panel brush"),Menu->Background.DrawAs!=ESlateBrushDrawType::NoDrawType);
            if (TestTrue(TEXT("Menu is arranged without scrolling"),CompactWidgetBounds(Shell,Menu,Size,MenuBounds)))
            {TestTrue(TEXT("Title menu remains compact at both desktop sizes"),MenuBounds.GetSize().X<=320&&MenuBounds.Min.Y>=0&&MenuBounds.Max.Y<=Size.Y);}
        }
        if (TestTrue(TEXT("Actual new-game action has geometry"),CompactWidgetBounds(Shell,Shell->WidgetTree->FindWidget(TEXT("TitleNew")),Size,NewBounds)))
        {TestTrue(TEXT("Title action keeps the readable forty-pixel metal target"),NewBounds.GetSize().Y>=38&&NewBounds.GetSize().Y<=44.5);}
        if(auto* NewButton=Cast<UButton>(Shell->WidgetTree->FindWidget(TEXT("TitleNew"))))
        {
            const auto& Style=NewButton->GetStyle();
            TestTrue(TEXT("Idle title action has a visible control surface"),Style.Normal.DrawAs!=ESlateBrushDrawType::NoDrawType);
            TestFalse(TEXT("Hovered title action is visually distinct"),Style.Normal.TintColor==Style.Hovered.TintColor);
        }
    }
    const auto CheckSmallTitle=[&](bool bCampaignActive)
    {
        const FIntPoint PixelSize(960,540);
        const FVector2D Viewport(PixelSize.X,PixelSize.Y);
        const float Scale=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(PixelSize);
        const FGeometry Geometry=FGeometry::MakeRoot(Viewport/Scale,FSlateLayoutTransform(Scale));
        SlateRoot->SlatePrepass(Scale);
        const auto Bounds=[&](const UWidget* Widget,FBox2D& Rect)
        {
            if(!Widget)return false;
            const auto Cached=Widget->GetCachedWidget();
            return Cached.IsValid()&&CompactBounds(SlateRoot,Geometry,Cached.ToSharedRef(),Rect);
        };
        auto* Menu=Cast<UBorder>(Shell->GetWidgetFromName(TEXT("TitleMenu")));
        auto* Rows=Menu?Cast<UPanelWidget>(Menu->GetContent()):nullptr;
        if(!TestNotNull(TEXT("960x540 title has the real action rows"),Rows))return;
        FBox2D MenuRect,StudioRect,VersionRect;
        if(!TestTrue(TEXT("960x540 title menu, studio and version are all arranged"),
            Bounds(Menu,MenuRect)&&Bounds(Studio,StudioRect)&&Bounds(Version,VersionRect)))return;
        TestTrue(TEXT("960x540 title menu leaves the studio and version unobstructed"),
            MenuRect.Min.Y>StudioRect.Max.Y&&MenuRect.Max.Y<VersionRect.Min.Y
            &&MenuRect.Min.X>=0.&&MenuRect.Max.X<=Viewport.X&&VersionRect.Max.Y<=Viewport.Y);
        const auto* Resume=Cast<UPaxShellActionButton>(Shell->GetWidgetFromName(TEXT("TitleResume")));
        const auto* Save=Cast<UPaxShellActionButton>(Shell->GetWidgetFromName(TEXT("TitleSave")));
        FBox2D ResumeRect;
        TestTrue(TEXT("Fortsetzen is arranged exactly when a real campaign exists"),Resume&&Bounds(Resume,ResumeRect)==bCampaignActive);
        TestTrue(TEXT("Spiel speichern follows the real campaign state"),Save&&Save->GetIsEnabled()==bCampaignActive);

        int32 VisibleActions=0;
        for(auto* RowWidget:Rows->GetAllChildren())
        {
            const auto* RowBox=Cast<USizeBox>(RowWidget);
            const auto* Action=RowBox?Cast<UPaxShellActionButton>(RowBox->GetContent()):nullptr;
            FBox2D ActionRect;
            if(!Bounds(Action,ActionRect))continue;
            ++VisibleActions;
            const auto* Label=Cast<UTextBlock>(Action->GetContent());
            if(const auto* Contents=Cast<UPanelWidget>(Action->GetContent()))
            {
                for(const auto* Child:Contents->GetAllChildren())
                {
                    if(const auto* Text=Cast<UTextBlock>(Child)){Label=Text;break;}
                }
            }
            FBox2D LabelRect;
            if(!TestTrue(TEXT("Visible title action has its actual arranged text label"),Bounds(Label,LabelRect)))continue;
            const FString Caption=Label->GetText().ToString();
            const double DesiredTextWidth=Label->GetDesiredSize().X*Scale;
            TestTrue(FString::Printf(TEXT("960x540 title action '%s' is fully inside the menu"),*Caption),
                ActionRect.Min.Y>=MenuRect.Min.Y&&ActionRect.Max.Y<=MenuRect.Max.Y&&ActionRect.GetSize().Y>=32.
                &&ActionRect.Min.X>=MenuRect.Min.X&&ActionRect.Max.X<=MenuRect.Max.X);
            TestTrue(FString::Printf(TEXT("960x540 label '%s' leaves six pixels of text room before the button bevel"),*Caption),
                DesiredTextWidth>0.&&LabelRect.GetSize().X>=DesiredTextWidth+6.
                &&LabelRect.Min.X>=ActionRect.Min.X&&LabelRect.Max.X<=ActionRect.Max.X);
        }
        TestEqual(TEXT("960x540 has every title action, including Save in both states"),VisibleActions,bCampaignActive?7:6);
    };
    CheckSmallTitle(false);
    TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
    for (auto* Widget:Widgets) {if (const auto* Text=Cast<UTextBlock>(Widget))
        {const FString Copy=Text->GetText().ToString();TestFalse(TEXT("Title contains no old advertising copy"),Copy.Contains(TEXT("EIN REICH ZWISCHEN"))||Copy.Contains(TEXT("Welten entdecken."))||Copy.Contains(TEXT("Die Sterne sind Ihre Karte.")));}}
    auto* New=CompactAction(Shell,TEXT("Route"),static_cast<int32>(EPaxAppScreen::NewGame));
    if (TestNotNull(TEXT("Actual setup navigation"),New)) {New->OnClicked.Broadcast();}
    auto* Start=CompactAction(Shell,TEXT("AskStart"));if (TestNotNull(TEXT("Actual normal campaign start"),Start)) {Start->OnClicked.Broadcast();}
    TestTrue(TEXT("Normal new game is created by the real setup action"),Session->HasActiveGame());
    if (Session->HasActiveGame())
    {
        TestEqual(TEXT("Normal UI games explicitly opt into the physical world"),Session->GetCampaign()->GetState().Setup.PhysicalWorldVersion,1);
        TestEqual(TEXT("Normal UI games opt into the new research pacing"),Session->GetCampaign()->GetState().Setup.ResearchPacingVersion,1);
        if (auto* Goals=CompactAction(Shell,TEXT("OpeningToggle")))
        {
            auto* Research=CompactAction(Shell,TEXT("OpeningResearch"),INDEX_NONE);
            const FVector2D LayoutSize(1280,720);
            FBox2D Bounds;
            if(!TestTrue(TEXT("Optional research goal is arranged and enabled"),Research&&Research->GetIsEnabled()
                &&CompactWidgetBounds(Shell,Research,LayoutSize,Bounds))) { return false; }
            Goals->OnClicked.Broadcast();
            TestFalse(TEXT("Collapsed goals leave no arranged research action to click or focus"),
                CompactWidgetBounds(Shell,Research,LayoutSize,Bounds));
            TestTrue(TEXT("Collapsing the goals retains the existing action"),
                CompactAction(Shell,TEXT("OpeningResearch"),INDEX_NONE)==Research);
            if (TestNotNull(TEXT("Collapsed goals can be opened again"),Goals=CompactAction(Shell,TEXT("OpeningToggle"))))
            {
                Goals->OnClicked.Broadcast();
                if (TestTrue(TEXT("Reopening restores the same action to the Slate layout"),
                    CompactAction(Shell,TEXT("OpeningResearch"),INDEX_NONE)==Research
                    &&Research->GetIsEnabled()&&CompactWidgetBounds(Shell,Research,LayoutSize,Bounds)))
                {
                    Research->OnClicked.Broadcast();
                    TestEqual(TEXT("Opening goal opens the real research screen"),Shell->GetScreen(),EPaxAppScreen::Research);
                }
            }
        }
        else {AddError(TEXT("Optional starting goals are absent in a normal campaign"));}
    }
    TestFalse(TEXT("Strategy no longer asks for the title presentation"),Shell->IsFrontEndPresentationActive());
    if(Session->HasActiveGame())
    {
        Shell->ShowScreen(EPaxAppScreen::Title);
        CheckSmallTitle(true);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxThemeStatePreservationTest,"Pax.Campaign.UI.ThemeStatePreservation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxThemeStatePreservationTest::RunTest(const FString& Parameters)
{
    if (!GEngine) {return false;}
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/(TEXT("ui-preferences-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());if (!Shell) {return false;}
    Shell->BindCampaign(Session);Shell->SkipStudioIntro();FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!Session->NewCampaign(Setup)) {return false;}
    Shell->ShowScreen(EPaxAppScreen::Shipyard);
    auto* Name=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("CampaignDesignName")));
    if (!TestNotNull(TEXT("Actual draft name entry"),Name)) {return false;}
    Name->SetText(FText::FromString(TEXT("Atlas II")));Name->OnTextCommitted.Broadcast(Name->GetText(),ETextCommit::OnEnter);
    const FPaxCampaignDesign Draft=Shell->GetDraftDesign();
    Shell->ShowScreen(EPaxAppScreen::Research);
    auto* Search=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    if (!TestNotNull(TEXT("Actual research query"),Search)) {return false;}Search->SetText(FText::FromString(TEXT("energie")));
    const uint64 StateBefore=Session->GetCampaign()->StateHash();const FLinearColor FleetPalette=FPaxUiTheme::Ink();
    Shell->ShowScreen(EPaxAppScreen::Options);
    for (int32 Theme:{1,0})
    {
        auto* Choice=CompactAction(Shell,TEXT("InterfaceTheme"),Theme);
        if (!TestNotNull(TEXT("Both actual interface designs are offered in Options"),Choice)) {return false;}
        Choice->OnClicked.Broadcast();TestEqual(TEXT("Options selects the actual presentation preference"),Settings->GetInterfaceTheme(),Theme);
        if (Theme==1) {TestFalse(TEXT("Imperial atlas uses a distinct palette"),FPaxUiTheme::Ink().Equals(FleetPalette));}
        TestTrue(TEXT("Theme does not mutate the authoritative campaign"),Session->GetCampaign()->StateHash()==StateBefore);
    }
    TestTrue(TEXT("UI preference is saved through an isolated settings adapter"),Settings->SaveCount>=2&&IFileManager::Get().FileExists(*Settings->IsolatedFile));
    Shell->ShowScreen(EPaxAppScreen::Shipyard);const auto& AfterDraft=Shell->GetDraftDesign();
    TestTrue(TEXT("Theme preserves draft identity, name, hull, core and equipment"),AfterDraft.Id==Draft.Id&&AfterDraft.Name==Draft.Name&&AfterDraft.HullId==Draft.HullId&&AfterDraft.CoreId==Draft.CoreId&&AfterDraft.ModuleIds==Draft.ModuleIds);
    Shell->ShowScreen(EPaxAppScreen::Research);Search=Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    if (TestNotNull(TEXT("Research filter remains a real entry after restyling"),Search)) {TestEqual(TEXT("Theme preserves the typed research filter"),Search->GetText().ToString(),FString(TEXT("energie")));}
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactOptionsTest,
    "Pax.Campaign.UI.CombatImpactOptions",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactOptionsTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? GEngine->GameUserSettings : nullptr);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    if (!Settings.IsValid()) { return false; }
    Settings->SetToDefaults();
    Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
        /TEXT("QualityUpgrade")/(TEXT("impact-options-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
    if (GEngine) { GEngine->GameUserSettings=Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings=PreviousSettings.Get(); }
        IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
    };
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Actual options shell with impact controls"),Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Options);
    Shell->TakeWidget();
    auto* Master=CompactAction(Shell.Get(),TEXT("CombatImpact"));
    auto* Shake=CompactAction(Shell.Get(),TEXT("CombatShake"));
    auto* Hitstop=CompactAction(Shell.Get(),TEXT("CombatHitstop"));
    auto* Strength=CompactAction(Shell.Get(),TEXT("HapticStrength"));
    auto* Mono=CompactAction(Shell.Get(),TEXT("HapticMono"));
    if (!TestNotNull(TEXT("Master impact switch is a real options action"),Master)
        ||!TestNotNull(TEXT("Separate shake switch is a real options action"),Shake)
        ||!TestNotNull(TEXT("Separate hitstop switch is a real options action"),Hitstop)
        ||!TestNotNull(TEXT("Independent haptic strength is a real options action"),Strength)
        ||!TestNotNull(TEXT("Haptic mono is a real options action"),Mono)) { return false; }
    TestTrue(TEXT("Impact defaults on"),Settings->GetCombatImpactEnabled());
    TestTrue(TEXT("Haptic strength defaults to full"),FMath::IsNearlyEqual(Settings->GetHapticGain(),1.f));
    TestFalse(TEXT("Haptic mono defaults off"),Settings->GetHapticMono());
    Master->OnClicked.Broadcast();
    TestFalse(TEXT("The real action disables the master switch"),Settings->GetCombatImpactEnabled());
    TestTrue(TEXT("The master action paints its off state"),
        Cast<UTextBlock>(Master->GetContent())->GetText().ToString().EndsWith(TEXT("aus")));
    Shake->OnClicked.Broadcast();
    TestFalse(TEXT("The separate shake action disables shake"),Settings->GetCombatShakeEnabled());
    Hitstop->OnClicked.Broadcast();
    TestFalse(TEXT("The separate hitstop action disables hitstop"),Settings->GetCombatHitstopEnabled());
    Strength->OnClicked.Broadcast();
    TestTrue(TEXT("The haptic control wraps from full to silence"),Settings->GetHapticGain()==0.f);
    TestTrue(TEXT("The haptic control paints silence"),
        Cast<UTextBlock>(Strength->GetContent())->GetText().ToString().EndsWith(TEXT("0 %")));
    Strength->OnClicked.Broadcast();
    TestTrue(TEXT("The haptic control steps up independently of audio"),
        FMath::IsNearlyEqual(Settings->GetHapticGain(),.25f));
    Strength->OnClicked.Broadcast();
    TestTrue(TEXT("The haptic control reaches half strength"),
        FMath::IsNearlyEqual(Settings->GetHapticGain(),.50f));
    Mono->OnClicked.Broadcast();
    TestTrue(TEXT("The mono action enables the independent mono mode"),Settings->GetHapticMono());
    TestTrue(TEXT("The mono action paints its on state"),
        Cast<UTextBlock>(Mono->GetContent())->GetText().ToString().EndsWith(TEXT("an")));
    TestTrue(TEXT("Each explicit haptic action persists immediately"),Settings->SaveCount>=7);
    TestTrue(TEXT("Impact preference changes never create a campaign"),!Session->HasActiveGame());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDynamicEnglishCoreUiTest,"Pax.Campaign.UI.DynamicEnglishLocalization",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDynamicEnglishCoreUiTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->SetLanguage(1);
    if (GEngine) {GEngine->GameUserSettings=Settings.Get();}
    ON_SCOPE_EXIT {if (GEngine) {GEngine->GameUserSettings=PreviousSettings.Get();}};
    TestEqual(TEXT("English format template applies"),FPaxLocalization::Format(TEXT("Hülle %d/%d · Schirm %d/%d"),4,5,1,2),FString(TEXT("Hull 4/5 · Shield 1/2")));
    Settings->SetLanguage(0);
    TestEqual(TEXT("German format output stays unchanged"),FPaxLocalization::Format(TEXT("Hülle %d/%d · Schirm %d/%d"),4,5,1,2),FString(TEXT("Hülle 4/5 · Schirm 1/2")));
    Settings->SetLanguage(1);
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(),UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("English core shell"),Shell.Get())) {return false;}
    Shell->BindCampaign(Session.Get());Shell->SkipStudioIntro();Shell->TakeWidget();
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(*Session->GetLastError(),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);Session->SetUserPaused(true);
    const FGeometry Geometry=FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform());
    Shell->ShowScreen(EPaxAppScreen::Research);Shell->Refresh();Shell->NativeTick(Geometry,.6f);
    const auto Collect=[&]()
    {
        TArray<FString> Texts;TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets) {if (const auto* Label=Cast<UTextBlock>(Widget)) {Texts.Add(Label->GetText().ToString());}}
        return Texts;
    };
    const auto HasContaining=[](const TArray<FString>& Texts,const TCHAR* Needle)
    {
        return Texts.ContainsByPredicate([Needle](const FString& Value){return Value.Contains(Needle);});
    };
    auto ResearchTexts=Collect();
    TestTrue(TEXT("Research cost row uses the English tier and RP template"),HasContaining(ResearchTexts,TEXT("Tier ")));
    TestTrue(TEXT("Research rate uses the English RP per minute template"),HasContaining(ResearchTexts,TEXT("RP/game min")));
    TestTrue(TEXT("Research progress uses the English progress label"),HasContaining(ResearchTexts,TEXT("Progress:")));
    UPaxShellActionButton* GoalButton=nullptr;
    TArray<UWidget*> ResearchWidgets;Shell->WidgetTree->GetAllWidgets(ResearchWidgets);
    for (UWidget* Widget:ResearchWidgets)
    {
        auto* Button=Cast<UPaxShellActionButton>(Widget);
        if (Button&&Button->Action==TEXT("ResearchGoal")&&Button->Id>0&&Button->GetIsEnabled()) {GoalButton=Button;break;}
    }
    if (TestNotNull(TEXT("Research goal action exists in the English research view"),GoalButton))
    {
        GoalButton->OnClicked.Broadcast();Shell->Refresh();Shell->NativeTick(Geometry,.6f);
        ResearchTexts=Collect();
        TestTrue(TEXT("Research goal summary uses the English template"),HasContaining(ResearchTexts,TEXT("Research goal:")));
    }
    auto* Title=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    if (TestNotNull(TEXT("English research banner title"),Title)&&TestNotNull(TEXT("English research banner meta"),Meta))
    {
        TestFalse(TEXT("Banner title contains no German research label"),Title->GetText().ToString().Contains(TEXT("Forschung")));
        TestFalse(TEXT("Banner meta contains no German goal label"),Meta->GetText().ToString().Contains(TEXT("Ziel:")));
        if (Session->GetCampaign()->FindEmpire(Session->GetPlayerEmpireId())->ResearchGoalTechId)
        {
            TestTrue(TEXT("Banner meta names the goal in English"),Meta->GetText().ToString().Contains(TEXT("Goal:")));
        }
    }
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {
        if (Ship.OwnerEmpireId==Session->GetPlayerEmpireId()&&Ship.Hull>0) {Shell->SetSelectedShipContext(Ship.Id);break;}
    }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->Refresh();Shell->NativeTick(Geometry,.6f);
    const auto GalaxyTexts=Collect();
    TestTrue(TEXT("Opening goals toggle is translated"),HasContaining(GalaxyTexts,TEXT("Opening goals ·")));
    TestTrue(TEXT("Opening research goal is translated"),HasContaining(GalaxyTexts,TEXT("Research a technology")));
    TestTrue(TEXT("Opening research summary uses the English RP unit"),HasContaining(GalaxyTexts,TEXT(" RP · ")));
    TestTrue(TEXT("Ship inspector status uses the English hull template"),HasContaining(GalaxyTexts,TEXT("Hull ")));
    TestTrue(TEXT("Ship inspector status uses the English shield template"),HasContaining(GalaxyTexts,TEXT("Shield ")));
    return true;
}
