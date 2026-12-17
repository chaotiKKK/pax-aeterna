#include "Misc/AutomationTest.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxHaptics.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"

#include "FPaxCampaign.h"
#include "FPaxResearchCatalog.h"

namespace
{
    struct FScopedTp03Settings
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        FScopedTp03Settings()
            : Previous(GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr)
            , Settings(NewObject<UPaxUiTestSettings>())
        {
            Settings->SetToDefaults();
            Settings->IsolatedFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
                / TEXT("QualityUpgrade") / (TEXT("tp03-")
                    + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
            if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
        }
        ~FScopedTp03Settings()
        {
            if (GEngine) { GEngine->GameUserSettings = Previous.Get(); }
            IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
        }
    };

    FPaxCampaignSetup Tp03Setup(const int32 Seed, const bool bExpanded, const bool bResearchPacing = false)
    {
        FPaxCampaignSetup Setup;
        Setup.Seed = Seed;
        Setup.SystemCount = 8;
        Setup.bExpandedCatalog = bExpanded;
        Setup.PhysicalWorldVersion = bExpanded ? 1 : 0;
        Setup.VisualStyle = 2;
        if (bResearchPacing) { Setup.CombatFeedbackVersion = 1; Setup.ResearchPacingVersion = 1; }
        return Setup;
    }

    bool Tp03Displayed(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (Branch->GetVisibility() == ESlateVisibility::Collapsed
                || Branch->GetVisibility() == ESlateVisibility::Hidden) { return false; }
            if (const auto* Switch = Cast<UWidgetSwitcher>(Branch->GetParent()))
            {
                if (Switch->GetActiveWidget() != Branch) { return false; }
            }
        }
        return true;
    }

    bool Tp03IsUnder(const UWidget* Child, const UWidget* Ancestor)
    {
        for (const UWidget* Branch = Child; Branch; Branch = Branch->GetParent())
        {
            if (Branch == Ancestor) { return true; }
        }
        return false;
    }

    bool Tp03ArrangedBounds(const TSharedRef<SWidget>& Root, const FGeometry& Geometry,
        const TSharedRef<SWidget>& Target, FBox2D& Out, const int32 Depth = 0)
    {
        if (Depth > 80) { return false; }
        if (Root == Target)
        {
            Out = FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),
                Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Root->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            if (Tp03ArrangedBounds(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
        }
        return false;
    }

    bool Tp03WidgetBounds(UPaxAppShellWidget* Shell, UWidget* Widget, const FVector2D& Viewport, FBox2D& Out)
    {
        if (!Shell || !Widget || !Widget->GetCachedWidget().IsValid()) { return false; }
        const TSharedRef<SWidget> Root = Shell->TakeWidget();
        Root->SlatePrepass(1.f);
        return Tp03ArrangedBounds(Root, FGeometry::MakeRoot(Viewport, FSlateLayoutTransform()),
            Widget->GetCachedWidget().ToSharedRef(), Out);
    }

    bool Tp03Inside(const FBox2D& Box, const FVector2D& Viewport)
    {
        const double Tolerance = .75;
        return Box.Min.X >= -Tolerance && Box.Min.Y >= -Tolerance
            && Box.Max.X <= Viewport.X + Tolerance && Box.Max.Y <= Viewport.Y + Tolerance
            && Box.GetSize().X > 0.0 && Box.GetSize().Y > 0.0;
    }

    UPaxShellActionButton* Tp03FindAction(UPaxAppShellWidget* Shell, const UWidget* Scope,
        const FName Action, const int32 Id = INDEX_NONE)
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (!Control || !Tp03Displayed(Control) || Control->Action != Action) { continue; }
            if (Id != INDEX_NONE && Control->Id != Id) { continue; }
            if (Scope && !Tp03IsUnder(Control, Scope)) { continue; }
            return Control;
        }
        return nullptr;
    }

    bool Tp03NonNegative(const FPaxCampaignStock& Stock)
    {
        return Stock.Energy >= 0 && Stock.Alloys >= 0 && Stock.Influence >= 0 && Stock.Research >= 0;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03ExplorationTest, "Pax.Spec.TP03.ExplorationDeterminism",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03ExplorationTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup = Tp03Setup(8217, true);
    FPaxCampaign A, B;
    if (!TestTrue(TEXT("Deterministic exploration campaign A starts"), A.NewGame(Setup).Ok())) { return false; }
    if (!TestTrue(TEXT("Deterministic exploration campaign B starts"), B.NewGame(Setup).Ok())) { return false; }
    TestTrue(TEXT("AI is disabled in both exploration fixtures"), A.SetEmpireAI(1, false).Ok() && B.SetEmpireAI(1, false).Ok());

    int32 ShipId = 0;
    for (const auto& Ship : A.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { ShipId = Ship.Id; break; }
    }
    if (!TestTrue(TEXT("The exploration fixture has an own ship"), ShipId > 0)) { return false; }

    TestFalse(TEXT("The scout destination starts hidden"), A.IsSystemDiscovered(0, 2));
    TestFalse(TEXT("The destination's neighbour starts hidden"), A.IsSystemDiscovered(0, 6));

    // A 32-system galaxy always holds a system outside the current jump range.
    FPaxCampaignSetup ReachSetup = Tp03Setup(8217, true);
    ReachSetup.SystemCount = 32;
    FPaxCampaign Reach;
    if (!TestTrue(TEXT("The reach fixture starts"), Reach.NewGame(ReachSetup).Ok())) { return false; }
    Reach.SetEmpireAI(1, false);
    int32 ReachShipId = 0;
    for (const auto& Ship : Reach.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { ReachShipId = Ship.Id; break; }
    }
    const std::vector<int32_t> Reachable = Reach.GetReachableSystemIds(0, 1);
    int32 BlockedSystem = 0;
    for (int32 Id = 2; Id <= 32; ++Id)
    {
        bool bReachable = false;
        for (const int32 Target : Reachable) { if (Target == Id) { bReachable = true; break; } }
        if (!bReachable) { BlockedSystem = Id; break; }
    }
    if (!TestTrue(TEXT("The reach fixture has a system outside the jump range"), BlockedSystem > 0)) { return false; }
    const FPaxCampaignResult OutOfRange = Reach.CanMove(0, ReachShipId, BlockedSystem);
    TestFalse(TEXT("A system outside the current jump range cannot be targeted"), OutOfRange.Ok());
    TestTrue(TEXT("The out-of-range rejection carries a visible reason"), !OutOfRange.Message.empty());
    TestFalse(TEXT("A rejected reach order reveals nothing"), Reach.IsSystemDiscovered(0, BlockedSystem));

    const FPaxCampaignResult MoveA = A.DoMove(0, ShipId, 2);
    const FPaxCampaignResult MoveB = B.DoMove(0, ShipId, 2);
    if (!TestTrue(TEXT("Both equal campaigns accept the scouting order"), MoveA.Ok() && MoveB.Ok())) { return false; }
    const uint32 TravelTicks = static_cast<uint32>(A.FindShip(ShipId)->TransitTicks);
    if (!TestTrue(TEXT("The scouting trip takes real ticks"), TravelTicks > 0)) { return false; }
    A.AdvanceTicks(TravelTicks - 1);
    B.AdvanceTicks(TravelTicks - 1);
    TestFalse(TEXT("The destination is not revealed before arrival"), A.IsSystemDiscovered(0, 2));
    TestFalse(TEXT("Neighbours are not revealed before arrival"), A.IsSystemDiscovered(0, 6));
    A.AdvanceTicks(1);
    B.AdvanceTicks(1);
    TestTrue(TEXT("The destination is revealed on the arrival tick"), A.IsSystemDiscovered(0, 2));
    TestTrue(TEXT("The direct hyperlane neighbourhood is revealed with it"), A.IsSystemDiscovered(0, 6));
    TestFalse(TEXT("A two-hop system remains hidden"), A.IsSystemDiscovered(0, 5));
    TestFalse(TEXT("The unexplored enemy home remains hidden"), A.IsSystemDiscovered(0, 8));

    A.AdvanceTicks(60);
    B.AdvanceTicks(60);
    for (int32 System = 1; System <= 8; ++System)
    {
        TestEqual(FString::Printf(TEXT("Seed determines system %d visibility"), System),
            A.IsSystemDiscovered(0, System), B.IsSystemDiscovered(0, System));
    }
    TestEqual(TEXT("Equal seeds and orders reach the same state"), A.StateHash(), B.StateHash());

    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("The explored state saves"), FPaxCampaign::Deserialize(A.Serialize(), Loaded).Ok())) { return false; }
    for (int32 System = 1; System <= 8; ++System)
    {
        TestEqual(FString::Printf(TEXT("Save and load restore visibility of system %d"), System),
            Loaded.IsSystemDiscovered(0, System), A.IsSystemDiscovered(0, System));
    }
    A.AdvanceTicks(30);
    Loaded.AdvanceTicks(30);
    TestEqual(TEXT("Reloaded visibility continues deterministically"), A.StateHash(), Loaded.StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03ColonizationTest, "Pax.Spec.TP03.ColonizationCostOnce",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03ColonizationTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    FPaxCampaignSetup Setup = Tp03Setup(42, false);
    if (!TestTrue(TEXT("Colonization fixture starts"), Game.NewGame(Setup).Ok())) { return false; }

    const FPaxCampaignResult Hidden = Game.CanColonize(0, 51, 2);
    TestFalse(TEXT("An undiscovered system cannot be colonized"), Hidden.Ok());
    TestTrue(TEXT("The hidden-system rejection names the discovery requirement"),
        FString(UTF8_TO_TCHAR(Hidden.Message.c_str())).Contains(TEXT("aufgeklaert")));

    int32 ArkId = 0, PlanetId = 0;
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId != 0 || Ship.Hull <= 0) { continue; }
        for (const auto& Planet : Game.GetState().Planets)
        {
            if (Game.CanColonize(0, Planet.Id, Ship.Id).Ok())
            {
                ArkId = Ship.Id;
                PlanetId = Planet.Id;
                break;
            }
        }
        if (ArkId > 0) { break; }
    }
    if (!TestTrue(TEXT("The fixture has a ready colony ark and a valid planet"), ArkId > 0 && PlanetId > 0)) { return false; }

    const FPaxCampaignStock StockBefore = Game.FindEmpire(0)->Stock;
    const FPaxCampaignResult Founded = Game.DoColonize(0, PlanetId, ArkId);
    if (!TestTrue(TEXT("The colony is founded"), Founded.Ok())) { return false; }
    TestEqual(TEXT("The target planet has exactly one owner"), Game.FindPlanet(PlanetId)->OwnerEmpireId, 0);
    TestEqual(TEXT("The ark is consumed by the founding"), Game.FindShip(ArkId)->Hull, 0);
    TestEqual(TEXT("Founding does not charge the stock a second time"), Game.FindEmpire(0)->Stock.Energy, StockBefore.Energy);
    TestEqual(TEXT("Founding keeps alloy stock unchanged"), Game.FindEmpire(0)->Stock.Alloys, StockBefore.Alloys);
    TestEqual(TEXT("Founding keeps credit stock unchanged"), Game.FindEmpire(0)->Stock.Influence, StockBefore.Influence);

    const uint64 AfterFounding = Game.StateHash();
    const FPaxCampaignResult Repeat = Game.DoColonize(0, PlanetId, ArkId);
    TestFalse(TEXT("Repeating the same colonization is rejected"), Repeat.Ok());
    TestTrue(TEXT("The repeated order carries a text reason"), !Repeat.Message.empty());
    TestEqual(TEXT("A rejected repeat leaves the state unchanged"), Game.StateHash(), AfterFounding);
    int32 OwnedColonies = 0;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.OwnerEmpireId == 0 && Planet.Id == PlanetId) { ++OwnedColonies; }
    }
    TestEqual(TEXT("The colony exists exactly once"), OwnedColonies, 1);

    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("The colonized state saves"), FPaxCampaign::Deserialize(Game.Serialize(), Loaded).Ok())) { return false; }
    TestEqual(TEXT("Save and load keep planet, buildings and timer state bit-identical"), Loaded.StateHash(), Game.StateHash());
    TestEqual(TEXT("Reloaded planet keeps its owner"), Loaded.FindPlanet(PlanetId)->OwnerEmpireId, 0);
    TestEqual(TEXT("Reloaded ark stays consumed"), Loaded.FindShip(ArkId)->Hull, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03EconomyTest, "Pax.Spec.TP03.Economy1000Ticks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03EconomyTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup = Tp03Setup(20261217, true);
    FPaxCampaign A, B;
    if (!TestTrue(TEXT("Economy fixture A starts"), A.NewGame(Setup).Ok())) { return false; }
    if (!TestTrue(TEXT("Economy fixture B starts"), B.NewGame(Setup).Ok())) { return false; }
    if (!TestTrue(TEXT("Both economy fixtures disable the AI"), A.SetEmpireAI(1, false).Ok() && B.SetEmpireAI(1, false).Ok())) { return false; }

    A.AdvanceTicks(500);
    B.AdvanceTicks(500);
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Economy save at tick 500 loads"), FPaxCampaign::Deserialize(A.Serialize(), Loaded).Ok())) { return false; }
    TestEqual(TEXT("Tick 500 save is bit-identical"), Loaded.StateHash(), A.StateHash());
    for (const auto& Empire : A.GetState().Empires)
    {
        TestEqual(FString::Printf(TEXT("Empire %d tick 500 stock survives save/load"), Empire.Id),
            Loaded.FindEmpire(Empire.Id)->Stock.Energy, Empire.Stock.Energy);
    }

    A.AdvanceTicks(500);
    for (int32 Tick = 0; Tick < 500; ++Tick)
    {
        B.AdvanceTicks(1);
        if ((Tick + 1) % 100 == 0)
        {
            for (const auto& Empire : B.GetState().Empires)
            {
                TestTrue(FString::Printf(TEXT("Empire %d stock stays non-negative at tick %d"), Empire.Id, 500 + Tick + 1),
                    Tp03NonNegative(Empire.Stock));
            }
        }
    }
    Loaded.AdvanceTicks(500);

    for (const auto& Empire : A.GetState().Empires)
    {
        TestTrue(FString::Printf(TEXT("Empire %d stock stays non-negative at tick 1000"), Empire.Id),
            Tp03NonNegative(Empire.Stock));
        TestEqual(FString::Printf(TEXT("Empire %d final energy matches the single-tick run"), Empire.Id),
            A.FindEmpire(Empire.Id)->Stock.Energy, B.FindEmpire(Empire.Id)->Stock.Energy);
        TestEqual(FString::Printf(TEXT("Empire %d final alloys match the single-tick run"), Empire.Id),
            A.FindEmpire(Empire.Id)->Stock.Alloys, B.FindEmpire(Empire.Id)->Stock.Alloys);
        TestEqual(FString::Printf(TEXT("Empire %d final credits match the single-tick run"), Empire.Id),
            A.FindEmpire(Empire.Id)->Stock.Influence, B.FindEmpire(Empire.Id)->Stock.Influence);
        TestEqual(FString::Printf(TEXT("Empire %d final research matches the single-tick run"), Empire.Id),
            A.FindEmpire(Empire.Id)->Stock.Research, B.FindEmpire(Empire.Id)->Stock.Research);
    }
    TestEqual(TEXT("1000 ticks with seed 20261217 reach the same state"), A.StateHash(), B.StateHash());
    TestEqual(TEXT("Continuing from a tick 500 save reaches the same state"), A.StateHash(), Loaded.StateHash());
    TestTrue(TEXT("The economy end state validates"), A.ValidateState().Ok());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03ResearchTest, "Pax.Spec.TP03.ResearchExactTick",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03ResearchTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    FPaxCampaignSetup Setup = Tp03Setup(20261217, true, true);
    if (!TestTrue(TEXT("Research fixture starts"), Game.NewGame(Setup).Ok())) { return false; }
    if (!TestTrue(TEXT("AI is disabled for the exact research tick"), Game.SetEmpireAI(1, false).Ok())) { return false; }

    const auto* LockedTech = FPaxResearchCatalog::TechByKey("waf_laser_4");
    const auto* Project = FPaxResearchCatalog::TechByKey("ind_bergbau_1");
    if (!TestTrue(TEXT("The research fixture technologies exist"), LockedTech && Project)) { return false; }
    const FPaxCampaignResult Locked = Game.CanResearch(0, LockedTech->Id);
    TestFalse(TEXT("A locked technology cannot be started"), Locked.Ok());
    TestTrue(TEXT("The locked technology names its missing prerequisite"), !Locked.Message.empty());

    const FPaxCampaignResult Started = Game.DoResearch(0, Project->Id);
    if (!TestTrue(TEXT("The opening project starts"), Started.Ok())) { return false; }
    const int64 Estimate = Game.EstimateResearchTicks(0, Project->Id);
    if (!TestTrue(TEXT("The research estimate is positive"), Estimate > 0)) { return false; }
    Game.AdvanceTicks(static_cast<uint32>(Estimate - 1));
    TestFalse(TEXT("The technology is not complete one tick early"), Game.HasTech(0, Project->Id));
    TestEqual(TEXT("The visible ETA counts down to one tick"), Game.GetResearchEtaTicks(0), int64(1));

    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("The in-progress research saves"), FPaxCampaign::Deserialize(Game.Serialize(), Loaded).Ok())) { return false; }
    TestEqual(TEXT("Reloaded research keeps the same active technology"), Loaded.FindEmpire(0)->ResearchTechId, Project->Id);
    TestEqual(TEXT("Reloaded research keeps the same work"), Loaded.GetResearchWork(0, Project->Id), Game.GetResearchWork(0, Project->Id));
    TestEqual(TEXT("Reloaded research state is bit-identical"), Loaded.StateHash(), Game.StateHash());

    Game.AdvanceTicks(1);
    Loaded.AdvanceTicks(1);
    TestTrue(TEXT("The technology finishes at the exact estimated tick"), Game.HasTech(0, Project->Id));
    TestTrue(TEXT("Reloaded research also finishes at the next tick"), Loaded.HasTech(0, Project->Id));
    bool bInCompletedList = false;
    for (int32 Id : Game.FindEmpire(0)->CompletedTechIds) { if (Id == Project->Id) { bInCompletedList = true; break; } }
    TestTrue(TEXT("The completed technology is visible in the empire state"), bInCompletedList);
    bool bCompletionEvent = false;
    for (const auto& Event : Game.GetState().Events)
    {
        if (Event.Kind == EPaxCampaignEventKind::ResearchCompleted && Event.EmpireId == 0
            && Event.EntityId == Project->Id && Event.Tick == Game.GetState().Tick)
        {
            bCompletionEvent = true;
            break;
        }
    }
    TestTrue(TEXT("The exact completion tick emits the research completion event"), bCompletionEvent);
    TestEqual(TEXT("Loaded research ends in the same state"), Loaded.StateHash(), Game.StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03LayoutTest, "Pax.Spec.TP03.LayoutReachability",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03LayoutTest::RunTest(const FString&)
{
    FScopedTp03Settings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Layout fixture shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    if (!TestTrue(TEXT("Layout fixture campaign starts"), Session->NewCampaign(Tp03Setup(42, true)))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);

    const FIntPoint Sizes[] = {FIntPoint(1280, 720), FIntPoint(1920, 1080), FIntPoint(2400, 1080)};
    for (const FIntPoint Size : Sizes)
    {
        const FVector2D Viewport(static_cast<float>(Size.X), static_cast<float>(Size.Y));
        const FGeometry Geometry = FGeometry::MakeRoot(Viewport, FSlateLayoutTransform());
        const TSharedRef<SWidget> Root = Shell->TakeWidget();
        Root->SlatePrepass(1.f);
        Shell->NativeTick(Geometry, .016f);
        Root->SlatePrepass(1.f);

        UWidget* HeaderFrame = Shell->WidgetTree->FindWidget(TEXT("ShellHeader"));
        UWidget* Navigation = Shell->WidgetTree->FindWidget(TEXT("DomainNavigation"));
        if (!TestNotNull(TEXT("The shell header is present"), HeaderFrame)
            || !TestNotNull(TEXT("The domain navigation is present"), Navigation)) { continue; }

        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        int32 HeaderActions = 0, NavigationActions = 0;
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (!Control || !Tp03Displayed(Control)) { continue; }
            const bool bHeader = Tp03IsUnder(Control, HeaderFrame);
            const bool bNavigation = Tp03IsUnder(Control, Navigation);
            if (!bHeader && !bNavigation) { continue; }
            FBox2D Bounds;
            const bool bMeasured = Tp03WidgetBounds(Shell.Get(), Control, Viewport, Bounds);
            TestTrue(FString::Printf(TEXT("%dx%d action %s has arranged bounds"), Size.X, Size.Y, *Control->Action.ToString()), bMeasured);
            if (bMeasured)
            {
                TestTrue(FString::Printf(TEXT("%dx%d action %s stays inside the viewport"), Size.X, Size.Y, *Control->Action.ToString()),
                    Tp03Inside(Bounds, Viewport));
            }
            if (bHeader) { ++HeaderActions; }
            if (bNavigation) { ++NavigationActions; }
        }
        TestTrue(FString::Printf(TEXT("%dx%d exposes the primary header actions"), Size.X, Size.Y), HeaderActions >= 4);
        TestTrue(FString::Printf(TEXT("%dx%d exposes the workspace rail actions"), Size.X, Size.Y), NavigationActions >= 8);

        for (const TCHAR* Action : {TEXT("Pause"), TEXT("Speed"), TEXT("OrbitScale"), TEXT("Inspector")})
        {
            UPaxShellActionButton* Control = Tp03FindAction(Shell.Get(), HeaderFrame, FName(Action));
            FBox2D Bounds;
            const bool bReachable = Control && Tp03WidgetBounds(Shell.Get(), Control, Viewport, Bounds) && Tp03Inside(Bounds, Viewport);
            TestTrue(FString::Printf(TEXT("%dx%d keeps header action %s reachable"), Size.X, Size.Y, Action), bReachable);
        }
        for (const EPaxAppScreen Screen : {EPaxAppScreen::Galaxy, EPaxAppScreen::Research, EPaxAppScreen::Shipyard,
            EPaxAppScreen::Fleet, EPaxAppScreen::Battle, EPaxAppScreen::Empire})
        {
            UPaxShellActionButton* Control = Tp03FindAction(Shell.Get(), Navigation, TEXT("Route"), static_cast<int32>(Screen));
            FBox2D Bounds;
            const bool bReachable = Control && Tp03WidgetBounds(Shell.Get(), Control, Viewport, Bounds) && Tp03Inside(Bounds, Viewport);
            TestTrue(FString::Printf(TEXT("%dx%d keeps navigation to screen %d reachable"), Size.X, Size.Y, static_cast<int32>(Screen)), bReachable);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03ResourceFlyoutTest, "Pax.Spec.TP03.ResourceFlyout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03ResourceFlyoutTest::RunTest(const FString&)
{
    FScopedTp03Settings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Flyout fixture shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    if (!TestTrue(TEXT("Flyout fixture campaign starts"), Session->NewCampaign(Tp03Setup(42, false)))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);

    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1920.f, 1080.f), FSlateLayoutTransform());
    Shell->NativeTick(Geometry, .016f);
    auto& State = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    State.Empires[0].Stock.Energy += 100;
    State.Empires[0].Stock.Alloys -= 50;
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    TestTrue(TEXT("A real stock change shows the resource flyout"), Shell->IsResourceFlyoutVisibleForTesting());
    TestTrue(TEXT("The flyout text is the signed actual delta"), Shell->GetResourceFlyoutTextForTesting() == TEXT("+100"));
    TestTrue(TEXT("The flyout lasts 1.2 seconds by contract"),
        FMath::IsNearlyEqual(UPaxAppShellWidget::ResourceFlyoutSeconds, 1.2f, .0001f));

    Shell->NativeTick(Geometry, 1.19f);
    TestTrue(TEXT("The flyout is still visible just before 1.2 seconds"), Shell->IsResourceFlyoutVisibleForTesting());
    Shell->NativeTick(Geometry, .02f);
    TestFalse(TEXT("The flyout disappears after 1.2 seconds"), Shell->IsResourceFlyoutVisibleForTesting());

    State.Empires[0].Stock.Alloys -= 50;
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    TestTrue(TEXT("A negative booking shows the flyout again"), Shell->IsResourceFlyoutVisibleForTesting());
    TestTrue(TEXT("A negative change uses a minus sign"), Shell->GetResourceFlyoutTextForTesting() == TEXT("-50"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03OrderTextTest, "Pax.Spec.TP03.OrderRejectionText",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03OrderTextTest::RunTest(const FString&)
{
    FScopedTp03Settings Environment;
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Order rejection fixture starts"), Game.NewGame(Tp03Setup(42, false)).Ok())) { return false; }
    int32 ShipId = 0;
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { ShipId = Ship.Id; break; }
    }
    const FPaxCampaignResult Rejected = Game.CanMove(0, ShipId, Game.FindShip(ShipId)->SystemId);
    TestFalse(TEXT("An invalid move target is rejected"), Rejected.Ok());
    TestTrue(TEXT("An invalid move carries a player-facing text reason"), !Rejected.Message.empty());

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Order feedback shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    if (!TestTrue(TEXT("Order feedback campaign starts"), Session->NewCampaign(Tp03Setup(42, false)))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const FString Reason = UTF8_TO_TCHAR(Rejected.Message.c_str());
    Shell->SetOrderFeedback(Reason);
    auto* Feedback = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignOrderFeedback")));
    if (!TestNotNull(TEXT("The visible order feedback label exists"), Feedback)) { return false; }
    TestEqual(TEXT("The rejected order text reaches the visible feedback line"), Feedback->GetText().ToString(), Reason);
    TestTrue(TEXT("The rejection text is not empty"), !Feedback->GetText().ToString().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03HapticTest, "Pax.Spec.TP03.AndroidHaptics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03HapticTest::RunTest(const FString&)
{
    using PaxHaptics::EKind;
    const PaxHaptics::FProfile Selection = PaxHaptics::Profile(EKind::Selection);
    const PaxHaptics::FProfile Order = PaxHaptics::Profile(EKind::Order);
    TestTrue(TEXT("Selection haptic lasts 20 ms"), FMath::IsNearlyEqual(Selection.Duration, .020f, .0001f));
    TestTrue(TEXT("Order haptic lasts 20 ms"), FMath::IsNearlyEqual(Order.Duration, .020f, .0001f));
    TestTrue(TEXT("Both Android accents have a real intensity and frequency"),
        Selection.Intensity > 0.f && Order.Intensity > 0.f
        && Selection.Frequency > 0.f && Order.Frequency > 0.f);
    TestTrue(TEXT("Android with active switch and gain allows the pulse"),
        PaxHaptics::SelectionOrderEnabled(true, true, 1.f));
    TestFalse(TEXT("Non-Android suppresses the pulse"), PaxHaptics::SelectionOrderEnabled(false, true, 1.f));
    TestFalse(TEXT("An off switch suppresses the pulse"), PaxHaptics::SelectionOrderEnabled(true, false, 1.f));
    TestFalse(TEXT("Zero gain suppresses the pulse"), PaxHaptics::SelectionOrderEnabled(true, true, 0.f));

    FScopedTp03Settings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Haptic shell exists"), Shell.Get())) { return false; }
    TArray<EKind> Received;
    Shell->SetHapticSinkForTesting([&Received](EKind Kind, float) { Received.Add(Kind); });
    Shell->SetCueClockForTesting(100.);
    Environment.Settings->SetCombatImpactEnabled(true);
    Environment.Settings->SetReducedMenuMotion(false);
    Environment.Settings->SetHapticGain(1.f);

    Shell->SetAndroidHapticPlatformForTesting(true);
    Shell->ResetHapticsForTesting();
    Received.Reset();
    Shell->PlayAndroidSelectionOrderHaptic(EKind::Selection);
    TestEqual(TEXT("Android selection emits exactly one pulse"), Received.Num(), 1);
    if (Received.Num() == 1) { TestTrue(TEXT("Android selection uses the selection profile"), Received[0] == EKind::Selection); }

    Shell->ResetHapticsForTesting();
    Received.Reset();
    Shell->SetCueClockForTesting(101.);
    Shell->PlayAndroidSelectionOrderHaptic(EKind::Order);
    TestEqual(TEXT("Android order emits exactly one pulse"), Received.Num(), 1);
    if (Received.Num() == 1) { TestTrue(TEXT("Android order uses the order profile"), Received[0] == EKind::Order); }

    Shell->SetAndroidHapticPlatformForTesting(false);
    Shell->ResetHapticsForTesting();
    Received.Reset();
    Shell->PlayAndroidSelectionOrderHaptic(EKind::Order);
    TestEqual(TEXT("Non-Android never receives the selection/order pulse"), Received.Num(), 0);

    Shell->SetAndroidHapticPlatformForTesting(true);
    Environment.Settings->SetCombatImpactEnabled(false);
    Shell->ResetHapticsForTesting();
    Received.Reset();
    Shell->PlayAndroidSelectionOrderHaptic(EKind::Order);
    TestEqual(TEXT("The comfort switch disables the Android pulse"), Received.Num(), 0);

    Environment.Settings->SetCombatImpactEnabled(true);
    Environment.Settings->SetHapticGain(0.f);
    Shell->ResetHapticsForTesting();
    Received.Reset();
    Shell->PlayAndroidSelectionOrderHaptic(EKind::Selection);
    TestEqual(TEXT("Zero haptic gain disables the Android pulse"), Received.Num(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03AudioLatencyTest, "Pax.Spec.TP03.AudioCueLatency",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp03AudioLatencyTest::RunTest(const FString&)
{
    FScopedTp03Settings Environment;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxGameAudioSubsystem> Audio(NewObject<UPaxGameAudioSubsystem>(Instance.Get()));
    TArray<FPaxAudioEmission> Emissions;
    Audio->SetCueSinkForTesting([&Emissions](const FPaxAudioEmission& Cue) { Emissions.Add(Cue); });
    ON_SCOPE_EXIT { Audio->SetCueSinkForTesting({}); };

    TArray<double> Latencies;
    for (int32 Index = 0; Index < 100; ++Index)
    {
        Audio->StopAll();
        Emissions.Reset();
        const double EventTime = 10. + Index;
        Audio->SetTimeForTesting(EventTime);
        const double Start = FPlatformTime::Seconds();
        switch (Index % 3)
        {
        case 0: Audio->NotifySelection(); break;
        case 1: Audio->NotifyOrderResult(true); break;
        default: Audio->NotifyOrderResult(false); break;
        }
        const double End = FPlatformTime::Seconds();
        if (!TestEqual(FString::Printf(TEXT("UI/SFX event %d emits exactly one cue"), Index), Emissions.Num(), 1)) { return false; }
        TestTrue(TEXT("The emitted cue starts at the event time without scheduling delay"),
            FMath::IsNearlyEqual(Emissions[0].TimeSeconds, EventTime, 1.e-6));
        Latencies.Add((End - Start) * 1000.0);
    }
    Latencies.Sort();
    const double P95 = Latencies[FMath::Clamp(FMath::CeilToInt(Latencies.Num() * .95) - 1, 0, Latencies.Num() - 1)];
    const double Max = Latencies.Last();
    AddInfo(FString::Printf(TEXT("Audio cue start latency (100 synchronous UI/SFX events): p95 %.3f ms, max %.3f ms; target <= 50 ms"),
        P95, Max));
    TestTrue(FString::Printf(TEXT("Audio cue start p95 stays within 50 ms (measured %.3f ms)"), P95), P95 <= 50.0);
    TestTrue(FString::Printf(TEXT("Audio cue start max stays within 50 ms (measured %.3f ms)"), Max), Max <= 50.0);
    return true;
}
