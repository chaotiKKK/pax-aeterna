#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "PaxQuickJump.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"
#include "Widgets/SWidget.h"
#include "Layout/Geometry.h"

namespace
{
    UPaxShellActionButton* FindQuickJumpButton(UPaxAppShellWidget* Shell, FName Action, int32 Id = 0, int32 Aux = -1)
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == Action && Button->Id == Id && (Aux < 0 || Button->Aux == Aux)) { return Button; }
        }
        return nullptr;
    }

    const FPaxCampaignPlanet* FindOwnPlanet(const FPaxCampaign& Domain, int32 EmpireId)
    {
        for (const auto& Planet : Domain.GetState().Planets)
        {
            if (Planet.OwnerEmpireId == EmpireId && !Planet.bDestroyed) { return &Planet; }
        }
        return nullptr;
    }

    const FPaxCampaignShip* FindOwnShip(const FPaxCampaign& Domain, int32 EmpireId)
    {
        for (const auto& Ship : Domain.GetState().Ships)
        {
            if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0) { return &Ship; }
        }
        return nullptr;
    }

    FString QuickSystemName(const FPaxCampaign& Domain, int32 SystemId)
    {
        const auto* System = Domain.FindSystem(SystemId);
        return System ? UTF8_TO_TCHAR(System->Name.c_str()) : FString();
    }

    bool QuickDisplayed(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (!Branch->IsVisible()) { return false; }
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQuickJumpSearchTest, "Pax.Campaign.UI.QuickJumpSearch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxQuickJumpSearchTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Quick jump fixture starts"), Session->NewCampaign(Setup))) { return false; }
    const FPaxCampaign* Domain = Session->GetCampaign();

    TestEqual(TEXT("Normalization folds case, umlauts and extra spaces"),
        PaxQuickJump::Normalize(TEXT("  Trägheit   Dämpfer  ")), FString(TEXT("tragheit dampfer")));

    const auto Empty = PaxQuickJump::Build(*Domain, 0, FString(), 6);
    if (!TestEqual(TEXT("Empty query fills the visible list"), Empty.Num(), 6)) { return false; }
    TestEqual(TEXT("First suggestion opens the galaxy map"), static_cast<int32>(Empty[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Screen));
    TestEqual(TEXT("First suggestion is the galaxy workspace"), Empty[0].EntityId, static_cast<int32>(EPaxAppScreen::Galaxy));
    TestEqual(TEXT("Second suggestion is research"), Empty[1].EntityId, static_cast<int32>(EPaxAppScreen::Research));
    TestEqual(TEXT("Third suggestion is the shipyard"), Empty[2].EntityId, static_cast<int32>(EPaxAppScreen::Shipyard));
    TestEqual(TEXT("Fourth suggestion is the fleet"), Empty[3].EntityId, static_cast<int32>(EPaxAppScreen::Fleet));
    TestEqual(TEXT("Fifth suggestion is the empire"), Empty[4].EntityId, static_cast<int32>(EPaxAppScreen::Empire));
    TestEqual(TEXT("Own colony follows the primary workspaces"), static_cast<int32>(Empty[5].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Planet));
    const auto EmptyAgain = PaxQuickJump::Build(*Domain, 0, FString(), 6);
    bool bDeterministic = EmptyAgain.Num() == Empty.Num();
    for (int32 Index = 0; bDeterministic && Index < Empty.Num(); ++Index)
    {
        bDeterministic = EmptyAgain[Index].Kind == Empty[Index].Kind && EmptyAgain[Index].EntityId == Empty[Index].EntityId
            && EmptyAgain[Index].Title == Empty[Index].Title;
    }
    TestTrue(TEXT("Suggestions are deterministic"), bDeterministic);

    const auto* UmlautTech = FPaxResearchCatalog::TechByKey("energie_reaktor_4");
    if (!TestNotNull(TEXT("Umlaut research project exists"), UmlautTech)) { return false; }
    const auto FoldedHits = PaxQuickJump::Build(*Domain, 0, TEXT("tragheitsfusion"), 8);
    if (!TestTrue(TEXT("Umlaut-free query finds the project"), FoldedHits.Num() > 0)) { return false; }
    TestEqual(TEXT("Umlaut-free query finds a research entry"), static_cast<int32>(FoldedHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Research));
    TestEqual(TEXT("Umlaut-free query finds the exact project"), FoldedHits[0].EntityId, UmlautTech->Id);
    TestTrue(TEXT("Research detail names the line and state"), !FoldedHits[0].Detail.IsEmpty());

    const auto* LockedTech = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Locked research project exists"), LockedTech)) { return false; }
    const auto LockedHits = PaxQuickJump::Build(*Domain, 0, UTF8_TO_TCHAR(LockedTech->Name.c_str()), 8);
    if (!TestTrue(TEXT("Locked project is searchable"), LockedHits.Num() > 0)) { return false; }
    TestEqual(TEXT("Locked project still opens as a research entry"), LockedHits[0].EntityId, LockedTech->Id);

    const auto ScreenHits = PaxQuickJump::Build(*Domain, 0, TEXT("forschung"), 8);
    if (!TestTrue(TEXT("Screen keyword finds a workspace"), ScreenHits.Num() > 0)) { return false; }
    TestEqual(TEXT("Exact workspace title ranks first"), static_cast<int32>(ScreenHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Screen));
    TestEqual(TEXT("Research workspace wins the Forschung query"), ScreenHits[0].EntityId, static_cast<int32>(EPaxAppScreen::Research));
    TestEqual(TEXT("Unknown query returns no entries"), PaxQuickJump::Build(*Domain, 0, TEXT("zzqqxx"), 8).Num(), 0);
    const auto Limited = PaxQuickJump::Build(*Domain, 0, TEXT("a"), 3);
    TestTrue(TEXT("Result limit is respected"), Limited.Num() <= 3 && Limited.Num() > 0);

    const auto* Planet = FindOwnPlanet(*Domain, 0);
    if (!TestNotNull(TEXT("Own colony exists"), Planet)) { return false; }
    const FString SystemName = QuickSystemName(*Domain, Planet->SystemId);
    const FString PlanetTitle = FString::Printf(TEXT("%s %d"), *SystemName, Planet->OrbitIndex + 1);
    const auto PlanetHits = PaxQuickJump::Build(*Domain, 0, PlanetTitle, 8);
    if (!TestTrue(TEXT("Colony title is searchable"), PlanetHits.Num() > 0)) { return false; }
    TestEqual(TEXT("Colony query finds a colony"), static_cast<int32>(PlanetHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Planet));
    TestEqual(TEXT("Colony query finds the exact colony"), PlanetHits[0].EntityId, Planet->Id);

    const auto* Ship = FindOwnShip(*Domain, 0);
    if (!TestNotNull(TEXT("Own ship exists"), Ship)) { return false; }
    const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
    const FString ShipTitle = FString::Printf(TEXT("%s #%d"), Design ? UTF8_TO_TCHAR(Design->Name.c_str()) : TEXT("Schiff"), Ship->Id);
    const auto ShipHits = PaxQuickJump::Build(*Domain, 0, ShipTitle, 8);
    if (!TestTrue(TEXT("Ship title is searchable"), ShipHits.Num() > 0)) { return false; }
    TestEqual(TEXT("Ship query finds a ship"), static_cast<int32>(ShipHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Ship));
    TestEqual(TEXT("Ship query finds the exact ship"), ShipHits[0].EntityId, Ship->Id);

    const auto SystemHits = PaxQuickJump::Build(*Domain, 0, SystemName, 8);
    if (!TestTrue(TEXT("Known system is searchable"), SystemHits.Num() > 0)) { return false; }
    TestEqual(TEXT("System query finds a system entry"), static_cast<int32>(SystemHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::System));
    TestEqual(TEXT("Exact system name ranks first"), SystemHits[0].EntityId, Planet->SystemId);

    const auto* Foundation = FPaxResearchCatalog::TechByKey("ind_bergbau_1");
    if (!TestNotNull(TEXT("Foundation project exists"), Foundation)) { return false; }
    const FPaxResearchTechDefinition* OtherAvailable = nullptr;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (Candidate.Id != Foundation->Id && !Domain->HasTech(0, Candidate.Id)
            && Domain->CanResearch(0, Candidate.Id).Ok()) { OtherAvailable = &Candidate; break; }
    }
    if (!TestNotNull(TEXT("Independent available project exists"), OtherAvailable)) { return false; }
    FPaxCampaignCommand StartCommand;
    StartCommand.Kind = EPaxCampaignCommandKind::Research;
    StartCommand.EmpireId = 0;
    StartCommand.DefinitionId = Foundation->Id;
    if (!TestTrue(TEXT("Research starts on the foundation project"), Session->ApplyAuthorityCommand(StartCommand, 0).Ok())) { return false; }
    const auto RunningHits = PaxQuickJump::Build(*Domain, 0, UTF8_TO_TCHAR(Foundation->Name.c_str()), 8);
    if (TestTrue(TEXT("Running project is searchable"), RunningHits.Num() > 0))
    {
        TestTrue(TEXT("Running project is labelled as running"), RunningHits[0].Detail.Contains(TEXT("läuft")));
    }
    const auto WaitingHits = PaxQuickJump::Build(*Domain, 0, UTF8_TO_TCHAR(OtherAvailable->Name.c_str()), 8);
    if (TestTrue(TEXT("Other reachable project is searchable while research runs"), WaitingHits.Num() > 0))
    {
        TestEqual(TEXT("Other reachable project is still a research entry"), WaitingHits[0].EntityId, OtherAvailable->Id);
        TestTrue(TEXT("Other reachable project stays available while another project runs"),
            WaitingHits[0].Detail.Contains(TEXT("verfügbar")) && !WaitingHits[0].Detail.Contains(TEXT("gesperrt")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQuickJumpFlowTest, "Pax.Campaign.UI.QuickJumpFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxQuickJumpFlowTest::RunTest(const FString& Parameters)
{
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); };
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Quick jump flow fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Quick jump flow shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280., 720.), FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    auto Tick = [&]() { Shell->NativeTick(Geometry, .016f); SlateRoot->SlatePrepass(1.f); };
    Tick();

    auto* Open = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpOpen")));
    if (!TestNotNull(TEXT("Footer exposes the quick access button"), Open)
        || !TestTrue(TEXT("Quick access button is enabled"), Open->GetIsEnabled())) { return false; }
    TestEqual(TEXT("Quick access button uses the shared shell action"), Open->Action, FName(TEXT("QuickJump")));
    Shell->ShowScreen(EPaxAppScreen::Title); Tick();
    TestFalse(TEXT("Quick access button is hidden on front-end screens"), QuickDisplayed(Open));
    Open->OnClicked.Broadcast(); Tick();
    TestFalse(TEXT("Hidden quick access cannot open over front-end screens"), Shell->IsGamepadModalOpen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    TestTrue(TEXT("Quick access button returns on campaign workspaces"), QuickDisplayed(Open));
    Open->OnClicked.Broadcast(); Tick();
    TestTrue(TEXT("Quick access opens the modal layer"), Shell->IsGamepadModalOpen());
    auto* Search = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpSearch")));
    if (!TestNotNull(TEXT("Quick access builds a search field"), Search)) { return false; }
    auto SearchFor = [&](const FString& Query)
    {
        const FText Text = FText::FromString(Query);
        Search->SetText(Text); Search->OnTextChanged.Broadcast(Text); Tick();
    };
    auto FindResults = [&]() { return Cast<UVerticalBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpResults"))); };
    auto FindResult = [&](int32 Index) { return Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(*FString::Printf(TEXT("QuickJumpResult%d"), Index))); };
    auto* Results = FindResults();
    if (!TestNotNull(TEXT("Quick access builds a result list"), Results)) { return false; }
    TestEqual(TEXT("Empty query shows primary workspaces and colonies"), Results->GetChildrenCount(), 6);
    auto* FirstResult = FindResult(0);
    if (!TestNotNull(TEXT("First quick access row is an action"), FirstResult)) { return false; }
    TestEqual(TEXT("Quick access rows share one action"), FirstResult->Action, FName(TEXT("QuickJumpGo")));
    TestEqual(TEXT("First row routes to the galaxy map"), FirstResult->Id, static_cast<int32>(EPaxAppScreen::Galaxy));

    SearchFor(TEXT("zzqqxx"));
    TestNull(TEXT("No match removes all result buttons"), Shell->WidgetTree->FindWidget(TEXT("QuickJumpResult0")));
    auto* Empty = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpEmpty")));
    if (!TestNotNull(TEXT("No match shows an empty state"), Empty)) { return false; }
    TestEqual(TEXT("Empty state explains that nothing matched"), Empty->GetText().ToString(), FString(TEXT("Keine Treffer.")));
    Search->OnTextCommitted.Broadcast(Search->GetText(), ETextCommit::OnEnter); Tick();
    TestTrue(TEXT("Enter on an empty list keeps the modal open"), Shell->IsGamepadModalOpen());
    TestEqual(TEXT("Enter on an empty list does not navigate"), Shell->GetScreen(), EPaxAppScreen::Galaxy);

    const auto* Locked = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Research target exists"), Locked)) { return false; }
    SearchFor(UTF8_TO_TCHAR(Locked->Name.c_str()));
    auto* ResearchRow = FindResult(0);
    if (!TestNotNull(TEXT("Search finds the research project row"), ResearchRow)) { return false; }
    TestEqual(TEXT("Research row carries the project id"), ResearchRow->Id, Locked->Id);
    TestEqual(TEXT("Research row carries the research kind"), ResearchRow->Aux, static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Research));
    Search->OnTextCommitted.Broadcast(Search->GetText(), ETextCommit::OnEnter); Tick();
    TestFalse(TEXT("Enter closes the quick access modal"), Shell->IsGamepadModalOpen());
    TestEqual(TEXT("Enter opens the research workspace"), Shell->GetScreen(), EPaxAppScreen::Research);
    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    TestTrue(TEXT("Enter hands the target to the interactive research tree"), Graph != nullptr);

    const auto* Planet = FindOwnPlanet(*Domain, 0);
    const auto* Ship = FindOwnShip(*Domain, 0);
    if (!TestNotNull(TEXT("Colony target exists"), Planet) || !TestNotNull(TEXT("Ship target exists"), Ship)) { return false; }
    const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
    const FString SystemName = QuickSystemName(*Domain, Planet->SystemId);

    auto OpenAgain = [&]() -> bool
    {
        Open->OnClicked.Broadcast(); Tick();
        Search = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpSearch")));
        return Shell->IsGamepadModalOpen() && Search != nullptr;
    };
    auto ClickFirstResult = [&]() -> bool
    {
        auto* Row = FindResult(0);
        if (!Row) { return false; }
        Row->OnClicked.Broadcast(); Tick();
        return true;
    };

    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    if (!TestTrue(TEXT("Quick access reopens for a colony jump"), OpenAgain())) { return false; }
    SearchFor(FString::Printf(TEXT("%s %d"), *SystemName, Planet->OrbitIndex + 1));
    if (!TestTrue(TEXT("Colony row is clickable"), ClickFirstResult())) { return false; }
    TestFalse(TEXT("Colony click closes the modal"), Shell->IsGamepadModalOpen());
    TestEqual(TEXT("Colony click opens the planet workspace"), Shell->GetScreen(), EPaxAppScreen::Planet);
    TestEqual(TEXT("Colony click selects the exact planet"), Shell->GetSelectedPlanetId(), Planet->Id);

    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    if (!TestTrue(TEXT("Quick access reopens for a ship jump"), OpenAgain())) { return false; }
    SearchFor(FString::Printf(TEXT("%s #%d"), Design ? UTF8_TO_TCHAR(Design->Name.c_str()) : TEXT("Schiff"), Ship->Id));
    if (!TestTrue(TEXT("Ship row is clickable"), ClickFirstResult())) { return false; }
    TestEqual(TEXT("Ship click stays on the galaxy workspace"), Shell->GetScreen(), EPaxAppScreen::Galaxy);
    TestEqual(TEXT("Ship click selects the exact ship"), Shell->GetSelectedShipId(), Ship->Id);

    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    if (!TestTrue(TEXT("Quick access reopens for a system jump"), OpenAgain())) { return false; }
    SearchFor(SystemName);
    if (!TestTrue(TEXT("System row is clickable"), ClickFirstResult())) { return false; }
    TestEqual(TEXT("System click keeps the galaxy workspace"), Shell->GetScreen(), EPaxAppScreen::Galaxy);
    TestEqual(TEXT("System click selects the exact system"), Shell->GetSelectedSystemId(), Planet->SystemId);

    Shell->ShowScreen(EPaxAppScreen::Galaxy); Tick();
    if (!TestTrue(TEXT("Quick access reopens for a workspace jump"), OpenAgain())) { return false; }
    SearchFor(TEXT("forschung"));
    auto* WorkspaceRow = FindResult(0);
    if (!TestNotNull(TEXT("Workspace row exists"), WorkspaceRow)) { return false; }
    TestEqual(TEXT("Workspace query points to research"), WorkspaceRow->Id, static_cast<int32>(EPaxAppScreen::Research));
    WorkspaceRow->OnClicked.Broadcast(); Tick();
    TestEqual(TEXT("Workspace click opens research"), Shell->GetScreen(), EPaxAppScreen::Research);
    TestFalse(TEXT("Workspace click closes the modal"), Shell->IsGamepadModalOpen());

    if (!TestTrue(TEXT("Quick access reopens for the close button"), OpenAgain())) { return false; }
    auto* Close = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpClose")));
    if (!TestNotNull(TEXT("Quick access exposes a close button"), Close)) { return false; }
    Close->OnClicked.Broadcast(); Tick();
    TestFalse(TEXT("Close button dismisses the quick access modal"), Shell->IsGamepadModalOpen());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxQuickJumpLegacyTest, "Pax.Campaign.UI.QuickJumpLegacyCampaign",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxQuickJumpLegacyTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = false; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Legacy quick jump fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    const FPaxCampaign* Domain = Session->GetCampaign();
    const FPaxCampaignTechDefinition* LegacyTech = nullptr;
    for (const auto& Tech : FPaxCampaignCatalog::Technologies())
    {
        if (Tech.Id < 1000) { LegacyTech = &Tech; break; }
    }
    if (!TestNotNull(TEXT("Legacy research project exists"), LegacyTech)) { return false; }
    const FString LegacyName = UTF8_TO_TCHAR(LegacyTech->Name.c_str());
    const auto LegacyHits = PaxQuickJump::Build(*Domain, 0, LegacyName, 8);
    if (TestTrue(TEXT("Legacy project is searchable"), LegacyHits.Num() > 0))
    {
        TestEqual(TEXT("Legacy search yields a research entry"), static_cast<int32>(LegacyHits[0].Kind), static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Research));
        TestEqual(TEXT("Legacy search yields the legacy project id"), LegacyHits[0].EntityId, LegacyTech->Id);
    }
    TestEqual(TEXT("Legacy campaign does not offer expanded-only projects"),
        PaxQuickJump::Build(*Domain, 0, TEXT("tragheitsfusion"), 8).Num(), 0);
    const auto LegacyAll = PaxQuickJump::Build(*Domain, 0, TEXT("forschung"), 16);
    for (const auto& Entry : LegacyAll)
    {
        if (Entry.Kind == PaxQuickJump::EPaxQuickJumpKind::Research)
        {
            TestTrue(TEXT("Every legacy research entry belongs to the legacy catalog"), Entry.EntityId < 1000 && FPaxCampaignCatalog::Tech(Entry.EntityId));
        }
    }
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Legacy quick jump shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280., 720.), FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    auto Tick = [&]() { Shell->NativeTick(Geometry, .016f); SlateRoot->SlatePrepass(1.f); };
    Tick();
    auto* Open = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpOpen")));
    if (!TestNotNull(TEXT("Legacy footer button exists"), Open)) { return false; }
    Open->OnClicked.Broadcast(); Tick();
    auto* Search = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpSearch")));
    if (!TestNotNull(TEXT("Legacy quick jump search exists"), Search)) { return false; }
    const FText Text = FText::FromString(LegacyName);
    Search->SetText(Text); Search->OnTextChanged.Broadcast(Text); Tick();
    auto* Row = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("QuickJumpResult0")));
    if (!TestNotNull(TEXT("Legacy project row exists"), Row)) { return false; }
    TestEqual(TEXT("Legacy row carries the legacy project"), Row->Id, LegacyTech->Id);
    Row->OnClicked.Broadcast(); Tick();
    TestFalse(TEXT("Legacy jump closes the modal"), Shell->IsGamepadModalOpen());
    TestEqual(TEXT("Legacy jump opens the research workspace"), Shell->GetScreen(), EPaxAppScreen::Research);
    TestNotNull(TEXT("Legacy research screen lists the project"), FindQuickJumpButton(Shell, TEXT("Research"), LegacyTech->Id));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchBannerProgressTest, "Pax.Campaign.UI.ResearchBannerProgress",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchBannerProgressTest::RunTest(const FString& Parameters)
{
    PaxUiMotion::SetIntensityOverrideForTesting(1.f);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); };
    TestTrue(TEXT("Banner pulse starts bright"), FMath::IsNearlyEqual(PaxUiMotion::ResearchBannerPulse(0.f), 1.f, .001f));
    const float MidPulse = PaxUiMotion::ResearchBannerPulse(PaxUiMotion::ResearchBannerPulseSeconds() * .5f);
    TestTrue(TEXT("Banner pulse decays smoothly"), MidPulse > 0.f && MidPulse < 1.f);
    TestEqual(TEXT("Banner pulse ends at rest"), PaxUiMotion::ResearchBannerPulse(PaxUiMotion::ResearchBannerPulseSeconds()), 0.f);
    TestEqual(TEXT("Negative pulse age stays at rest"), PaxUiMotion::ResearchBannerPulse(-1.f), 0.f);
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    TestEqual(TEXT("Reduced motion disables the banner pulse"), PaxUiMotion::ResearchBannerPulse(0.f), 0.f);
    PaxUiMotion::SetIntensityOverrideForTesting(1.f);

    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Banner progress fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Banner progress shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1280., 720.), FSlateLayoutTransform());
    SlateRoot->SlatePrepass(1.f);
    Shell->NativeTick(Geometry, .016f);
    SlateRoot->SlatePrepass(1.f);

    const FPaxCampaign* Domain = Session->GetCampaign();
    auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
    auto* Progress = Cast<UProgressBar>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchProgress")));
    if (!TestNotNull(TEXT("Banner title exists"), Title) || !TestNotNull(TEXT("Banner meta exists"), Meta)
        || !TestNotNull(TEXT("Banner progress bar exists"), Progress)) { return false; }
    TestEqual(TEXT("Idle banner hides the progress bar"), Progress->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Idle banner keeps the progress at zero"), Progress->GetPercent(), 0.f);

    auto Refresh = [&]() { Shell->Refresh(); Shell->NativeTick(Geometry, .016f); SlateRoot->SlatePrepass(1.f); };
    Shell->ShowScreen(EPaxAppScreen::Research); Refresh();
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Multi-step goal exists"), Goal)) { return false; }
    const auto Path = Domain->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Goal path has several steps"), Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }
    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("Research graph exists"), Graph)) { return false; }
    Graph->OnProjectSelected.Execute(Goal->Id); Refresh();
    auto* SetGoal = FindQuickJumpButton(Shell, TEXT("ResearchGoal"), Goal->Id);
    if (!TestNotNull(TEXT("Goal action exists"), SetGoal)) { return false; }
    SetGoal->OnClicked.Broadcast(); Refresh();

    TestTrue(TEXT("Active research shows the banner progress bar"), Progress->GetVisibility() == ESlateVisibility::HitTestInvisible && Progress->IsVisible());
    const auto* Empire = Domain->FindEmpire(0);
    if (!TestTrue(TEXT("Goal started its first prerequisite"), Empire && Empire->ResearchTechId == Path.front())) { return false; }
    Session->AdvanceForTesting(1.0); Refresh();
    const int32 Cost = Domain->GetResearchCostFP(0, Empire->ResearchTechId);
    const int64 Work = Domain->GetResearchWork(0, Empire->ResearchTechId);
    const float ExpectedPercent = Cost > 0 ? FMath::Clamp(static_cast<float>((Work / 24000.0) / Cost), 0.f, 1.f) : 0.f;
    TestTrue(TEXT("Banner progress matches the authoritative paid research work"),
        FMath::IsNearlyEqual(Progress->GetPercent(), ExpectedPercent, .002f));
    FString MetaText = Meta->GetText().ToString();
    AddInfo(FString::Printf(TEXT("Banner progress meta while active: '%s' percent=%.4f"), *MetaText, Progress->GetPercent()));
    TestTrue(TEXT("Banner shows an ETA while researching"), MetaText.Contains(TEXT("noch ca.")));
    TestTrue(TEXT("Banner shows the remaining route"), MetaText.Contains(FString::Printf(TEXT("Weg: noch %d Schritte"), static_cast<int32>(Path.size()))));

    const FLinearColor BaseColor = FPaxUiTheme::MetricColor(EPaxUiMetric::Research);
    TestTrue(TEXT("Project change starts the pulse at the bright title color"),
        !Title->GetColorAndOpacity().GetSpecifiedColor().Equals(BaseColor, .01f));
    Shell->NativeTick(Geometry, 1.f); SlateRoot->SlatePrepass(1.f);
    TestTrue(TEXT("Banner pulse returns the title to its resting color"),
        Title->GetColorAndOpacity().GetSpecifiedColor().Equals(BaseColor, .01f));

    while (Domain->GetResearchGoalPath(0, Goal->Id).size() > 1)
    {
        Empire = Domain->FindEmpire(0);
        const int32 CurrentTech = Empire ? Empire->ResearchTechId : 0;
        if (!TestTrue(TEXT("An active prerequisite is running"), CurrentTech != 0)) { return false; }
        const int64 Eta = Domain->GetResearchEtaTicks(0);
        if (!TestTrue(TEXT("Active prerequisite has a finite ETA"), Eta > 0)) { return false; }
        Session->AdvanceForTesting((Eta + 1) * FPaxCampaign::TickSeconds);
        if (!Domain->HasTech(0, CurrentTech)) { Session->AdvanceForTesting(FPaxCampaign::TickSeconds); }
        if (!TestTrue(TEXT("Prerequisite completes on the real clock"), Domain->HasTech(0, CurrentTech))) { return false; }
        Refresh();
        const auto Remaining = Domain->GetResearchGoalPath(0, Goal->Id);
        MetaText = Meta->GetText().ToString();
        const FString ExpectedRoute = Remaining.size() == 1
            ? FString::Printf(TEXT("Weg: noch %d Schritt"), static_cast<int32>(Remaining.size()))
            : FString::Printf(TEXT("Weg: noch %d Schritte"), static_cast<int32>(Remaining.size()));
        if (!TestTrue(TEXT("Route count shrinks with every finished step"), MetaText.Contains(ExpectedRoute))) { return false; }
        if (Remaining.size() == 1)
        {
            TestTrue(TEXT("Singular is used for the last step"), !MetaText.Contains(TEXT("Weg: noch 1 Schritte")));
        }
    }

    Empire = Domain->FindEmpire(0);
    const int32 FinalTech = Empire ? Empire->ResearchTechId : 0;
    if (TestTrue(TEXT("The final goal step is running"), FinalTech != 0))
    {
        const int64 Eta = Domain->GetResearchEtaTicks(0);
        if (TestTrue(TEXT("Final step has a finite ETA"), Eta > 0))
        {
            Session->AdvanceForTesting((Eta + 2) * FPaxCampaign::TickSeconds);
        }
    }
    Refresh();
    TestTrue(TEXT("Goal target is researched"), Domain->HasTech(0, Goal->Id));
    TestEqual(TEXT("Completed goal hides the banner progress bar"), Progress->GetVisibility(), ESlateVisibility::Collapsed);
    TestEqual(TEXT("Completed goal resets the progress bar"), Progress->GetPercent(), 0.f);
    TestTrue(TEXT("Banner announces goal completion"), Meta->GetText().ToString().Contains(TEXT("Forschungsziel abgeschlossen")));
    Shell->NativeTick(Geometry, 1.f); SlateRoot->SlatePrepass(1.f);
    TestTrue(TEXT("Idle banner returns to the resting title color"),
        Title->GetColorAndOpacity().GetSpecifiedColor().Equals(FPaxUiTheme::Secondary(), .01f));
    return true;
}
