#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxReleaseScope.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"

namespace
{
    /** TP-01 acceptance targets from Specification sections 1, 4, 8, 9.2 and 9.3. */
    struct FPaxTp01Budget
    {
        double InputP95Ms = 0.0;
        double UiReactionP95Ms = 0.0;
        double FrameP95Ms = 0.0;
        double MinFrameRate = 0.0;
    };

    constexpr int32 InputSampleCount = 100;
    constexpr int32 DeterminismTickCount = 1000;

    FPaxTp01Budget BudgetFor(bool bAndroid)
    {
        return bAndroid ? FPaxTp01Budget{100.0, 100.0, 40.0, 30.0}
                        : FPaxTp01Budget{80.0, 100.0, 20.0, 60.0};
    }

    double P95Milliseconds(TArray<double> Samples)
    {
        if (Samples.IsEmpty()) { return 0.0; }
        Samples.Sort();
        const int32 Index = FMath::Clamp(FMath::CeilToInt(0.95f * Samples.Num()) - 1, 0, Samples.Num() - 1);
        return Samples[Index];
    }

    double MedianMilliseconds(TArray<double> Samples)
    {
        if (Samples.IsEmpty()) { return 0.0; }
        Samples.Sort();
        return Samples[(Samples.Num() - 1) / 2];
    }

    double MaxMilliseconds(const TArray<double>& Samples)
    {
        double Result = 0.0;
        for (const double Value : Samples) { Result = FMath::Max(Result, Value); }
        return Result;
    }

    UPaxShellActionButton* FindAction(UPaxAppShellWidget* Shell, FName Action, int32 Id = 0)
    {
        if (!Shell || !Shell->WidgetTree) { return nullptr; }
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && Control->Id == Id) { return Control; }
        }
        return nullptr;
    }

    UPaxShellActionButton* FindEnabledAction(UPaxAppShellWidget* Shell, FName Action)
    {
        if (!Shell || !Shell->WidgetTree) { return nullptr; }
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && Control->GetIsEnabled()) { return Control; }
        }
        return nullptr;
    }

    bool IsReleaseCommandKind(EPaxCampaignCommandKind Kind)
    {
        switch (Kind)
        {
        case EPaxCampaignCommandKind::Research:
        case EPaxCampaignCommandKind::Building:
        case EPaxCampaignCommandKind::Design:
        case EPaxCampaignCommandKind::Ship:
        case EPaxCampaignCommandKind::Refit:
        case EPaxCampaignCommandKind::Move:
        case EPaxCampaignCommandKind::Colonize:
        case EPaxCampaignCommandKind::Tactic:
        case EPaxCampaignCommandKind::Target:
        case EPaxCampaignCommandKind::BattleMove:
        case EPaxCampaignCommandKind::Retreat:
        case EPaxCampaignCommandKind::Navigate:
        case EPaxCampaignCommandKind::Attack:
        case EPaxCampaignCommandKind::ResearchControl:
        case EPaxCampaignCommandKind::FleetAssign:
        case EPaxCampaignCommandKind::FleetTactic:
        case EPaxCampaignCommandKind::DefendOrbit:
        case EPaxCampaignCommandKind::Ability:
        case EPaxCampaignCommandKind::SiegePlanet:
        case EPaxCampaignCommandKind::Salvage:
        case EPaxCampaignCommandKind::FleetRouteSet:
        case EPaxCampaignCommandKind::FleetRouteResume:
        case EPaxCampaignCommandKind::FleetRouteCancel:
        case EPaxCampaignCommandKind::CeasePlanetAssault:
        case EPaxCampaignCommandKind::EscortShip:
        case EPaxCampaignCommandKind::FrontierSector:
        case EPaxCampaignCommandKind::FreePort:
        case EPaxCampaignCommandKind::AutoResolve:
        case EPaxCampaignCommandKind::DecisionEvent:
            return true;
        }
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01AcceptanceBudgetsTest, "Pax.Spec.TP01.AcceptanceBudgets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01AcceptanceBudgetsTest::RunTest(const FString&)
{
    const FPaxTp01Budget Pc = BudgetFor(false);
    const FPaxTp01Budget Android = BudgetFor(true);
    TestTrue(TEXT("PC input target is p95 < 80 ms over 100 samples"),
        FMath::IsNearlyEqual(Pc.InputP95Ms, 80.0) && InputSampleCount == 100);
    TestTrue(TEXT("Android input target is p95 < 100 ms over 100 samples"),
        FMath::IsNearlyEqual(Android.InputP95Ms, 100.0) && InputSampleCount == 100);
    TestTrue(TEXT("UI selection and order target is p95 < 100 ms on both platforms"),
        FMath::IsNearlyEqual(Pc.UiReactionP95Ms, 100.0) && FMath::IsNearlyEqual(Android.UiReactionP95Ms, 100.0));
    TestTrue(TEXT("Windows frame target is 60 fps with p95 <= 20 ms"),
        FMath::IsNearlyEqual(Pc.MinFrameRate, 60.0) && FMath::IsNearlyEqual(Pc.FrameP95Ms, 20.0));
    TestTrue(TEXT("Android frame target is 30 fps with p95 <= 40 ms"),
        FMath::IsNearlyEqual(Android.MinFrameRate, 30.0) && FMath::IsNearlyEqual(Android.FrameP95Ms, 40.0));
    TestEqual(TEXT("Determinism window is 1000 ticks with a fixed seed"), DeterminismTickCount, 1000);
    TestTrue(TEXT("The PC target is stricter than the Android target for input and frame time"),
        Pc.InputP95Ms < Android.InputP95Ms && Pc.FrameP95Ms < Android.FrameP95Ms && Pc.MinFrameRate > Android.MinFrameRate);
    AddInfo(FString::Printf(TEXT("TP-01 budgets: PC input %.0f ms / UI %.0f ms / frame %.0f ms (%.0f fps); Android input %.0f ms / UI %.0f ms / frame %.0f ms (%.0f fps); samples=%d; determinism=%d ticks"),
        Pc.InputP95Ms, Pc.UiReactionP95Ms, Pc.FrameP95Ms, Pc.MinFrameRate,
        Android.InputP95Ms, Android.UiReactionP95Ms, Android.FrameP95Ms, Android.MinFrameRate,
        InputSampleCount, DeterminismTickCount));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01ScopeReportTest, "Pax.Spec.TP01.ScopeReport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01ScopeReportTest::RunTest(const FString&)
{
    TestEqual(TEXT("Release 1.x has exactly eight primary mechanics"), PaxReleaseScope::PrimaryMechanicCount, 8);
    const TCHAR* ExpectedMechanics[] = {
        TEXT("Galaxiekarte"), TEXT("Exploration"), TEXT("Kolonisierung"), TEXT("Wirtschaft"),
        TEXT("Forschung"), TEXT("Diplomatie"), TEXT("Flottenkampf"), TEXT("Schiffdesign")
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpectedMechanics); ++Index)
    {
        TestEqual(FString::Printf(TEXT("Primary mechanic %d matches the release scope"), Index + 1),
            FString(ANSI_TO_TCHAR(PaxReleaseScope::PrimaryMechanics[Index])), FString(ExpectedMechanics[Index]));
    }
    TestTrue(TEXT("Release 1.x adds AI factions, victory conditions and events"),
        PaxReleaseScope::IncludesAIFactions && PaxReleaseScope::IncludesVictoryConditions && PaxReleaseScope::IncludesEvents);
    TestFalse(TEXT("P3 systems are explicitly excluded from Release 1.x"), PaxReleaseScope::IncludesPostReleaseFeatures);
    TestEqual(TEXT("Exactly three P3 systems stay post-release"), PaxReleaseScope::PostReleaseFeatureCount, 3);
    const TCHAR* ExpectedPostRelease[] = { TEXT("Spionage"), TEXT("Handelsrouten"), TEXT("Innenpolitik") };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ExpectedPostRelease); ++Index)
    {
        TestEqual(FString::Printf(TEXT("Post-release exclusion %d is listed"), Index + 1),
            FString(ANSI_TO_TCHAR(PaxReleaseScope::PostReleaseFeatures[Index])), FString(ExpectedPostRelease[Index]));
    }

    TestEqual(TEXT("The command enum ends at DecisionEvent (no P3 command kind was added)"),
        static_cast<int32>(EPaxCampaignCommandKind::DecisionEvent) + 1, 29);
    for (int32 Value = 0; Value <= static_cast<int32>(EPaxCampaignCommandKind::DecisionEvent); ++Value)
    {
        TestTrue(FString::Printf(TEXT("Command kind %d belongs to the Release 1.x scope"), Value),
            IsReleaseCommandKind(static_cast<EPaxCampaignCommandKind>(Value)));
    }
    AddInfo(TEXT("Scope report: 8 primary mechanics + AI factions, victory conditions, events; P3 (espionage, trade routes, internal politics) excluded; 29 command kinds all in release scope."));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01InputLatencyTest, "Pax.Spec.TP01.InputLatency",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01InputLatencyTest::RunTest(const FString&)
{
    if (!TestNotNull(TEXT("Engine exists for isolated preferences"), GEngine)
        || !TestTrue(TEXT("Slate is initialized for real key input"), FSlateApplication::IsInitialized())) { return false; }
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("QualityUpgrade")
        / (TEXT("tp01-input-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
    GEngine->GameUserSettings = Settings.Get();
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = PreviousSettings.Get(); }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Input latency shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();

    auto Window = SNew(SVirtualWindow).Size(FVector2D(1280, 720));
    Window->SetIsFocusable(true);
    Window->SetContent(Shell->TakeWidget());
    FSlateApplication& App = FSlateApplication::Get();
    App.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT
    {
        App.ClearKeyboardFocus();
        App.UnregisterVirtualWindow(Window);
    };

    Shell->SetCueClockForTesting(1.0);
    Shell->ShowScreen(EPaxAppScreen::Options);
    Window->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, 0.016f);
    UPaxShellActionButton* Toggle = FindAction(Shell.Get(), TEXT("EdgeScroll"));
    if (!TestNotNull(TEXT("Real options toggle exists for 100 input samples"), Toggle)) { return false; }
    auto* Label = Cast<UTextBlock>(Toggle->GetContent());
    if (!TestNotNull(TEXT("Options toggle exposes its visible confirmation label"), Label)) { return false; }
    if (!TestTrue(TEXT("The visible toggle row takes real Slate keyboard focus"), App.SetKeyboardFocus(Toggle->TakeWidget()))) { return false; }

    TArray<double> Samples;
    Samples.Reserve(InputSampleCount);
    for (int32 Index = 0; Index < InputSampleCount; ++Index)
    {
        Shell->SetCueClockForTesting(1.0 + double(Index));
        const FString Before = Label->GetText().ToString();
        const double Start = FPlatformTime::Seconds();
        const FKeyEvent Down(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
        const FKeyEvent Up(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyDownEvent(Down);
        App.ProcessKeyUpEvent(Up);
        const double End = FPlatformTime::Seconds();
        const FString After = Label->GetText().ToString();
        if (!TestTrue(FString::Printf(TEXT("Input %d visibly updates the option label (before '%s', after '%s')"), Index, *Before, *After),
            After != Before && !After.IsEmpty())) { return false; }
        Samples.Add((End - Start) * 1000.0);
    }

    const double P95 = P95Milliseconds(Samples);
    const double Median = MedianMilliseconds(Samples);
    const double Maximum = MaxMilliseconds(Samples);
    const FPaxTp01Budget Budget = BudgetFor(false);
    AddInfo(FString::Printf(TEXT("Input latency (100 real Slate key inputs, PC path): p50 %.2f ms, p95 %.2f ms, max %.2f ms; PC target < %.0f ms; Android contract < %.0f ms (shared handler, hardware measurement not available on this host)"),
        Median, P95, Maximum, Budget.InputP95Ms, BudgetFor(true).InputP95Ms));
    TestTrue(FString::Printf(TEXT("100 inputs meet the PC input p95 target < %.0f ms (measured %.2f ms)"), Budget.InputP95Ms, P95),
        P95 < Budget.InputP95Ms);
    TestTrue(TEXT("Every measured input has a positive finite latency"),
        FMath::IsFinite(P95) && P95 > 0.0 && FMath::IsFinite(Maximum));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01UiReactionTest, "Pax.Spec.TP01.UiReaction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01UiReactionTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("UI reaction shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();

    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.SystemCount = 8;
    Setup.bExpandedCatalog = false;
    if (!TestTrue(TEXT("Selection fixture campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);

    TArray<int32> OwnedShips;
    for (const auto& Ship : Session->GetCampaign()->GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Session->GetPlayerEmpireId() && Ship.Hull > 0) { OwnedShips.Add(Ship.Id); }
    }
    if (!TestTrue(TEXT("The fixture has at least two owned ships for visible selection changes"), OwnedShips.Num() >= 2))
    { return false; }
    auto* SelectionLabel = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignSelectionCount")));
    if (!TestNotNull(TEXT("The visible selection count label exists"), SelectionLabel)) { return false; }

    TArray<int32> SelectionA = { OwnedShips[0] };
    TArray<int32> SelectionB = { OwnedShips[0], OwnedShips[1] };
    Shell->SetFleetSelection(SelectionA);

    TArray<double> SelectionSamples;
    SelectionSamples.Reserve(InputSampleCount);
    for (int32 Index = 0; Index < InputSampleCount; ++Index)
    {
        const TArray<int32>& Next = (Index % 2 == 0) ? SelectionB : SelectionA;
        const FString Before = SelectionLabel->GetText().ToString();
        const double Start = FPlatformTime::Seconds();
        Shell->SetFleetSelection(Next);
        const double End = FPlatformTime::Seconds();
        const FString After = SelectionLabel->GetText().ToString();
        if (!TestTrue(FString::Printf(TEXT("Selection %d updates the visible confirmation ('%s' -> '%s')"), Index, *Before, *After),
            After != Before && After.Contains(FString::Printf(TEXT("%d / %d Schiffe ausgewählt"), Next.Num(), FPaxCampaign::MaxCommandShips))))
        { return false; }
        SelectionSamples.Add((End - Start) * 1000.0);
    }

    TArray<double> OrderSamples;
    OrderSamples.Reserve(InputSampleCount);
    for (int32 Index = 0; Index < InputSampleCount; ++Index)
    {
        if (!TestTrue(FString::Printf(TEXT("Order fixture %d resets to a fresh campaign"), Index), Session->NewCampaign(Setup)))
        { return false; }
        Shell->ShowScreen(EPaxAppScreen::Research);
        UPaxShellActionButton* Research = FindEnabledAction(Shell.Get(), TEXT("Research"));
        if (!TestNotNull(FString::Printf(TEXT("Order fixture %d has an enabled real research order"), Index), Research))
        { return false; }
        auto* Feedback = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignOrderFeedback")));
        if (!TestNotNull(TEXT("The visible order feedback label exists"), Feedback)) { return false; }
        const FString Before = Feedback->GetText().ToString();
        const double Start = FPlatformTime::Seconds();
        Research->OnClicked.Broadcast();
        const double End = FPlatformTime::Seconds();
        const FString After = Feedback->GetText().ToString();
        const bool bAccepted = Session->GetCampaign()->FindEmpire(0)->ResearchTechId == Research->Id;
        if (!TestTrue(FString::Printf(TEXT("Order %d is accepted and visibly confirmed ('%s' -> '%s')"), Index, *Before, *After),
            bAccepted && After != Before && After.Contains(TEXT("Befehl angenommen"))))
        { return false; }
        OrderSamples.Add((End - Start) * 1000.0);
    }

    TArray<double> Combined = SelectionSamples;
    Combined.Append(OrderSamples);
    const double SelectionP95 = P95Milliseconds(SelectionSamples);
    const double OrderP95 = P95Milliseconds(OrderSamples);
    const double CombinedP95 = P95Milliseconds(Combined);
    const FPaxTp01Budget Budget = BudgetFor(false);
    AddInfo(FString::Printf(TEXT("UI reaction (100 real selection updates + 100 real order clicks): selection p50 %.2f / p95 %.2f / max %.2f ms; order p50 %.2f / p95 %.2f / max %.2f ms; combined p95 %.2f ms; target < %.0f ms"),
        MedianMilliseconds(SelectionSamples), SelectionP95, MaxMilliseconds(SelectionSamples),
        MedianMilliseconds(OrderSamples), OrderP95, MaxMilliseconds(OrderSamples), CombinedP95, Budget.UiReactionP95Ms));
    TestTrue(FString::Printf(TEXT("Selection p95 stays below %.0f ms (measured %.2f ms)"), Budget.UiReactionP95Ms, SelectionP95),
        SelectionP95 < Budget.UiReactionP95Ms);
    TestTrue(FString::Printf(TEXT("Order p95 stays below %.0f ms (measured %.2f ms)"), Budget.UiReactionP95Ms, OrderP95),
        OrderP95 < Budget.UiReactionP95Ms);
    TestTrue(FString::Printf(TEXT("Combined UI reaction p95 stays below %.0f ms (measured %.2f ms)"), Budget.UiReactionP95Ms, CombinedP95),
        CombinedP95 < Budget.UiReactionP95Ms);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01FrameBudgetTest, "Pax.Spec.TP01.FrameTimeWindows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01FrameBudgetTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Frame budget test world exists"), World)) { return false; }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.SystemCount = 32;
    Setup.bExpandedCatalog = true;
    Setup.GalaxyFogOfWarVersion = 0;
    if (!TestTrue(TEXT("Frame budget campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetUserPaused(false);
    Session->SetSpeed(1);

    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
    APaxCampaignVisualsActor* Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
    if (!TestNotNull(TEXT("Frame budget map actor spawns"), Map)
        || !TestNotNull(TEXT("Frame budget visuals actor spawns"), Visuals)) { return false; }
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    Visuals->BindCampaign(Session.Get(), Map);
    Visuals->RefreshState();
    TestTrue(TEXT("Frame budget scenario has real map visuals"), Visuals->GetLiveVisualCount() > 0);

    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Frame budget shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Shell->TakeWidget()->SlatePrepass(1.f);
    const FGeometry Geometry = Shell->GetCachedGeometry();
    Shell->NativeTick(Geometry, 1.0f / 60.0f);

    constexpr int32 WarmupFrames = 30;
    constexpr int32 MeasuredFrames = 300;
    for (int32 Frame = 0; Frame < WarmupFrames; ++Frame)
    {
        Session->AdvanceForTesting(1.0 / 60.0);
        Visuals->RefreshState();
        Shell->NativeTick(Geometry, 1.0f / 60.0f);
    }

    TArray<double> Samples;
    Samples.Reserve(MeasuredFrames);
    for (int32 Frame = 0; Frame < MeasuredFrames; ++Frame)
    {
        const double Start = FPlatformTime::Seconds();
        Session->AdvanceForTesting(1.0 / 60.0);
        Visuals->RefreshState();
        Shell->NativeTick(Geometry, 1.0f / 60.0f);
        const double End = FPlatformTime::Seconds();
        Samples.Add((End - Start) * 1000.0);
    }

    const double P95 = P95Milliseconds(Samples);
    const double Median = MedianMilliseconds(Samples);
    const double Maximum = MaxMilliseconds(Samples);
    const FPaxTp01Budget Pc = BudgetFor(false);
    const FPaxTp01Budget Android = BudgetFor(true);
    AddInfo(FString::Printf(TEXT("CPU-side campaign/visual/UI work slice (300 x 1/60 s campaign update+visual+UI steps, 32 systems; diagnostic prerequisite, not rendered frame time): p50 %.3f ms, p95 %.3f ms, max %.3f ms; guard p95 <= %.0f ms (60 fps), p95 <= %.0f ms (30 fps)"),
        Median, P95, Maximum, Pc.FrameP95Ms, Android.FrameP95Ms));
    TestTrue(FString::Printf(TEXT("CPU-side campaign/visual/UI slice p95 stays within %.0f ms (measured %.3f ms)"), Pc.FrameP95Ms, P95),
        P95 <= Pc.FrameP95Ms);
    TestTrue(FString::Printf(TEXT("CPU-side campaign/visual/UI slice median supports 60 fps (measured p50 %.3f ms)"), Median),
        Median <= 1000.0 / Pc.MinFrameRate);
    TestTrue(FString::Printf(TEXT("The CPU-side slice also stays inside the Android 30 fps frame budget (measured p95 %.3f ms)"), P95),
        P95 <= Android.FrameP95Ms);
    // This automation test is only the CPU-side prerequisite. The TP-01 frame
    // acceptance metric is measured by Tools/ci/verify_tp01_frame_budget.ps1 from
    // real rendered engine frame intervals and RHI/GPU timer samples of the
    // ResearchHome.v1 benchmark; its raw result is stored under run-1.json.
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp01DeterminismTest, "Pax.Spec.TP01.Determinism1000Ticks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTp01DeterminismTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> InstanceA(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UGameInstance> InstanceB(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> A(NewObject<UPaxCampaignSubsystem>(InstanceA.Get()));
    TStrongObjectPtr<UPaxCampaignSubsystem> B(NewObject<UPaxCampaignSubsystem>(InstanceB.Get()));
    FPaxCampaignSetup Setup;
    Setup.Seed = 20261217;
    Setup.SystemCount = 32;
    Setup.bExpandedCatalog = true;
    Setup.GalaxyFogOfWarVersion = 0;
    if (!TestTrue(TEXT("Fixed-seed campaign A starts"), A->NewCampaign(Setup))
        || !TestTrue(TEXT("Fixed-seed campaign B starts"), B->NewCampaign(Setup))) { return false; }
    A->SetAutoPauseMaskForTesting(0);
    B->SetAutoPauseMaskForTesting(0);
    A->SetUserPaused(false);
    B->SetUserPaused(false);
    A->SetSpeed(1);
    B->SetSpeed(1);
    if (!TestTrue(TEXT("AI faction can be enabled for the determinism run"), A->SetEmpireAIForTesting(1, true).Ok())
        || !TestTrue(TEXT("AI faction is enabled on the control run"), B->SetEmpireAIForTesting(1, true).Ok())) { return false; }
    TestEqual(TEXT("Both fixed-seed campaigns start with the same state hash"),
        A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
    const uint64 StartTick = A->GetCampaign()->GetState().Tick;

    bool bSameAtCheckpoints = true;
    for (int32 Checkpoint = 0; Checkpoint < DeterminismTickCount / 100; ++Checkpoint)
    {
        for (int32 Step = 0; Step < 100; ++Step)
        {
            A->AdvanceForTesting(FPaxCampaign::TickSeconds);
            B->AdvanceForTesting(FPaxCampaign::TickSeconds);
        }
        if (A->GetCampaign()->StateHash() != B->GetCampaign()->StateHash())
        {
            bSameAtCheckpoints = false;
            TestEqual(FString::Printf(TEXT("Checkpoint after %d ticks matches the control run"), (Checkpoint + 1) * 100),
                A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
            break;
        }
    }
    TestTrue(TEXT("Every 100-tick checkpoint over 1,000 ticks has the identical state hash"), bSameAtCheckpoints);
    TestEqual(TEXT("A advances exactly 1,000 fixed ticks"), A->GetCampaign()->GetState().Tick - StartTick, uint64(DeterminismTickCount));
    TestEqual(TEXT("B advances exactly 1,000 fixed ticks"), B->GetCampaign()->GetState().Tick - StartTick, uint64(DeterminismTickCount));
    TestEqual(TEXT("After 1,000 ticks both fixed-seed campaigns have the identical state hash"),
        A->GetCampaign()->StateHash(), B->GetCampaign()->StateHash());
    AddInfo(FString::Printf(TEXT("Determinism: seed %d, %d ticks, tick %llu -> %llu, final state hash %llu (identical to control at all 10 checkpoints)"),
        Setup.Seed, DeterminismTickCount, static_cast<unsigned long long>(StartTick),
        static_cast<unsigned long long>(A->GetCampaign()->GetState().Tick),
        static_cast<unsigned long long>(A->GetCampaign()->StateHash())));
    return true;
}
