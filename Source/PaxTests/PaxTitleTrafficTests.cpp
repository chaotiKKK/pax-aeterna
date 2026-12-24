#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Widgets/SWidget.h"
#include "PaxTitleSceneActor.h"
#include "PaxCursorWidget.h"
#include "PaxShellActionButton.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Input/CursorReply.h"

// Title-station traffic is analytic: every ship must warp in, fly sublight to
// its bay, dock, undock, depart and warp out without spawning or despawning.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTitleStationTrafficTest,"Pax.Campaign.FrontEnd.TitleTraffic",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTitleStationTrafficTest::RunTest(const FString&)
{
    const UWorld::InitializationValues Init=UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if (!TestNotNull(TEXT("Independent presentation test world"),World.Get())) {return false;}
    APaxTitleSceneActor* Scene=World->SpawnActor<APaxTitleSceneActor>();
    if (!TestNotNull(TEXT("Actual title scene actor"),Scene)) {World->DestroyWorld(false);return false;}
    Scene->SetPresentationActive(true);
    TestEqual(TEXT("Station owns twelve blinking beacons"),Scene->GetBeaconCount(),APaxTitleSceneActor::BeaconCount);
    TestEqual(TEXT("Station owns two independent traffic ships"),Scene->GetTrafficCount(),APaxTitleSceneActor::TrafficCount);
    for (int32 Index=0;Index<Scene->GetBeaconCount();++Index)
    {
        UStaticMeshComponent* Beacon=Scene->GetBeacon(Index);
        TestTrue(TEXT("Every station beacon has a real mesh and starts visible"),
            Beacon&&Beacon->GetStaticMesh()&&Beacon->IsVisible());
    }
    auto* Shuttle=Scene->GetTrafficHull(0);auto* Freighter=Scene->GetTrafficHull(1);
    auto* ShuttleTrail=Scene->GetTrafficTrail(0);auto* FreighterTrail=Scene->GetTrafficTrail(1);
    auto* ShuttleFlash=Scene->GetTrafficFlash(0);auto* FreighterFlash=Scene->GetTrafficFlash(1);
    if (!TestTrue(TEXT("Traffic hulls, warp flashes and trails exist"),
        Shuttle&&Freighter&&Shuttle->GetStaticMesh()&&Freighter->GetStaticMesh()&&ShuttleTrail&&FreighterTrail&&ShuttleFlash&&FreighterFlash))
    {World->DestroyWorld(false);return false;}
    const FString FreighterPath=TEXT("/Game/Pax/TitleAssets/TitleTraffic/Meshes/SM_TitleFreighter.SM_TitleFreighter");
    if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FreighterPath)))
    {
        TestEqual(TEXT("The freighter uses the generated Meshy title asset"),Freighter->GetStaticMesh()->GetPathName(),FreighterPath);
    }
    TestTrue(TEXT("The shuttle uses the Meshy cargo shuttle asset"),
        Shuttle->GetStaticMesh()->GetPathName().Contains(TEXT("SM_MeshyTraffic_ISSCargoShuttle")));
    TestTrue(TEXT("The shuttle opens in warp-in with hull and warp flash visible"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::WarpIn&&Shuttle->IsVisible()&&ShuttleFlash->IsVisible());
    TestTrue(TEXT("The freighter waits until its own warp-in slot"),
        Scene->GetTrafficPhase(1)==APaxTitleSceneActor::ETrafficPhase::Hidden&&!Freighter->IsVisible()&&!FreighterFlash->IsVisible());
    const float PulseAtStart=Scene->GetBeaconPulse(0);
    Scene->Tick(0.24f);
    TestTrue(TEXT("Beacon pulses change over time"),FMath::Abs(Scene->GetBeaconPulse(0)-PulseAtStart)>.01f);

    const auto TickTo=[Scene](double TargetSeconds)
    {
        while (Scene->GetPresentationSeconds()<TargetSeconds-1e-6)
        { Scene->Tick(static_cast<float>(FMath::Min(0.05,TargetSeconds-Scene->GetPresentationSeconds()))); }
    };
    const FVector WarpStart=Shuttle->GetRelativeLocation();
    const FVector StationOrigin=Scene->GetStation()->GetRelativeLocation();
    TestTrue(TEXT("Warp-in starts far away from the docking bay"),FVector::Dist(WarpStart,StationOrigin)>200.);
    TestTrue(TEXT("Every traffic hull stays inside a compact cinematic volume"),
        FVector::Dist(Shuttle->GetRelativeLocation(),StationOrigin)<900.);

    TickTo(0.5);
    TestTrue(TEXT("Warp-in advances smoothly and the flash decays inside the flash window"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::WarpIn&&Shuttle->IsVisible()
        &&!ShuttleFlash->IsVisible()&&FVector::Dist(Shuttle->GetRelativeLocation(),WarpStart)>1.);

    TickTo(1.6);
    TestTrue(TEXT("Warp completes into a visible sublight approach with engine trail"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Approach&&Shuttle->IsVisible()
        &&!ShuttleFlash->IsVisible()&&ShuttleTrail->IsVisible());

    TickTo(3.15);
    TestTrue(TEXT("Freighter warps in with its own hull and warp flash while the shuttle is inbound"),
        Scene->GetTrafficPhase(1)==APaxTitleSceneActor::ETrafficPhase::WarpIn&&Freighter->IsVisible()&&FreighterFlash->IsVisible());

    TickTo(4.0);
    TestTrue(TEXT("Bay light stays calm while the shuttle is still far out"),
        Scene->GetTrafficBayActivity(0)==0.f&&Scene->GetBeaconPulse(10)<.7f);

    // Continue the approach in fixed 50 ms steps and verify there is no teleport.
    double MaxApproachStep=0.;FVector Previous=Shuttle->GetRelativeLocation();
    while (Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Approach)
    {
        Scene->Tick(0.05f);
        if (Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Approach)
        {
            const FVector Current=Shuttle->GetRelativeLocation();
            MaxApproachStep=FMath::Max(MaxApproachStep,FVector::Dist(Previous,Current));
            Previous=Current;
        }
    }
    TestTrue(TEXT("Sublight approach moves continuously without teleporting"),MaxApproachStep>0.&&MaxApproachStep<25.);

    TickTo(10.5);
    const FVector DockPosition=Shuttle->GetRelativeLocation();
    TestTrue(TEXT("Shuttle docks at its bay with full bay-light activity"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Docked&&Shuttle->IsVisible()
        &&!ShuttleTrail->IsVisible()&&Scene->GetTrafficBayActivity(0)>=.999f&&Scene->GetBeaconPulse(10)>.7f);

    TestTrue(TEXT("Freighter reaches its own flyable sublight approach with engine trail"),
        Scene->GetTrafficPhase(1)==APaxTitleSceneActor::ETrafficPhase::Approach&&Freighter->IsVisible()&&FreighterTrail->IsVisible());

    TickTo(11.9);
    TestTrue(TEXT("Both ships share the station in separate bays while the shuttle stays fixed"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Docked&&FVector::Dist(Shuttle->GetRelativeLocation(),DockPosition)<.5
        &&Scene->GetTrafficPhase(1)==APaxTitleSceneActor::ETrafficPhase::Docked&&Scene->GetTrafficBayActivity(1)>=.999f
        &&Scene->GetBeaconPulse(11)>.7f);

    TickTo(16.0);
    TestTrue(TEXT("Shuttle undocks and moves away from the bay"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Undock&&FVector::Dist(Shuttle->GetRelativeLocation(),DockPosition)>.2);

    TickTo(17.5);
    TestTrue(TEXT("Shuttle departs on a sublight lane"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Depart&&Shuttle->IsVisible()&&ShuttleTrail->IsVisible());

    TickTo(21.0);
    TestTrue(TEXT("Freighter takes its own bay with amber bay-light activity"),
        Scene->GetTrafficPhase(1)==APaxTitleSceneActor::ETrafficPhase::Docked&&Scene->GetTrafficBayActivity(1)>=.999f&&Scene->GetBeaconPulse(11)>.7f);

    TickTo(22.45);
    TestTrue(TEXT("Warp-out accelerates the shuttle into a bright flash"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::WarpOut&&Shuttle->IsVisible()&&ShuttleFlash->IsVisible());

    TickTo(22.85);
    TestTrue(TEXT("The warp flash covers the hull before it disappears"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::WarpOut&&!Shuttle->IsVisible()
        &&!ShuttleTrail->IsVisible()&&ShuttleFlash->IsVisible());

    TickTo(23.05);
    TestTrue(TEXT("Shuttle is fully gone after warp-out"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::Hidden&&!Shuttle->IsVisible()&&!ShuttleFlash->IsVisible());

    TickTo(30.05);
    TestTrue(TEXT("Shuttle traffic cycles back through its own warp-in"),
        Scene->GetTrafficPhase(0)==APaxTitleSceneActor::ETrafficPhase::WarpIn&&Shuttle->IsVisible());

    Scene->SetPresentationActive(true,true);
    const bool bAnyTraffic=Shuttle->IsVisible()||Freighter->IsVisible()||ShuttleTrail->IsVisible()||FreighterTrail->IsVisible()
        ||ShuttleFlash->IsVisible()||FreighterFlash->IsVisible();
    TestFalse(TEXT("Reduced motion hides all moving traffic"),bAnyTraffic);
    TestTrue(TEXT("Reduced motion keeps the station beacons visible"),Scene->GetBeacon(0)->IsVisible());
    const float SteadyPulse=Scene->GetBeaconPulse(0);
    const double Frozen=Scene->GetPresentationSeconds();
    Scene->Tick(1.f);
    TestTrue(TEXT("Reduced motion holds beacons steady and freezes traffic time"),
        Scene->GetPresentationSeconds()==Frozen&&FMath::IsNearlyEqual(Scene->GetBeaconPulse(0),SteadyPulse));
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxThemedCursorTest,"Pax.Campaign.FrontEnd.CursorWidget",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxThemedCursorTest::RunTest(const FString&)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCursorWidget* Cursor=CreateWidget<UPaxCursorWidget>(Instance,UPaxCursorWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual themed cursor widget"),Cursor)) {return false;}
    const TArray<EMouseCursor::Type>& Types=UPaxCursorWidget::ThemedCursorTypes();
    TestEqual(TEXT("All gameplay and UI pointer states receive a themed glyph"),Types.Num(),12);
    TestTrue(TEXT("Default pointer is themed"),Types.Contains(EMouseCursor::Default));
    TestTrue(TEXT("UI hover uses the themed hand"),Types.Contains(EMouseCursor::Hand));
    TestTrue(TEXT("Text entry uses the themed beam"),Types.Contains(EMouseCursor::TextEditBeam));
    TestTrue(TEXT("Tactical targeting uses the themed reticle"),Types.Contains(EMouseCursor::Crosshairs));
    TestTrue(TEXT("Map panning uses themed grab cursors"),Types.Contains(EMouseCursor::GrabHand)&&Types.Contains(EMouseCursor::GrabHandClosed));
    TestTrue(TEXT("Blocked actions keep the themed slashed-circle glyph"),Types.Contains(EMouseCursor::SlashedCircle));
    TSharedRef<SWidget> Root=Cursor->TakeWidget();
    for (EMouseCursor::Type Type: Types)
    {
        Cursor->SetCursorType(Type);
        TestEqual(TEXT("Cursor widget retains its mapped type"),static_cast<int32>(Cursor->GetCursorType()),static_cast<int32>(Type));
        Root->SlatePrepass(1.f);
        const FVector2D Size=Root->GetDesiredSize();
        TestTrue(TEXT("Software cursor provides the engine a stable 48px layout box"),Size.X>=47.5&&Size.Y>=47.5);
    }
    return true;
}

// The twelve themed glyphs are only useful when the real Slate widgets ask for
// their cursor types. Buttons must request Hand (SlashedCircle while disabled),
// the Options pointer preview must expose every themed type, and short tooltips
// must keep their single-line width instead of splitting words.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCursorWiringTest,"Pax.Campaign.FrontEnd.CursorWiring",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCursorWiringTest::RunTest(const FString&)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual shell for cursor wiring"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Options);
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    TMap<int32,UPaxShellActionButton*> Preview;
    UPaxShellActionButton* Plain=nullptr;
    for (UWidget* Widget : Widgets)
    {
        auto* Control=Cast<UPaxShellActionButton>(Widget);
        if (!Control) {continue;}
        if (Control->Action==TEXT("CursorPreview")) {Preview.Add(Control->Id,Control);}
        if (Control->Action==TEXT("ApplyOptions")) {Plain=Control;}
    }
    const TArray<EMouseCursor::Type>& Types=UPaxCursorWidget::ThemedCursorTypes();
    TestEqual(TEXT("Options exposes one pointer preview field per themed cursor"),Preview.Num(),Types.Num());
    for (int32 Index=0;Index<Types.Num();++Index)
    {
        UPaxShellActionButton* Cell=Preview.FindRef(Index);
        if (!TestNotNull(*FString::Printf(TEXT("Pointer preview %d exists"),Index),Cell)) {continue;}
        const TOptional<EMouseCursor::Type> Override=Cell->GetCursorOverride();
        TestTrue(TEXT("Pointer preview overrides its themed cursor"),Override.IsSet()&&Override.GetValue()==Types[Index]);
        const FCursorReply Reply=Cell->TakeWidget()->OnCursorQuery(FGeometry(),FPointerEvent());
        TestTrue(TEXT("Pointer preview field reports its themed cursor to Slate"),Reply.GetCursorType()==Types[Index]);
    }
    if (TestNotNull(TEXT("Enabled action button found"),Plain))
    {
        TestTrue(TEXT("Enabled buttons ask Slate for the themed hand"),
            Plain->TakeWidget()->OnCursorQuery(FGeometry(),FPointerEvent()).GetCursorType()==EMouseCursor::Hand);
        Plain->SetIsEnabled(false);
        TestTrue(TEXT("Disabled buttons ask Slate for the slashed circle"),
            Plain->TakeWidget()->OnCursorQuery(FGeometry(),FPointerEvent()).GetCursorType()==EMouseCursor::SlashedCircle);
        Plain->SetIsEnabled(true);
    }
    const TSharedRef<SWidget> ShortTip=FPaxUiTheme::MakeToolTipContent(TAttribute<FText>(FText::FromString(TEXT("Fortsetzen"))));
    ShortTip->SlatePrepass(1.f);
    TestTrue(TEXT("Short tooltip keeps enough width for its caption"),ShortTip->GetDesiredSize().X>=84.f);
    const TSharedRef<SWidget> LongTip=FPaxUiTheme::MakeToolTipContent(TAttribute<FText>(FText::FromString(FString::ChrN(80,TEXT('W')))));
    LongTip->SlatePrepass(1.f);
    TestTrue(TEXT("Long tooltip respects the 360px cap"),LongTip->GetDesiredSize().X<=360.5f);
    return true;
}
