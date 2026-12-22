#include "Misc/AutomationTest.h"
#include "PaxAppShellWidget.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxCampaignSubsystem.h"
#include "PaxControllerInputTestAdapters.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxShellActionButton.h"
#include "PaxTacticalHudWidget.h"
#include "PaxUiGlyph.h"
#include "PaxUiTestSettings.h"
#include "PaxUiMotion.h"
#include "Camera/CameraComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ComboBoxString.h"
#include "Components/PanelWidget.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "Engine/UserInterfaceSettings.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "RenderingThread.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
struct FPaxTacticalHudFixture
{
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport;
    TStrongObjectPtr<UPaxControllerTestLocalPlayer> LocalPlayer;
    TSharedPtr<SVirtualWindow> Window;
    TSharedPtr<SWidget> PreviousFocus;
    UGameViewportClient* PreviousViewport=nullptr;
    UWorld* PreviousWorld=nullptr;
    UWorld* World=nullptr;
    APaxGalaxyPlayerController* Controller=nullptr;
    UPaxCampaignSubsystem* Campaign=nullptr;
    bool bCapturedGlobals=false;
    FNetDelegates::FReceivedNetworkEncryptionToken PreviousToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    FNetDelegates::FReceivedNetworkEncryptionAck PreviousAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    FNetDelegates::FReceivedNetworkEncryptionFailure PreviousFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;

    bool Start()
    {
        if(!GEngine||!FSlateApplication::IsInitialized())return false;
        bCapturedGlobals=true;
        PreviousViewport=GEngine->GameViewport;
        PreviousWorld=GWorld;
        PreviousFocus=FSlateApplication::Get().GetKeyboardFocusedWidget();
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxTacticalHudIntegration")));
        World=Instance->GetWorld();
        if(!World)return false;
        World->InitializeActorsForPlay(FURL());
        Viewport.Reset(NewObject<UPaxControllerTestViewportClient>(GEngine));
        Viewport->Configure(World,Instance.Get());
        Instance->GetWorldContext()->GameViewport=Viewport.Get();
        GEngine->GameViewport=Viewport.Get();
        Window=SNew(SVirtualWindow).Size(FVector2D(1920,1080));
        Window->SetContent(Viewport->GetTestLayer());
        FSlateApplication::Get().RegisterVirtualWindow(Window.ToSharedRef());
        LocalPlayer.Reset(NewObject<UPaxControllerTestLocalPlayer>(GEngine));
        LocalPlayer->ViewportClient=Viewport.Get();
        Controller=World->SpawnActor<APaxGalaxyPlayerController>();
        if(!Controller)return false;
        Controller->SetPlayer(LocalPlayer.Get());
        Controller->DispatchBeginPlay();
        Campaign=Instance->GetSubsystem<UPaxCampaignSubsystem>();
        if(!Campaign||!Controller->GetAppShell()||!Controller->IsCampaignMode()||!Controller->IsLocalController())return false;
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog=true;
        Setup.PhysicalWorldVersion=1;
        Setup.CombatFeedbackVersion=1;
        Setup.ResearchPacingVersion=1;
        Setup.SalvageVersion=1;
        Setup.FreeTravelVersion=1;
        Setup.RangeTacticsVersion=1;
        Setup.EscortVersion=1;
        Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
        if(!Campaign->NewCampaign(Setup))return false;
        Campaign->SetAuthorityPause(true);
        Campaign->SetAutoPauseMaskForTesting(0);
        Campaign->SetEmpireAIForTesting(1,false);
        auto& Shell=*Controller->GetAppShell();
        Shell.ShowScreen(EPaxAppScreen::Galaxy);
        const FGeometry Geometry=FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform());
        for(int32 Step=0;Step<3;++Step)
        {
            Shell.NativeTick(Geometry,.06f);
            FPaxScreenSwitchTestAccess::BeginFrame(Shell);
        }
        Controller->RequestCampaignHome();
        return true;
    }

    ~FPaxTacticalHudFixture()
    {
        if(Controller&&IsValid(Controller))Controller->Destroy();
        if(Viewport)Viewport->ClearTestLayer();
        if(Window&&FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef());
        Window.Reset();
        if(LocalPlayer){LocalPlayer->PlayerController=nullptr;LocalPlayer->ViewportClient=nullptr;}
        if(Instance)Instance->Shutdown();
        if(World&&GEngine){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
        if(Viewport)Viewport->Configure(nullptr,nullptr);
        if(GEngine&&bCapturedGlobals)GEngine->GameViewport=PreviousViewport;
        if(bCapturedGlobals)GWorld=PreviousWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PreviousToken;
        FNetDelegates::OnReceivedNetworkEncryptionAck=PreviousAck;
        FNetDelegates::OnReceivedNetworkEncryptionFailure=PreviousFailure;
        if(bCapturedGlobals&&FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().ClearKeyboardFocus();
            if(PreviousFocus)FSlateApplication::Get().SetKeyboardFocus(PreviousFocus);
        }
        FlushRenderingCommands();
    }
};

template<class WidgetType>
WidgetType* FindTacticalWidget(const UUserWidget& Owner,FName Name)
{
    return Owner.WidgetTree?Cast<WidgetType>(Owner.WidgetTree->FindWidget(Name)):nullptr;
}

bool TacticalChildBounds(const TSharedRef<SWidget>& Branch,const FGeometry& Geometry,const TSharedPtr<SWidget>& Target,
    FBox2D& Out,float* LayoutScale=nullptr)
{
    if (Branch==Target)
    {
        Out=FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
        if(LayoutScale) { *LayoutScale=Geometry.GetAccumulatedLayoutTransform().GetScale(); }
        return true;
    }
    FArrangedChildren Children(EVisibility::Visible);
    Branch->ArrangeChildren(Geometry,Children);
    for (int32 Index=0;Index<Children.Num();++Index)
    {
        const auto& Child=Children[Index];
        if (TacticalChildBounds(Child.Widget,Child.Geometry,Target,Out,LayoutScale)) { return true; }
    }
    return false;
}

UPaxShellActionButton* FindDockAction(const UPaxTacticalHudWidget& Hud,FName Action)
{
    if(!Hud.WidgetTree)return nullptr;
    TArray<UWidget*> Children;
    Hud.WidgetTree->GetAllWidgets(Children);
    for(auto* Child:Children)
        if(auto* Button=Cast<UPaxShellActionButton>(Child);Button&&Button->Action==Action)return Button;
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTacticClashCopyTest,"Pax.Campaign.UI.TacticClashCopy",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTacticClashCopyTest::RunTest(const FString&)
{
    TSet<FString> Copies;
    for(int32 Index=0;Index<static_cast<int32>(EPaxTacticClashResult::Count);++Index)
    {
        const FString Copy=UPaxAppShellWidget::DescribeTacticClash(static_cast<EPaxTacticClashResult>(Index));
        if(!TestFalse(TEXT("Every clash character owns a non-empty read-out"),Copy.IsEmpty())) {return false;}
        Copies.Add(Copy);
    }
    TestEqual(TEXT("The four clash characters never share a read-out"),Copies.Num(),4);
    TestEqual(TEXT("Hold vs shield is a counter"),
        static_cast<int32>(UPaxGameAudioSubsystem::ClassifyTacticClash(EPaxCampaignTactic::Hold,EPaxCampaignTactic::Shield)),
        static_cast<int32>(EPaxTacticClashResult::Counter));
    TestEqual(TEXT("Keep range against hold is a stand-off"),
        static_cast<int32>(UPaxGameAudioSubsystem::ClassifyTacticClash(EPaxCampaignTactic::KeepRange,EPaxCampaignTactic::Hold)),
        static_cast<int32>(EPaxTacticClashResult::Distance));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleRadarRosterClearance,"Pax.Campaign.UI.BattleRadarRosterClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxBattleRadarRosterClearance::RunTest(const FString&)
{
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    FPaxTacticalHudFixture F;
    if (!TestTrue(TEXT("A campaign and tactical HUD start"), F.Start())) { return false; }
    auto* Shell = F.Controller->GetAppShell();
    Shell->ShowScreen(EPaxAppScreen::Battle);
    Shell->SetInspectorExpanded(false);
    auto* Hud = FindTacticalWidget<UPaxTacticalHudWidget>(*Shell, TEXT("CampaignTacticalHud"));
    auto* Radar = Hud ? FindTacticalWidget<UWidget>(*Hud, TEXT("TacticalRadarPanel")) : nullptr;
    auto* Slot = Radar ? Cast<UOverlaySlot>(Radar->Slot) : nullptr;
    if (!TestNotNull(TEXT("The battle radar has an overlay slot"), Slot)) { return false; }
    Hud->ApplyOverlayLayout(1440.f, 810.f, 1.f);
    TestTrue(TEXT("Without a selection the radar clears the right battle roster and central ships"),
        Slot->GetHorizontalAlignment() == HAlign_Left && Slot->GetPadding().Left >= 104.f);
    Hud->ApplyOverlayLayout(960.f, 540.f, 1.f);
    TestTrue(TEXT("At compact sizes the radar does not cover the roster"),
        Radar->GetVisibility() == ESlateVisibility::Collapsed || Slot->GetPadding().Right >= 300.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyCaptionHudClearance,"Pax.Campaign.UI.GalaxyCaptionHudClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGalaxyCaptionHudClearance::RunTest(const FString&)
{
    if(!GEngine||!FSlateApplication::IsInitialized()) {return false;}
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetReducedMenuMotion(true);GEngine->GameUserSettings=Settings.Get();
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT
    {
        GEngine->GameUserSettings=PreviousSettings.Get();
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
    };
    for(int32 Theme:{0,1})
    {
        Settings->SetInterfaceTheme(Theme);
        FPaxTacticalHudFixture F;
        if(!TestTrue(TEXT("Actual local controller, campaign and HUD start"),F.Start())) {return false;}
        auto* Shell=F.Controller->GetAppShell();Shell->SkipStudioIntro();F.Controller->ShowGalaxyOverview();
        auto* Hud=FindTacticalWidget<UPaxTacticalHudWidget>(*Shell,TEXT("CampaignTacticalHud"));
        auto* Radar=Hud?FindTacticalWidget<UWidget>(*Hud,TEXT("TacticalRadarPanel")):nullptr;
        APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
        for(TActorIterator<APaxGalaxyMapActor> It(F.World);It;++It) {Map=*It;break;}
        for(TActorIterator<APaxGalaxyCameraRig> It(F.World);It;++It) {Rig=*It;break;}
        if(!TestTrue(TEXT("The fixture owns the real map, camera and radar"),Map&&Rig&&Radar)) {return false;}
        UPaxShellActionButton* GoalsToggle=nullptr;
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for(auto* Widget:Widgets)
        {if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==TEXT("OpeningToggle")) {GoalsToggle=Button;break;}}
        UWidget* Goals=nullptr;
        for(UWidget* Parent=GoalsToggle;Parent;Parent=Parent->GetParent())
        {if(Parent->IsA<UBorder>()) {Goals=Parent;break;}}
        if(!TestTrue(TEXT("The real opening goals panel exists"),GoalsToggle&&Goals)) {return false;}
        TArray<UTextRenderComponent*> Labels;Map->GetComponents(Labels);
        if(!TestTrue(TEXT("The real map supplies complete system captions"),!Labels.IsEmpty())) {return false;}
        auto* Label=Labels[0];
        const int32 StarId=Map->GetStarSystemIds()[0];
        const FVector Baseline=Map->FindStarPositionById(StarId)+Map->GetActorTransform().TransformVector(FVector(700,-1700,180));
        const FString CompleteText=Label->Text.ToString();
        const auto BeforeStars=Map->GetStarPositions();
        const uint64 BeforeHash=F.Campaign->GetCampaign()->StateHash();
        const int32 BeforeSystem=Shell->GetSelectedSystemId();
        const auto BeforeSelection=F.Controller->GetCampaignSelectedShips();
        F.Viewport->EnableWidgetProjectionGeometry();F.Window->SetContent(F.Viewport->GetTestLayer());
        auto& Slate=FSlateApplication::Get();
        for(const FIntPoint Pixels:{FIntPoint(960,540),FIntPoint(1280,720),FIntPoint(1440,810),FIntPoint(1920,1080)})
        {
            F.Viewport->SetProjectionViewportSize(Pixels);F.Window->Resize(FVector2D(Pixels));
            const float Dpi=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Pixels);
            const FGeometry ShellGeometry=FGeometry::MakeRoot(FVector2D(Pixels)/Dpi,FSlateLayoutTransform(Dpi));
            const auto Settle=[&]()
            {
                for(int32 Frame=0;Frame<4;++Frame)
                {
                    Shell->NativeTick(ShellGeometry,.05f);FPaxScreenSwitchTestAccess::BeginFrame(*Shell);
                    Hud->NativeTick(FGeometry::MakeRoot(FVector2D(Pixels),FSlateLayoutTransform()),.05f);
                    // Match the live Slate lifecycle: queued visibility/layout
                    // invalidation must be processed before the next prepass.
                    Slate.Tick(ESlateTickType::Widgets);F.Window->ProcessWindowInvalidation();
                    F.Window->SlatePrepass(1.f);FSlateWindowElementList Elements(F.Window);
                    F.Window->PaintWindow(Slate.GetCurrentTime(),.05f,Elements,FWidgetStyle(),true);
                    Map->TickActor(.016f,LEVELTICK_All,Map->PrimaryActorTick);
                }
            };
            const auto Rect=[](const UWidget* Widget)
            {
                const auto& Geometry=Widget->GetCachedGeometry();
                return FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
            };
            const auto TextRect=[&](const FVector& Position,FBox2D& Out)
            {
                FTransform Transform(Label->GetRenderMatrix());
                Transform.AddToTranslation(Position-Label->GetComponentLocation());
                const FBox Box=Label->CalcBounds(Transform).GetBox();Out=FBox2D(ForceInit);
                for(int32 Corner=0;Corner<8;++Corner)
                {
                    const FVector World((Corner&1)?Box.Max.X:Box.Min.X,(Corner&2)?Box.Max.Y:Box.Min.Y,(Corner&4)?Box.Max.Z:Box.Min.Z);
                    FVector2D Pixel;if(!F.Controller->ProjectWorldLocationToScreen(World,Pixel,false)) {return false;}
                    Out+=Pixel;
                }
                return Out.bIsValid&&Out.GetSize().X>0.&&Out.GetSize().Y>0.;
            };
            const auto Aim=[&](FVector2D Pixel)
            {
                F.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);F.LocalPlayer->ProjectionOffset=FVector(0,0,100000);
                F.LocalPlayer->ProjectionFOV=90.f;
                const FQuat Rotation=F.LocalPlayer->ProjectionRotation.Quaternion();const double UnitsPerPixel=200000./Pixels.X;
                F.LocalPlayer->RayTarget=Baseline-Rotation.GetRightVector()*(Pixel.X-Pixels.X*.5)*UnitsPerPixel
                    +Rotation.GetUpVector()*(Pixel.Y-Pixels.Y*.5)*UnitsPerPixel;
                Rig->GetCameraComponent()->SetWorldLocation(F.LocalPlayer->RayTarget+F.LocalPlayer->ProjectionOffset);
                Rig->GetCameraComponent()->SetWorldRotation(F.LocalPlayer->ProjectionRotation);Rig->GetCameraComponent()->SetFieldOfView(90.f);
            };
            Aim(FVector2D(Pixels)*.5);Settle();
            if (Pixels==FIntPoint(1440,810))
            {
                TestFalse(TEXT("The signal and opening goals remain clear of the actual radar at 1440x810"),
                    Rect(Radar).Intersect(Rect(Goals)));
                Shell->SetInspectorExpanded(true);Settle();
                auto* Inspector=Shell->WidgetTree->FindWidget(TEXT("CampaignInspector"));
                const FVector2D Center=FVector2D(Pixels)*.5;
                const FBox2D FocusArea(Center-FVector2D(35.f,35.f),Center+FVector2D(35.f,35.f));
                TestTrue(TEXT("Radar stays available beside an open inspector at 1440x810"),Radar->IsVisible());
                TestFalse(TEXT("Radar leaves the centered target clickable"),Rect(Radar).Intersect(FocusArea));
                TestFalse(TEXT("Radar does not cover the opening goals with inspector open"),Rect(Radar).Intersect(Rect(Goals)));
                if (TestNotNull(TEXT("The inspector is present"),Inspector))
                {TestFalse(TEXT("Radar does not cover the open inspector"),Rect(Radar).Intersect(Rect(Inspector)));}
                Shell->SetInspectorExpanded(false);Settle();
            }
            for(UWidget* Obstacle:{Radar,Goals})
            {
                const FBox2D Panel=Rect(Obstacle);
                if(!TestTrue(TEXT("A visible real HUD panel has finite painted bounds"),Obstacle->IsVisible()&&Panel.GetSize().X>30.&&Panel.GetSize().Y>30.)) {return false;}
                Aim(FVector2D(Panel.Min.X+12.,Panel.GetCenter().Y));Settle();
                FBox2D Original,Actual;
                const FString Context=FString::Printf(TEXT("%s %dx%d theme%d"),*Obstacle->GetName(),Pixels.X,Pixels.Y,Theme);
                TestTrue(*FString::Printf(TEXT("%s: the unchanged complete caption genuinely intersects this HUD panel"),*Context),
                    TextRect(Baseline,Original)&&Original.Intersect(Panel));
                TestTrue(*FString::Printf(TEXT("%s: a visible complete galaxy caption clears the real HUD panel"),*Context),
                    !Label->IsVisible()||(TextRect(Label->GetComponentLocation(),Actual)&&!Actual.Intersect(Panel.ExpandBy(2.))));
                TestEqual(TEXT("HUD avoidance never truncates the authoritative system caption"),Label->Text.ToString(),CompleteText);
                const FVector Settled=Label->GetComponentLocation();Map->TickActor(.016f,LEVELTICK_All,Map->PrimaryActorTick);
                TestTrue(TEXT("A stable camera and HUD keep caption placement stable"),Label->GetComponentLocation().Equals(Settled,.01));
                AddInfo(FString::Printf(TEXT("GALAXY_CAPTION_CLEARANCE %s visible=%d offsetCm=%.3f"),*Context,Label->IsVisible(),FVector::Distance(Baseline,Settled)));
            }
            const FBox2D ExpandedGoals=Rect(Goals);
            FBox2D MeasuredCaption(ForceInit);FVector2D MeasuredAnchor;
            if(!TestTrue(TEXT("The complete caption has independently measured pixel bounds and anchor"),
                TextRect(Baseline,MeasuredCaption)&&F.Controller->ProjectWorldLocationToScreen(Baseline,MeasuredAnchor,false))) {return false;}
            const FBox2D RelativeCaption(MeasuredCaption.Min-MeasuredAnchor,MeasuredCaption.Max-MeasuredAnchor);
            // Survey the actual collapsed layout first. The lower part of the
            // expanded details can still be occupied by the independent radar.
            GoalsToggle->OnClicked.Broadcast();Settle();
            const FBox2D SurveyCollapsedGoals=Rect(Goals);TArray<FBox2D> LiveHudBounds;Shell->CollectMapHudBounds(LiveHudBounds);
            FVector2D ReleasedAnchor=FVector2D::ZeroVector;bool bFoundReleasedArea=false;
            for(double Y=SurveyCollapsedGoals.Max.Y+8.-RelativeCaption.Min.Y;
                !bFoundReleasedArea&&Y+RelativeCaption.Max.Y<=ExpandedGoals.Max.Y-8.;Y+=8.)
            {
                for(double X=ExpandedGoals.Min.X+12.-RelativeCaption.Min.X;
                    X+RelativeCaption.Max.X<=ExpandedGoals.Max.X-8.;X+=8.)
                {
                    const FVector2D Candidate(X,Y);const FBox2D FullCaption=RelativeCaption.ShiftBy(Candidate);
                    if(!LiveHudBounds.ContainsByPredicate([&](const FBox2D& Bounds){return FullCaption.Intersect(Bounds.ExpandBy(6.));}))
                    {ReleasedAnchor=Candidate;bFoundReleasedArea=true;break;}
                }
            }
            if(!TestTrue(*FString::Printf(TEXT("A measured former-details area fits the full caption clear of every remaining HUD panel (%dx%d theme%d)"),Pixels.X,Pixels.Y,Theme),
                bFoundReleasedArea)) {return false;}
            GoalsToggle->OnClicked.Broadcast();Settle();Aim(ReleasedAnchor);Settle();
            FBox2D ExpandedCaption(ForceInit);
            TestTrue(TEXT("The chosen original caption genuinely intersects the re-expanded objectives"),
                TextRect(Baseline,ExpandedCaption)&&ExpandedCaption.Intersect(Rect(Goals)));
            TestTrue(TEXT("The re-expanded objectives really require caption avoidance before collapse"),
                !Label->IsVisible()||!Label->GetComponentLocation().Equals(Baseline,.02));
            GoalsToggle->OnClicked.Broadcast();Settle();
            FBox2D CollapsedCaption(ForceInit);const bool bCollapsedProjects=TextRect(Baseline,CollapsedCaption);
            const FBox2D CollapsedGoals=Rect(Goals);LiveHudBounds.Reset();Shell->CollectMapHudBounds(LiveHudBounds);
            FString RemainingObstructions;
            for(const FBox2D& Bounds:LiveHudBounds)
            {if(bCollapsedProjects&&CollapsedCaption.Intersect(Bounds.ExpandBy(4.))) {RemainingObstructions+=FString::Printf(TEXT(" [(%.1f,%.1f)-(%.1f,%.1f)]"),Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y);}}
            AddInfo(FString::Printf(TEXT("GALAXY_CAPTION_COLLAPSE %dx%d theme%d expanded=(%.1f,%.1f)-(%.1f,%.1f) collapsed=(%.1f,%.1f)-(%.1f,%.1f) caption=(%.1f,%.1f)-(%.1f,%.1f) visible=%d offsetCm=%.3f otherBounds=%s"),
                Pixels.X,Pixels.Y,Theme,ExpandedGoals.Min.X,ExpandedGoals.Min.Y,ExpandedGoals.Max.X,ExpandedGoals.Max.Y,
                CollapsedGoals.Min.X,CollapsedGoals.Min.Y,CollapsedGoals.Max.X,CollapsedGoals.Max.Y,
                CollapsedCaption.Min.X,CollapsedCaption.Min.Y,CollapsedCaption.Max.X,CollapsedCaption.Max.Y,
                Label->IsVisible(),FVector::Distance(Baseline,Label->GetComponentLocation()),*RemainingObstructions));
            TestTrue(*FString::Printf(TEXT("Collapsing start goals immediately releases their former details area (%dx%d theme%d)"),Pixels.X,Pixels.Y,Theme),
                Label->IsVisible()&&Label->GetComponentLocation().Equals(Baseline,.02)
                &&bCollapsedProjects&&!CollapsedCaption.Intersect(CollapsedGoals)&&RemainingObstructions.IsEmpty());
            GoalsToggle->OnClicked.Broadcast();Settle();
            FBox2D RestoredCaption;
            TestTrue(TEXT("Expanding start goals protects their newly occupied details area again"),
                !Label->IsVisible()||(TextRect(Label->GetComponentLocation(),RestoredCaption)&&!RestoredCaption.Intersect(Rect(Goals).ExpandBy(2.))));
            Aim(FVector2D(Pixels)*.5);Settle();
            TestTrue(TEXT("An unobstructed caption remains visible at its original authored anchor"),Label->IsVisible()&&Label->GetComponentLocation().Equals(Baseline,.02));
        }
        TestTrue(TEXT("Caption avoidance preserves every star position"),Map->GetStarPositions()==BeforeStars);
        TestTrue(TEXT("Caption avoidance preserves campaign state"),F.Campaign->GetCampaign()->StateHash()==BeforeHash);
        TestEqual(TEXT("Caption avoidance preserves the selected system"),Shell->GetSelectedSystemId(),BeforeSystem);
        TestTrue(TEXT("Caption avoidance preserves individually selected ships"),F.Controller->GetCampaignSelectedShips()==BeforeSelection);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyMapDeclutter,"Pax.Campaign.UI.GalaxyMapDeclutter",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGalaxyMapDeclutter::RunTest(const FString&)
{
    if(!GEngine||!FSlateApplication::IsInitialized()) {return false;}
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetReducedMenuMotion(true);GEngine->GameUserSettings=Settings.Get();
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT
    {
        GEngine->GameUserSettings=PreviousSettings.Get();
        PaxUiMotion::SetIntensityOverrideForTesting(-1.f);PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1);
    };
    FPaxTacticalHudFixture F;
    if(!TestTrue(TEXT("Actual local controller, campaign and HUD start"),F.Start())) {return false;}
    auto* Shell=F.Controller->GetAppShell();Shell->SkipStudioIntro();F.Controller->ShowGalaxyOverview();
    auto* Hud=FindTacticalWidget<UPaxTacticalHudWidget>(*Shell,TEXT("CampaignTacticalHud"));
    auto* Radar=Hud?FindTacticalWidget<UWidget>(*Hud,TEXT("TacticalRadarPanel")):nullptr;
    auto* ShipBar=Hud?FindTacticalWidget<UWidget>(*Hud,TEXT("TacticalCommandPanel")):nullptr;
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(F.World);It;++It) {Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(F.World);It;++It) {Rig=*It;break;}
    if(!TestTrue(TEXT("The fixture owns the real map, camera, radar and ship bar"),Map&&Rig&&Radar&&ShipBar)) {return false;}
    TArray<UTextRenderComponent*> Labels;Map->GetComponents(Labels);
    if(!TestTrue(TEXT("The real map supplies one caption per system"),Labels.Num()==Map->GetStarSystemIds().Num())) {return false;}
    const TArray<int32>& SystemIds=Map->GetStarSystemIds();
    const int32 HomeIndex=SystemIds.IndexOfByKey(1);
    if(!TestTrue(TEXT("The home system owns a real caption"),Labels.IsValidIndex(HomeIndex))) {return false;}
    auto* HomeLabel=Labels[HomeIndex];
    F.Viewport->EnableWidgetProjectionGeometry();F.Window->SetContent(F.Viewport->GetTestLayer());
    auto& Slate=FSlateApplication::Get();
    for(const FIntPoint Pixels:{FIntPoint(960,540),FIntPoint(1920,1080)})
    {
        F.Viewport->SetProjectionViewportSize(Pixels);F.Window->Resize(FVector2D(Pixels));
        const float Dpi=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(Pixels);
        const FGeometry ShellGeometry=FGeometry::MakeRoot(FVector2D(Pixels)/Dpi,FSlateLayoutTransform(Dpi));
        const auto Settle=[&]()
        {
            for(int32 Frame=0;Frame<4;++Frame)
            {
                Shell->NativeTick(ShellGeometry,.05f);FPaxScreenSwitchTestAccess::BeginFrame(*Shell);
                Hud->NativeTick(FGeometry::MakeRoot(FVector2D(Pixels),FSlateLayoutTransform()),.05f);
                Slate.Tick(ESlateTickType::Widgets);F.Window->ProcessWindowInvalidation();
                F.Window->SlatePrepass(1.f);FSlateWindowElementList Elements(F.Window);
                F.Window->PaintWindow(Slate.GetCurrentTime(),.05f,Elements,FWidgetStyle(),true);
                Map->TickActor(.016f,LEVELTICK_All,Map->PrimaryActorTick);
            }
        };
        const auto Rect=[](const UWidget* Widget)
        {
            const auto& Geometry=Widget->GetCachedGeometry();
            return FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
        };
        const auto LabelRect=[&](const UTextRenderComponent* Label,FBox2D& Out)
        {
            FTransform Transform(Label->GetRenderMatrix());
            const FBox Box=Label->CalcBounds(Transform).GetBox();Out=FBox2D(ForceInit);
            for(int32 Corner=0;Corner<8;++Corner)
            {
                const FVector World((Corner&1)?Box.Max.X:Box.Min.X,(Corner&2)?Box.Max.Y:Box.Min.Y,(Corner&4)?Box.Max.Z:Box.Min.Z);
                FVector2D Pixel;if(!F.Controller->ProjectWorldLocationToScreen(World,Pixel,false)) {return false;}
                Out+=Pixel;
            }
            return Out.bIsValid&&Out.GetSize().X>0.&&Out.GetSize().Y>0.;
        };
        const auto FindButton=[&](FName Action)->UPaxShellActionButton*
        {
            TArray<UWidget*> All;Shell->WidgetTree->GetAllWidgets(All);
            for(auto* Widget:All)
                if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==Action) {return Button;}
            return nullptr;
        };
        const auto GoalsParent=[&]()->UWidget*
        {
            for(UWidget* Parent=FindButton(TEXT("OpeningToggle"));Parent;Parent=Parent->GetParent())
                if(Parent->IsA<UBorder>()) {return Parent;}
            return nullptr;
        };
        UPaxShellActionButton* GoalsToggle=FindButton(TEXT("OpeningToggle"));
        UWidget* Goals=GoalsParent();
        UWidget* QuickJump=FindButton(TEXT("QuickJump"));
        UWidget* ResearchBanner=Cast<UWidget>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBanner")));
        UWidget* FleetTray=Cast<UWidget>(Shell->WidgetTree->FindWidget(TEXT("FleetTray")));
        const FString SizeContext=FString::Printf(TEXT("%dx%d"),Pixels.X,Pixels.Y);
        if(!TestTrue(*FString::Printf(TEXT("%s: the real map HUD widgets exist"),*SizeContext),GoalsToggle&&Goals&&QuickJump&&ResearchBanner&&FleetTray)) {return false;}
        // Match the shipped galaxy overview: target origin, pitch -55, distance 110000, 90 degree lens.
        F.LocalPlayer->ProjectionRotation=FRotator(-55,0,0);
        F.LocalPlayer->ProjectionOffset=-F.LocalPlayer->ProjectionRotation.Vector()*110000.0;
        F.LocalPlayer->ProjectionFOV=90.f;F.LocalPlayer->RayTarget=FVector::ZeroVector;
        Rig->GetCameraComponent()->SetWorldLocation(F.LocalPlayer->ProjectionOffset);
        Rig->GetCameraComponent()->SetWorldRotation(F.LocalPlayer->ProjectionRotation);Rig->GetCameraComponent()->SetFieldOfView(90.f);
        Settle();Settle();
        TArray<FBox2D> HudBounds;Shell->CollectMapHudBounds(HudBounds);
        const auto Covers=[&](const FBox2D& Inner)
        {
            return HudBounds.ContainsByPredicate([&](const FBox2D& Outer)
            {return Outer.Min.X<=Inner.Min.X+1.5&&Outer.Min.Y<=Inner.Min.Y+1.5&&Outer.Max.X>=Inner.Max.X-1.5&&Outer.Max.Y>=Inner.Max.Y-1.5;});
        };
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the real radar"),*SizeContext),Covers(Rect(Radar)));
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the real ship bar"),*SizeContext),Covers(Rect(ShipBar)));
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the opening goals"),*SizeContext),Covers(Rect(Goals)));
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the research banner"),*SizeContext),Covers(Rect(ResearchBanner)));
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the fleet tray"),*SizeContext),Covers(Rect(FleetTray)));
        TestTrue(*FString::Printf(TEXT("%s: HUD protection includes the quick-jump control"),*SizeContext),Covers(Rect(QuickJump)));
        TArray<FBox2D> ExtraObstacles;
        const auto CheckLayout=[&](const FString& Phase)
        {
            TArray<FBox2D> LiveHud;Shell->CollectMapHudBounds(LiveHud);LiveHud.Append(ExtraObstacles);
            TArray<FBox2D> Boxes;int32 VisibleCount=0;
            int32 Hidden=0;
            for(int32 Index=0;Index<Labels.Num();++Index)
            {
                auto* Label=Labels[Index];if(!Label) {continue;}
                if(!Label->IsVisible()) {++Hidden;continue;}
                FBox2D Box;
                if(!TestTrue(*FString::Printf(TEXT("%s %s: visible caption projects"),*Phase,*SizeContext),LabelRect(Label,Box))) {continue;}
                ++VisibleCount;Boxes.Add(Box);
                TestTrue(*FString::Printf(TEXT("%s %s: caption '%s' stays inside the viewport"),*Phase,*SizeContext,*Label->Text.ToString()),
                    Box.Min.X>=0.&&Box.Min.Y>=0.&&Box.Max.X<=Pixels.X&&Box.Max.Y<=Pixels.Y);
                for(const FBox2D& Bounds:LiveHud)
                {
                    TestFalse(*FString::Printf(TEXT("%s %s: caption '%s' never intersects HUD (%.0f,%.0f)-(%.0f,%.0f)"),*Phase,*SizeContext,*Label->Text.ToString(),Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y),
                        Box.Intersect(Bounds.ExpandBy(1.)));
                }
            }
            for(int32 A=0;A<Boxes.Num();++A)
            {
                for(int32 B=A+1;B<Boxes.Num();++B)
                {
                    TestFalse(*FString::Printf(TEXT("%s %s: galaxy captions never overlap each other"),*Phase,*SizeContext),Boxes[A].Intersect(Boxes[B]));
                }
            }
            AddInfo(FString::Printf(TEXT("GALAXY_MAP_DECLUTTER %s %s visible=%d hidden=%d captions=%d hud=%d"),*Phase,*SizeContext,VisibleCount,Hidden,Labels.Num(),LiveHud.Num()));
            return VisibleCount;
        };
        TestTrue(*FString::Printf(TEXT("%s: the home caption is visible at rest"),*SizeContext),HomeLabel->IsVisible());
        TestTrue(*FString::Printf(TEXT("%s: the home caption states ownership"),*SizeContext),HomeLabel->Text.ToString().Contains(TEXT("EIGEN")));
        int32 Marks=0,Expanded=0;
        for(auto* Label:Labels)
        {
            if(!Label) {continue;}
            Marks+=Label->Text.ToString()==TEXT("?")?1:0;
            Expanded+=Label->Text.ToString()==TEXT("UNERFORSCHT")?1:0;
        }
        TestTrue(*FString::Printf(TEXT("%s: unexplored systems collapse to quiet marks (%d)"),*SizeContext,Marks),Marks>=6);
        TestEqual(*FString::Printf(TEXT("%s: no fog caption is expanded without a pointer"),*SizeContext),Expanded,0);
        TestTrue(*FString::Printf(TEXT("%s: the resting overview keeps most captions readable"),*SizeContext),CheckLayout(TEXT("rest"))>=5);
        int32 UnknownId=0;
        for(int32 Index=0;Index<Labels.Num();++Index)
        {
            if(Labels[Index]&&Labels[Index]->Text.ToString()==TEXT("?")&&SystemIds.IsValidIndex(Index)) {UnknownId=SystemIds[Index];break;}
        }
        if(TestTrue(*FString::Printf(TEXT("%s: an unexplored system is available to hover"),*SizeContext),UnknownId>0))
        {
            Map->SetJumpPreviewTargets({},UnknownId);Settle();
            Expanded=0;
            for(auto* Label:Labels) {Expanded+=Label&&Label->Text.ToString()==TEXT("UNERFORSCHT")?1:0;}
            TestEqual(*FString::Printf(TEXT("%s: pointing at one unexplored star expands only its fog caption"),*SizeContext),Expanded,1);
            CheckLayout(TEXT("hover"));
            Map->SetJumpPreviewTargets({},0);Settle();
            Expanded=0;Marks=0;
            for(auto* Label:Labels)
            {
                Expanded+=Label&&Label->Text.ToString()==TEXT("UNERFORSCHT")?1:0;
                Marks+=Label&&Label->Text.ToString()==TEXT("?")?1:0;
            }
            TestEqual(*FString::Printf(TEXT("%s: leaving the star restores its quiet mark"),*SizeContext),Expanded,0);
            TestTrue(*FString::Printf(TEXT("%s: quiet marks return after hover"),*SizeContext),Marks>=6);
        }
        // An open tooltip is an obstacle like any HUD panel; simulate its absolute bounds over a visible mark.
        FBox2D SimulatedTooltip(ForceInit);
        for(int32 Index=0;Index<Labels.Num();++Index)
        {
            auto* Label=Labels[Index];FBox2D Box;
            if(Index!=HomeIndex&&Label&&Label->IsVisible()&&Label->Text.ToString()==TEXT("?")&&LabelRect(Label,Box))
            {SimulatedTooltip=Box.ExpandBy(10.);break;}
        }
        if(TestTrue(*FString::Printf(TEXT("%s: a visible unknown mark is available for a simulated tooltip"),*SizeContext),SimulatedTooltip.bIsValid))
        {
            ExtraObstacles={SimulatedTooltip};
            Map->SetCaptionObstacleOverrideForTesting(ExtraObstacles);Settle();
            const int32 TooltipVisible=CheckLayout(TEXT("tooltip"));
            TestTrue(*FString::Printf(TEXT("%s: captions stay readable around an open tooltip"),*SizeContext),TooltipVisible>=3);
            ExtraObstacles.Reset();Map->SetCaptionObstacleOverrideForTesting({});Settle();
            TestTrue(*FString::Printf(TEXT("%s: closing the tooltip restores the quiet overview"),*SizeContext),CheckLayout(TEXT("post-tooltip"))>=5);
        }
        Shell->SetInspectorExpanded(true);Settle();
        auto* OpenInspector=Cast<UWidget>(Shell->WidgetTree->FindWidget(TEXT("CampaignInspector")));
        TArray<FBox2D> InspectorHud;Shell->CollectMapHudBounds(InspectorHud);
        TestTrue(*FString::Printf(TEXT("%s: an open inspector is protected HUD space"),*SizeContext),
            OpenInspector&&OpenInspector->IsVisible()&&InspectorHud.ContainsByPredicate([&](const FBox2D& Outer)
            {
                const FBox2D Inner=Rect(OpenInspector);
                return Outer.Min.X<=Inner.Min.X+1.5&&Outer.Min.Y<=Inner.Min.Y+1.5&&Outer.Max.X>=Inner.Max.X-1.5&&Outer.Max.Y>=Inner.Max.Y-1.5;
            }));
        CheckLayout(TEXT("inspector"));
        Shell->SetInspectorExpanded(false);Settle();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTacticalHudOrders,"Pax.Campaign.Input.TacticalHudOrders",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTacticalHudOrders::RunTest(const FString&)
{
    FPaxTacticalHudFixture F;
    if(!TestTrue(TEXT("Native local campaign uses the real tactical overlay"),F.Start()))return false;
    auto& PC=*F.Controller;
    auto& Shell=*PC.GetAppShell();
    auto* Hud=FindTacticalWidget<UPaxTacticalHudWidget>(Shell,TEXT("CampaignTacticalHud"));
    if(!TestNotNull(TEXT("Campaign shell constructed the real tactical overlay"),Hud))return false;
    const TSharedRef<SWidget> RetainedWidget=Hud->TakeWidget();
    Hud->Refresh();
    auto* Readiness=FindTacticalWidget<UTextBlock>(*Hud,TEXT("TacticalReadiness"));
    TestNotNull(TEXT("The combat dock owns a compact readiness readout"),Readiness);
    TestTrue(TEXT("Readiness explains every threshold in its tooltip"),
        Readiness&&Readiness->GetToolTipText().ToString().Contains(TEXT("SCHILDADAPTION")));
    TestFalse(TEXT("Readiness stays out of the strategic galaxy view"),Readiness&&Readiness->IsVisible());
    auto* Move=FindDockAction(*Hud,TEXT("DockMove"));
    if(!TestNotNull(TEXT("Real Move card"),Move))return false;
    PC.SelectCampaignShips({});
    Hud->Refresh();
    TestFalse(TEXT("Move card requires an owned selection"),Move->GetIsEnabled());
    const FVector2D CardSize(56,54);
    const auto CardGeometry=FGeometry::MakeRoot(CardSize,FSlateLayoutTransform());
    for (const FName Action:{FName(TEXT("DockMove")),FName(TEXT("DockAttack")),FName(TEXT("DockColonize")),
        FName(TEXT("DockOrbit")),FName(TEXT("DockEscort")),FName(TEXT("DockYard"))})
    {
        const auto* Card=FindDockAction(*Hud,Action);
        if(!TestNotNull(TEXT("Original tactical action exists"),Card))continue;
        const auto SlateCard=Card->GetCachedWidget();
        if(!TestTrue(TEXT("Actual card retains its Slate control"),SlateCard.IsValid()))continue;
        SlateCard->SlatePrepass(1.f);
        const UTextBlock* Caption=nullptr;
        const UTextBlock* Shortcut=nullptr;
        const UPaxUiGlyph* Icon=nullptr;
        TArray<const UWidget*> Parts{Card->GetContent()};
        while(!Parts.IsEmpty())
        {
            const auto* Part=Parts.Pop();
            if(const auto* Text=Cast<UTextBlock>(Part))
            {
                if(Text->GetText().ToString().Len()==1){Shortcut=Text;}else{Caption=Text;}
            }
            if(const auto* Glyph=Cast<UPaxUiGlyph>(Part)){Icon=Glyph;}
            if(const auto* Group=Cast<UPanelWidget>(Part)){for(const auto* Child:Group->GetAllChildren())Parts.Add(Child);}
        }
        FBox2D IconRect,CaptionRect,ShortcutRect;
        float CaptionScale=0.f;
        const FString ActionName=Action.ToString();
        if(!TestTrue(FString::Printf(TEXT("%s has its arranged glyph, hotkey and caption"),*ActionName),
            Icon&&Caption&&Shortcut
            &&TacticalChildBounds(SlateCard.ToSharedRef(),CardGeometry,Icon->GetCachedWidget(),IconRect)
            &&TacticalChildBounds(SlateCard.ToSharedRef(),CardGeometry,Caption->GetCachedWidget(),CaptionRect,&CaptionScale)
            &&TacticalChildBounds(SlateCard.ToSharedRef(),CardGeometry,Shortcut->GetCachedWidget(),ShortcutRect)))continue;
        TestTrue(FString::Printf(TEXT("%s places its glyph and key in separate slots above its caption"),*ActionName),
            IconRect.Max.Y<=CaptionRect.Min.Y&&ShortcutRect.Max.Y<=CaptionRect.Min.Y
            &&IconRect.Max.X<=ShortcutRect.Min.X&&CaptionRect.Max.Y<=CardSize.Y&&ShortcutRect.Max.X<=CardSize.X);
        const double FullTextWidth=Caption->GetDesiredSize().X*CaptionScale;
        TestTrue(FString::Printf(TEXT("%s paints the full caption %.2f into %.2f units at scale %.3f"),
            *ActionName,FullTextWidth,CaptionRect.GetSize().X,CaptionScale),
            FullTextWidth>0.&&CaptionScale<=1.f&&CaptionRect.GetSize().X+.01>=FullTextWidth
            &&CaptionRect.Min.X>=0.&&CaptionRect.Max.X<=CardSize.X);
    }

    const FPaxCampaign* Domain=F.Campaign->GetCampaign();
    const uint64 BeforeEmptyOrder=Domain->StateHash();
    Move->OnClicked.Broadcast();
    TestEqual(TEXT("An empty-selection click cannot send an order"),Domain->StateHash(),BeforeEmptyOrder);
    const int32 Empire=F.Campaign->GetPlayerEmpireId();
    int32 OwnedId=0,ForeignId=0,Destination=0,StartSystem=0;
    for(const auto& Ship:Domain->GetState().Ships)
    {
        if(Ship.Hull<=0)continue;
        if(Ship.OwnerEmpireId!=Empire){ForeignId=Ship.Id;continue;}
        if(OwnedId)continue;
        for(int32 SystemId:Domain->GetNeighborSystemIds(Ship.SystemId))
        {
            FPaxCampaignCommand Probe;
            Probe.Kind=EPaxCampaignCommandKind::Navigate;
            Probe.EmpireId=Empire;
            Probe.ShipIds={Ship.Id};
            Probe.DestinationSystemId=SystemId;
            if(Domain->CanCommand(Probe))
            {
                OwnedId=Ship.Id;
                Destination=SystemId;
                StartSystem=Ship.SystemId;
                break;
            }
        }
    }
    if(!TestTrue(TEXT("Fixture direction is a real permitted hop"),OwnedId>0&&ForeignId>0&&Destination>0))return false;

    auto* Radar=FindTacticalWidget<UPaxTacticalRadarWidget>(*Hud,TEXT("TacticalRadar"));
    if(!TestNotNull(TEXT("Tactical overlay owns a real radar widget"),Radar))return false;
    const TSharedRef<SWidget> RetainedRadar=Radar->TakeWidget();
    Radar->Refresh();
    auto* SystemButton=FindTacticalWidget<UPaxShellActionButton>(*Radar,FName(*FString::Printf(TEXT("RadarSystem%d"),Destination)));
    if(!TestNotNull(TEXT("Radar offers the real neighboring star system"),SystemButton))return false;
    const uint64 BeforeNavigation=Domain->StateHash();
    SystemButton->OnClicked.Broadcast();
    TActorIterator<APaxGalaxyMapActor> MapIt(F.World);
    auto* Map=MapIt?*MapIt:nullptr;
    TestFalse(TEXT("The neighboring radar destination begins unexplored"),Domain->IsSystemDiscovered(Empire,Destination));
    TestTrue(TEXT("Selecting an unexplored star leaves local detail and cannot retain the previous system"),
        Map&&Map->GetFocusedSystemId()==0&&Shell.GetSelectedSystemId()==Destination);
    auto* HomeButton=FindTacticalWidget<UPaxShellActionButton>(*Radar,FName(*FString::Printf(TEXT("RadarSystem%d"),StartSystem)));
    if(!TestNotNull(TEXT("Radar also offers the explored home system"),HomeButton))return false;
    HomeButton->OnClicked.Broadcast();
    TestTrue(TEXT("Radar navigates the strategic camera to the selected explored system"),
        Map&&Map->GetFocusedSystemId()==StartSystem&&Shell.GetSelectedSystemId()==StartSystem);
    TestEqual(TEXT("Radar navigation spends no resources and sends no campaign order"),Domain->StateHash(),BeforeNavigation);
    Hud->Refresh();
    if(auto* Panel=FindTacticalWidget<UWidget>(*Hud,TEXT("TacticalRadarPanel")))
        TestFalse(TEXT("System camera presets are not covered by the optional galaxy radar"),Panel->IsVisible());
    PC.ShowGalaxyOverview();
    Shell.ShowScreen(EPaxAppScreen::Galaxy);
    TArray<UWidget*> ShellControls;
    Shell.WidgetTree->GetAllWidgets(ShellControls);
    const UTextBlock* ResearchGoalTitle=nullptr;
    for (const auto* Widget:ShellControls)
    {
        if (const auto* Button=Cast<UPaxShellActionButton>(Widget); Button&&Button->Action==TEXT("OpeningResearch"))
        { ResearchGoalTitle=Cast<UTextBlock>(Button->GetContent()); break; }
    }
    const auto SlateShell=Shell.TakeWidget();
    SlateShell->SlatePrepass(1.f);
    FBox2D GoalTitleRect;
    TestTrue(TEXT("The research start goal fits its actual compact button with room for the frame"),
        ResearchGoalTitle&&TacticalChildBounds(SlateShell,FGeometry::MakeRoot(FVector2D(960,540),FSlateLayoutTransform()),
            ResearchGoalTitle->GetCachedWidget(),GoalTitleRect)&&GoalTitleRect.GetSize().X>=ResearchGoalTitle->GetDesiredSize().X+3.);

    PC.SelectCampaignShips({ForeignId,OwnedId});
    TestTrue(TEXT("A foreign ship cannot enter the command dock roster"),
        PC.GetCampaignSelectedShips().Num()==1&&PC.GetCampaignSelectedShips().Contains(OwnedId));
    Hud->Refresh();
    if(!TestTrue(TEXT("Move becomes available for the owned ship"),Move->GetIsEnabled()))return false;
    Move->OnClicked.Broadcast();
    auto* Target=FindTacticalWidget<UComboBoxString>(*Hud,TEXT("TacticalTargetChoice"));
    auto* Confirm=FindTacticalWidget<UPaxShellActionButton>(*Hud,TEXT("TacticalConfirm"));
    if(!TestNotNull(TEXT("Move uses the retained target selector"),Target)
        ||!TestNotNull(TEXT("Move uses an actual confirm action"),Confirm))return false;
    const auto* DestinationSystem=Domain->FindSystem(Destination);
    if(!DestinationSystem)return false;
    const FString DestinationOption=FString::Printf(TEXT("%s · #%d"),UTF8_TO_TCHAR(DestinationSystem->Name.c_str()),Destination);
    int32 Choice=INDEX_NONE;
    for(int32 Index=0;Index<Target->GetOptionCount();++Index)
        if(Target->GetOptionAtIndex(Index)==DestinationOption){Choice=Index;break;}
    if(!TestTrue(TEXT("The valid neighboring system is present in the Move order targets"),Choice!=INDEX_NONE))return false;
    Target->SetSelectedIndex(Choice);
    if(!TestTrue(TEXT("A legal owned order enables confirmation"),Confirm->GetIsEnabled()))return false;
    const FPaxCampaignShip ForeignBefore=*Domain->FindShip(ForeignId);
    Confirm->OnClicked.Broadcast();
    const FPaxCampaignShip* Owned=Domain->FindShip(OwnedId);
    const FPaxCampaignShip* Foreign=Domain->FindShip(ForeignId);
    TestTrue(TEXT("Confirmation dispatches a real hop to the chosen star"),
        Owned&&Owned->SystemId==StartSystem&&Owned->DestinationSystemId==Destination&&Owned->TransitTicks>0);
    TestTrue(TEXT("The foreign ship never receives the order"),
        Foreign&&Foreign->SystemId==ForeignBefore.SystemId&&Foreign->DestinationSystemId==ForeignBefore.DestinationSystemId
            &&Foreign->TransitTicks==ForeignBefore.TransitTicks);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxReadinessSummaryTest,"Pax.Campaign.UI.ReadinessSummary",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxReadinessSummaryTest::RunTest(const FString&)
{
    FPaxCampaignState State;State.Tick=100;
    FPaxCampaignShip Lead;Lead.Id=7;Lead.OwnerEmpireId=0;Lead.Hull=60;Lead.Morale=84;Lead.Crew=92;Lead.Ammo=76;
    State.Ships.push_back(Lead);
    TestEqual(TEXT("A live selected ship exposes every readiness value and state")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{7}),
        FString(TEXT("#7 BEREIT\nMORAL 84 STABIL · CREW 92 VOLL · AMMO 76 VOLL · ADAPT 0% KEINE")));
    FPaxCampaignShip Wing=Lead;Wing.Id=8;Wing.Morale=70;State.Ships.push_back(Wing);
    TestEqual(TEXT("A formation keeps the lead ship and counts its wing")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{7,8}),
        FString(TEXT("#7 BEREIT +1\nMORAL 84 STABIL · CREW 92 VOLL · AMMO 76 VOLL · ADAPT 0% KEINE")));
    TestEqual(TEXT("The first selected live ship is the lead, not the state array order")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{8,7}),
        FString(TEXT("#8 BEREIT +1\nMORAL 70 STABIL · CREW 92 VOLL · AMMO 76 VOLL · ADAPT 0% KEINE")));
    State.Ships[0].Morale=30;State.Ships[0].Crew=40;State.Ships[0].Ammo=20;
    State.Ships[0].ShieldAdaptationPercent=25;State.Ships[0].ShieldOfflineUntilTick=0;
    TestEqual(TEXT("Warning thresholds name the affected values and the learned adaptation")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{7}),
        FString(TEXT("#7 WARNUNG\nMORAL 30 ANGESCHLAGEN · CREW 40 DÜNN · AMMO 20 KNAPP · ADAPT 25% ADAPTIERT")));
    State.Ships[0].Morale=10;State.Ships[0].Crew=20;State.Ships[0].Ammo=0;
    State.Ships[0].ShieldAdaptationPercent=12;State.Ships[0].ShieldOfflineUntilTick=116;
    TestEqual(TEXT("Critical morale, crew, ammo, barrier and adaptation are all visible")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{7}),
        FString(TEXT("#7 KRITISCH\nMORAL 10 RÜCKZUG · CREW 20 KRITISCH · AMMO 0 LEER · ADAPT 12% LERNEND · SCHILD OFFLINE 1.6 s")));
    State.Ships[0].Morale=80;State.Ships[0].Crew=80;State.Ships[0].Ammo=80;
    State.Ships[0].ShieldAdaptationPercent=50;State.Ships[0].ShieldOfflineUntilTick=0;
    TestTrue(TEXT("The highest adaptation threshold is named, not treated as a warning"),
        UPaxTacticalHudWidget::ReadinessSummary(State,{7}).Contains(TEXT("ADAPT 50% RESISTENT")));
    State.Ships[0].Hull=0;
    TestEqual(TEXT("A destroyed lead falls back to the next live selected ship")
        ,UPaxTacticalHudWidget::ReadinessSummary(State,{7,8}),
        FString(TEXT("#8 BEREIT\nMORAL 70 STABIL · CREW 92 VOLL · AMMO 76 VOLL · ADAPT 0% KEINE")));
    TestTrue(TEXT("A destroyed lead cannot claim readiness"),UPaxTacticalHudWidget::ReadinessSummary(State,{7}).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShieldBreakHintTest,"Pax.Campaign.UI.ShieldBreakHint",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShieldBreakHintTest::RunTest(const FString&)
{
    FPaxCampaignState State;
    State.Tick=100;
    FPaxCampaignShip Owned;
    Owned.Id=7;Owned.OwnerEmpireId=0;Owned.BattleId=3;Owned.Hull=50;Owned.ShieldOfflineUntilTick=116;
    State.Ships.push_back(Owned);
    TestEqual(TEXT("A failed player barrier produces a live HUD hint"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,3,0),
        FString(TEXT("SCHILDBRUCH · Schiff #7 · 1.6 s")));

    // The hint is about the player's own defence, not every offline shield.
    TestTrue(TEXT("An enemy shield failure is not the player's HUD hint"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,3,1).IsEmpty());
    TestTrue(TEXT("Another battle cannot claim this hint"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,4,0).IsEmpty());

    FPaxCampaignShip Second=Owned;
    Second.Id=8;Second.ShieldOfflineUntilTick=124;
    State.Ships.push_back(Second);
    TestEqual(TEXT("Two failed barriers count and report the last recovery"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,3,0),
        FString(TEXT("SCHILDBRUCH · 2 Schiffe · 2.4 s")));

    State.Tick=124;
    TestTrue(TEXT("A recovered barrier removes the hint"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,3,0).IsEmpty());
    State.Tick=100;
    State.Ships[0].Hull=0;
    State.Ships[1].ShieldOfflineUntilTick=116;
    TestEqual(TEXT("A destroyed hull no longer reports a shield failure"),
        UPaxTacticalHudWidget::ShieldBreakHint(State,3,0),
        FString(TEXT("SCHILDBRUCH · Schiff #8 · 1.6 s")));
    return true;
}
