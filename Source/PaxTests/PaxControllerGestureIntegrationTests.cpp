#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "PaxControllerInputTestAdapters.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGamepadSubsystem.h"
#include "PaxAppShellWidget.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "FPaxResearchCatalog.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxSystemNavigationActor.h"
#include "PaxTitleSceneActor.h"
#include "PaxSelection.h"
#include "PaxFleetGlyphsActor.h"
#include "PaxHoloSystemWidget.h"
#include "PaxUiTestSettings.h"
#include "PaxUiMotion.h"
#include "PaxHoloTableActor.h"
#include "PaxSystemDetail.h"
#include "PaxBuildingVisualsActor.h"
#include "PaxShipVisualComponent.h"
#include "PaxShellActionButton.h"
#include "PaxCampaignGoal.h"
#include "PaxGameUserSettings.h"
#include "PaxHelpContent.h"
#include "Camera/CameraComponent.h"
#include "Components/Border.h"
#include "Components/InputComponent.h"
#include "Components/ScrollBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/TextBlock.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "InputKeyEventArgs.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "RenderingThread.h"
#include "Types/PaintArgs.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/Input/SEditableText.h"

#include <algorithm>

namespace
{
    // Each case remains in one synchronous native test; the game clock is
    // paused. The viewport and input callbacks are real, only mouse/projection
    // sources come from test-only engine adapters.
    struct FControllerInputFixture
    {
        TStrongObjectPtr<UGameInstance> Instance;
        TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport;
        TStrongObjectPtr<UPaxControllerTestLocalPlayer> LocalPlayer;
        UWorld* World=nullptr;
        APaxGalaxyPlayerController* Controller=nullptr;
        UPaxCampaignSubsystem* Session=nullptr;
        TSharedPtr<SVirtualWindow> Window;
        FVector2D TouchDesktopOrigin=FVector2D::ZeroVector;
        TSharedPtr<SWidget> PreviousFocus;
        UGameViewportClient* PreviousViewport=nullptr;
        UWorld* PreviousGlobalWorld=nullptr;
        bool bGlobalsCaptured=false,bCleaned=false;
        FNetDelegates::FReceivedNetworkEncryptionToken PreviousToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
        FNetDelegates::FReceivedNetworkEncryptionAck PreviousAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
        FNetDelegates::FReceivedNetworkEncryptionFailure PreviousFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;

        bool Initialize(bool bPhysical=false, bool bFreeTravel=false, bool bFrontier=false, bool bFreePort=false,
            bool bTouchInput=false)
        {
            FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
            Setup.PhysicalWorldVersion=bPhysical?1:0;Setup.FreeTravelVersion=bFreeTravel?1:0;
            Setup.FrontierSectorVersion=bFrontier?1:0;
            Setup.FreePortVersion=bFreePort?1:0;
            // Match the prerequisite rules of the current free-port profile.
            if (bFreePort) { Setup.RangeTacticsVersion=1; Setup.EscortVersion=1; }
            return Initialize(Setup, bTouchInput);
        }

        bool Initialize(const FPaxCampaignSetup& Setup, bool bTouchInput=false)
        {
            if (!GEngine||!FSlateApplication::IsInitialized()) {return false;}
            PreviousViewport=GEngine->GameViewport;PreviousGlobalWorld=GWorld;PreviousFocus=FSlateApplication::Get().GetKeyboardFocusedWidget();bGlobalsCaptured=true;
            Instance.Reset(NewObject<UGameInstance>(GEngine));
            Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxGestureIntegration")));
            World=Instance->GetWorld();if (!World) {return false;}
            World->InitializeActorsForPlay(FURL());
            Viewport.Reset(NewObject<UPaxControllerTestViewportClient>(GEngine));Viewport->Configure(World,Instance.Get());
            if(bTouchInput){Viewport->EnableTouchInputGeometry();}
            Instance->GetWorldContext()->GameViewport=Viewport.Get();GEngine->GameViewport=Viewport.Get();
            Window=SNew(SVirtualWindow).Size(FVector2D(1920,1080));Window->SetVisibility(EVisibility::Visible);Window->SetIsFocusable(true);
            if(Window->GetNativeWindow().IsValid()){Window->GetNativeWindow()->Show();}
            FSlateApplication& Slate=FSlateApplication::Get();
            if (bTouchInput)
            {
                // Keep real Slate routing. Editor notifications and their windows
                // can still overlap ordinary desktop coordinates during automation.
                FDisplayMetrics DisplayMetrics;
                Slate.GetInitialDisplayMetrics(DisplayMetrics);
                double RightEdge=DisplayMetrics.VirtualDisplayRect.Right;
                TArray<TSharedRef<SWindow>> VisibleWindows;
                Slate.GetAllVisibleWindowsOrdered(VisibleWindows);
                for (const TSharedRef<SWindow>& Visible : VisibleWindows)
                {
                    RightEdge=FMath::Max(RightEdge,
                        static_cast<double>(Visible->GetPositionInScreen().X)+Visible->GetSizeInScreen().X);
                }
                TouchDesktopOrigin=FVector2D(RightEdge+64.0,0.0);
                Window->MoveWindowTo(TouchDesktopOrigin);
            }
            Window->SetContent(Viewport->GetTestLayer());Slate.RegisterVirtualWindow(Window.ToSharedRef());
            TSharedPtr<SWindow> Host=Slate.GetActiveTopLevelWindow();
            if(!Host.IsValid()&&Slate.GetTopLevelWindows().Num()>0){Host=Slate.GetTopLevelWindows()[0];}
            if(Host.IsValid()){Host->AddChildWindow(Window.ToSharedRef());}
            LocalPlayer.Reset(NewObject<UPaxControllerTestLocalPlayer>(GEngine));LocalPlayer->ViewportClient=Viewport.Get();
            Controller=World->SpawnActor<APaxGalaxyPlayerController>();if (!Controller) {return false;}
            Viewport->SetTestController(Controller);
            Controller->SetPlayer(LocalPlayer.Get());Controller->DispatchBeginPlay();
            Session=Instance->GetSubsystem<UPaxCampaignSubsystem>();if (!Session||!Controller->GetAppShell()) {return false;}
            if (!Session->NewCampaign(Setup)) {return false;}
            Session->SetAuthorityPause(true);Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
            if (!Controller->IsCampaignMode() || !Controller->IsLocalController()) { return false; }
            // Campaign replacement requests Galaxy. This synchronous fixture must
            // cross the frame boundary before its input and camera can be inspected.
            FinishScreenSwitch();
            return Controller->GetAppShell()->GetScreen()==EPaxAppScreen::Galaxy;
        }

        void FinishScreenSwitch()
        {
            auto& Shell = *Controller->GetAppShell();
            const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
            for (int32 Step=0; Step<3; ++Step)
            {
                Shell.NativeTick(Geometry, .06f);
                FPaxScreenSwitchTestAccess::BeginFrame(Shell);
            }
        }
        void ShowScreen(EPaxAppScreen Screen)
        {
            Controller->GetAppShell()->ShowScreen(Screen);
            FinishScreenSwitch();
        }

        void PaintAt(const FVector2D& DesktopOrigin)
        {
            // Paint populates real cached desktop geometries. It submits no
            // render commands and never creates or moves an OS window/cursor.
            Window->SlatePrepass(1.f);FHittestGrid& Grid=Window->GetHittestGrid();Grid.Clear();
            // This fixture paints in desktop coordinates. The hit grid needs
            // the same offset to index that paint geometry in local cells.
            Grid.SetHittestArea(DesktopOrigin,FVector2D(1920,1080),DesktopOrigin);
            FPaintArgs Args(nullptr,Grid,FVector2D::ZeroVector,FPlatformTime::Seconds(),0.f);
            FSlateWindowElementList Elements(Window);
            Window->Paint(Args,FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform(1.f,DesktopOrigin)),
                FSlateRect(DesktopOrigin.X,DesktopOrigin.Y,DesktopOrigin.X+1920,DesktopOrigin.Y+1080),Elements,0,FWidgetStyle(),true);
        }
        void Cleanup()
        {
            if (bCleaned) {return;}bCleaned=true;
            if (Controller&&IsValid(Controller)) {Controller->Destroy();Controller=nullptr;}
            if (Viewport) {Viewport->ClearTestLayer();}
            if (Window&&FSlateApplication::IsInitialized())
            {
                // RegisterVirtualWindow and AddChildWindow are independent Slate
                // registrations. Remove both so later fixtures cannot hit this grid.
                if (const TSharedPtr<SWindow> Parent=Window->GetParentWindow())
                {
                    Parent->RemoveDescendantWindow(Window.ToSharedRef());
                }
                FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef());
                Window.Reset();
            }
            if (LocalPlayer) {LocalPlayer->PlayerController=nullptr;LocalPlayer->ViewportClient=nullptr;}
            if (Instance) {Instance->Shutdown();}
            if (World&&GEngine) {World->DestroyWorld(false);GEngine->DestroyWorldContext(World);World=nullptr;}
            if (Viewport) {Viewport->Configure(nullptr,nullptr);}
            if (GEngine&&bGlobalsCaptured) {GEngine->GameViewport=PreviousViewport;}
            if (bGlobalsCaptured) {GWorld=PreviousGlobalWorld;}
            FNetDelegates::OnReceivedNetworkEncryptionToken=PreviousToken;
            FNetDelegates::OnReceivedNetworkEncryptionAck=PreviousAck;
            FNetDelegates::OnReceivedNetworkEncryptionFailure=PreviousFailure;
            if (bGlobalsCaptured&&FSlateApplication::IsInitialized())
            {FSlateApplication::Get().ClearKeyboardFocus();if (PreviousFocus) {FSlateApplication::Get().SetKeyboardFocus(PreviousFocus);}}
            FlushRenderingCommands();
        }
        ~FControllerInputFixture() {Cleanup();}
    };

    UPaxShellActionButton* FindShellButton(UPaxAppShellWidget* Shell,FName Action,int32 Id=INDEX_NONE)
    {
        if (!Shell||!Shell->WidgetTree) {return nullptr;}
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Button=Cast<UPaxShellActionButton>(Widget);
            if(Button&&Button->Action==Action&&(Id==INDEX_NONE||Button->Id==Id)&&Button->IsVisible()
                &&Button->GetCachedWidget().IsValid()) {return Button;}
        }
        return nullptr;
    }

    FVector2D CachedWidgetCentre(UWidget* Widget)
    {
        if(!Widget){return FVector2D::ZeroVector;}
        const FGeometry& Geometry=Widget->GetCachedGeometry();
        return Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5);
    }

    void RevealInScrollBox(UWidget* Widget)
    {
        for(UWidget* Parent=Widget?Widget->GetParent():nullptr;Parent;Parent=Parent->GetParent())
        {
            if(auto* Scroll=Cast<UScrollBox>(Parent))
            {
                Scroll->ScrollWidgetIntoView(Widget,false);
                return;
            }
        }
    }

    FPointerEvent MousePointer(int32 UserIndex,const FVector2D& Position,bool bDown)
    {
        const TSet<FKey> Buttons=bDown?TSet<FKey>{EKeys::LeftMouseButton}:TSet<FKey>();
        return FPointerEvent(static_cast<uint32>(UserIndex),0,Position,Position,Buttons,
            EKeys::LeftMouseButton,0.f,FModifierKeysState());
    }

    bool SlateClickWidget(FControllerInputFixture& Fixture,UWidget* Widget)
    {
        if(!Widget||!Widget->IsVisible()||!Fixture.Window) {return false;}
        Fixture.PaintAt(FVector2D::ZeroVector);
        const FGeometry& Geometry=Widget->GetCachedGeometry();
        if(Geometry.GetLocalSize().X<=0.f||Geometry.GetLocalSize().Y<=0.f) {return false;}
        FSlateApplication& App=FSlateApplication::Get();
        const int32 User=App.GetCursorUser()->GetUserIndex();
        const auto HitsWidget=[&](const FVector2D& Point)
        {
            const FWidgetPath Path=App.LocateWindowUnderMouse(Point,App.GetTopLevelWindows(),true,User);
            return Path.IsValid()&&Path.ContainsWidget(Widget->GetCachedWidget().Get());
        };
        // Editor notifications can cover a widget's centre in headless
        // automation. Prefer the centre, but move to the exposed left plate
        // when that point is intercepted by an unrelated top-level window.
        FVector2D Position=CachedWidgetCentre(Widget);
        if(!HitsWidget(Position))
        {
            Position=Geometry.LocalToAbsolute(FVector2D(24.f,Geometry.GetLocalSize().Y*.5f));
        }
        if(Position.X<=0.f||Position.Y<=0.f||Position.X>=1920.f||Position.Y>=1080.f) {return false;}
        App.ProcessMouseMoveEvent(FPointerEvent(static_cast<uint32>(User),0,Position,Position,
            TSet<FKey>(),EKeys::Invalid,0.f,FModifierKeysState()));
        App.ProcessMouseButtonDownEvent(Fixture.Window->GetNativeWindow(),MousePointer(User,Position,true));
        App.ProcessMouseButtonUpEvent(MousePointer(User,Position,false));
        return true;
    }

    bool SlateTouchStart(FControllerInputFixture& Fixture,int32 TouchIndex,const FVector2D& Position)
    {
        if(!Fixture.Window) {return false;}
        FSlateApplication& App=FSlateApplication::Get();
        return App.OnTouchStarted(Fixture.Window->GetNativeWindow(),Position,1.f,TouchIndex,
            App.GetCursorUser()->GetPlatformUserId(),App.GetInputDeviceIdForMouse());
    }

    bool SlateTouchMove(FControllerInputFixture& Fixture,int32 TouchIndex,const FVector2D& Position)
    {
        FSlateApplication& App=FSlateApplication::Get();
        return App.OnTouchMoved(Position,1.f,TouchIndex,App.GetCursorUser()->GetPlatformUserId(),
            App.GetInputDeviceIdForMouse());
    }

    bool SlateTouchEnd(FControllerInputFixture& Fixture,int32 TouchIndex,const FVector2D& Position)
    {
        FSlateApplication& App=FSlateApplication::Get();
        return App.OnTouchEnded(Position,TouchIndex,App.GetCursorUser()->GetPlatformUserId(),
            App.GetInputDeviceIdForMouse());
    }

    bool SlateTap(FControllerInputFixture& Fixture,const FVector2D& Position,int32 TouchIndex=1)
    {
        return SlateTouchStart(Fixture,TouchIndex,Position)
            && SlateTouchEnd(Fixture,TouchIndex,Position);
    }

    void SlateGamepadKey(FSlateApplication& App,FKey Key,bool bDown)
    {
        const FKeyEvent Event(Key,FModifierKeysState(),FInputDeviceId::CreateFromInternalId(0),
            false,0,0,TOptional<int32>(0));
        if(bDown) {App.ProcessKeyDownEvent(Event);} else {App.ProcessKeyUpEvent(Event);}
    }

    void SlateGamepadPress(FSlateApplication& App,FKey Key)
    {
        SlateGamepadKey(App,Key,true);SlateGamepadKey(App,Key,false);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPolishInteractionIntegration,"Pax.Campaign.UI.PolishInteraction",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPolishInteractionIntegration::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    // Isolated settings file so the test proves real persistence, not only memory state.
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Automation"),
        FGuid::NewGuid().ToString()+TEXT("-PolishInteraction.ini"));
    UPaxGameUserSettings* PreviousSettings=GEngine?Cast<UPaxGameUserSettings>(GEngine->GameUserSettings):nullptr;
    if (GEngine) { GEngine->GameUserSettings=Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings=PreviousSettings; }
        IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);
    };
    if (!TestTrue(TEXT("Local campaign starts for the polish interaction test"), Fixture.Initialize())) { return false; }
    auto* PC=Fixture.Controller; auto* Shell=PC->GetAppShell();
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    auto* Prefs=UPaxGameUserSettings::GetPaxSettings();
    if (!TestTrue(TEXT("The isolated Pax game settings are active"), Prefs==Settings.Get())) { return false; }
    const int32 SavesBefore=Settings->SaveCount;
    Shell->SetCueClockForTesting(100.0);
    double Clock=100.0;
    auto AdvanceClock=[&]() { Clock+=1.0; Shell->SetCueClockForTesting(Clock); };
    FSlateApplication& App=FSlateApplication::Get();
    auto FindNamedButton=[&](const FString& Name)->UPaxShellActionButton*
    {
        return Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(FName(*Name)));
    };
    auto HasVisibleText=[&](const FString& Text)->bool
    {
        TArray<UWidget*> Widgets; Shell->WidgetTree->GetAllWidgets(Widgets);
        for(UWidget* Widget:Widgets)
        {
            const auto* Label=Cast<UTextBlock>(Widget);
            if(Label&&Label->IsVisible()&&Label->GetText().ToString()==Text) { return true; }
        }
        return false;
    };
    auto SendKey=[&](const FKey& Key)
    {
        const FKeyEvent Event(Key,FModifierKeysState(),0,false,0,0);
        App.ProcessKeyDownEvent(Event); App.ProcessKeyUpEvent(Event);
    };
    auto OwnsFocus=[&](UPaxShellActionButton* Button)
    {
        return Button && (Button->HasAnyUserFocus()||Button->HasFocusedDescendants());
    };
    auto SummaryShown=[&](UTextBlock* Summary,const FString& Expected)->bool
    {
        if(!Summary||!Summary->IsVisible()||!Summary->GetCachedWidget().IsValid()) { return false; }
        const FVector2D Size=Summary->GetCachedGeometry().GetLocalSize();
        return Summary->GetText().ToString().Contains(Expected) && Size.X>60.f && Size.Y>8.f;
    };
    auto StoredOnDisk=[&]()
    {
        TStrongObjectPtr<UPaxUiTestSettings> Reloaded(NewObject<UPaxUiTestSettings>());
        Reloaded->SetToDefaults();
        Reloaded->LoadConfig(nullptr,*Settings->IsolatedFile);
        return FIntPoint(Reloaded->GetAiAggression(),Reloaded->GetCampaignGoal());
    };
    // 1. The workspace footer button "?" opens the help modal and its close action ends it.
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);
    Fixture.PaintAt(FVector2D::ZeroVector);
    AdvanceClock();
    auto* HelpButton=FindNamedButton(TEXT("HelpOpen"));
    if (!TestNotNull(TEXT("Workspace footer exposes the help button"),HelpButton)
        || !TestTrue(TEXT("Help button is clickable"),SlateClickWidget(Fixture,HelpButton))) { return false; }
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestTrue(TEXT("The ? button opens the help modal"),Shell->IsHelpOpen());
    TestTrue(TEXT("The help modal shows its title"),HasVisibleText(FPaxHelpContent::Title()));
    auto* CloseHelp=FindShellButton(Shell,TEXT("CloseModal"));
    if (!TestNotNull(TEXT("Help modal exposes its close action"),CloseHelp)) { return false; }
    AdvanceClock();
    if (!TestTrue(TEXT("Close action is clickable"),SlateClickWidget(Fixture,CloseHelp))) { return false; }
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestFalse(TEXT("Closing the modal ends help"),Shell->IsHelpOpen());
    // 2. F1 opens and closes help on the title screen.
    Fixture.ShowScreen(EPaxAppScreen::Title);
    Fixture.PaintAt(FVector2D::ZeroVector);
    auto* TitleNew=FindNamedButton(TEXT("TitleNew"));
    if (!TestNotNull(TEXT("Title shows its new-game action"),TitleNew)) { return false; }
    if (!TestTrue(TEXT("Title action takes keyboard focus"),App.SetKeyboardFocus(TitleNew->TakeWidget(),EFocusCause::SetDirectly))) { return false; }
    AdvanceClock();
    SendKey(EKeys::F1);
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestTrue(TEXT("F1 opens help on the title screen"),Shell->IsHelpOpen());
    TestTrue(TEXT("Title help shows the help title"),HasVisibleText(FPaxHelpContent::Title()));
    AdvanceClock();
    SendKey(EKeys::F1);
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestFalse(TEXT("F1 again closes help"),Shell->IsHelpOpen());
    // 3. Setup difficulty and campaign goal save, update the visible summary and keep focus.
    Fixture.ShowScreen(EPaxAppScreen::NewGame);
    Fixture.PaintAt(FVector2D::ZeroVector);
    AdvanceClock();
    const int32 TestGoal=1;
    auto* GoalButton=FindNamedButton(FString::Printf(TEXT("SetupGoal%d"),TestGoal));
    if (!TestNotNull(TEXT("Campaign goal setup button exists"),GoalButton)) { return false; }
    if (!TestTrue(TEXT("Goal setup button takes keyboard focus"),App.SetKeyboardFocus(GoalButton->TakeWidget(),EFocusCause::SetDirectly))) { return false; }
    TestTrue(TEXT("Goal button owns focus before activation"),GoalButton->HasAnyUserFocus());
    SendKey(EKeys::Enter);
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestEqual(TEXT("Goal click stores the setting"),Prefs->GetCampaignGoal(),TestGoal);
    TestTrue(TEXT("Goal click saves the settings file"),Settings->SaveCount>SavesBefore);
    TestEqual(TEXT("Saved settings file holds the campaign goal"),StoredOnDisk().Y,TestGoal);
    const auto* GoalSummary=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupGoalSummary")));
    TestTrue(TEXT("Goal summary is updated and visibly arranged"),
        SummaryShown(const_cast<UTextBlock*>(GoalSummary),FPaxCampaignGoalTracker::Description(static_cast<EPaxCampaignGoal>(TestGoal))));
    auto* NewGoalButton=FindNamedButton(FString::Printf(TEXT("SetupGoal%d"),TestGoal));
    TestTrue(TEXT("Rebuilt goal button keeps keyboard focus"),OwnsFocus(NewGoalButton));
    const int32 TestDifficulty=0;
    auto* DifficultyButton=FindNamedButton(FString::Printf(TEXT("SetupDifficulty%d"),TestDifficulty));
    if (!TestNotNull(TEXT("Difficulty setup button exists"),DifficultyButton)) { return false; }
    if (!TestTrue(TEXT("Difficulty setup button takes keyboard focus"),App.SetKeyboardFocus(DifficultyButton->TakeWidget(),EFocusCause::SetDirectly))) { return false; }
    TestTrue(TEXT("Difficulty button owns focus before activation"),DifficultyButton->HasAnyUserFocus());
    SendKey(EKeys::Enter);
    Fixture.PaintAt(FVector2D::ZeroVector);
    TestEqual(TEXT("Difficulty click stores the setting"),Prefs->GetAiAggression(),TestDifficulty);
    TestEqual(TEXT("Saved settings file holds the difficulty"),StoredOnDisk().X,TestDifficulty);
    TestEqual(TEXT("Saved settings file keeps the campaign goal"),StoredOnDisk().Y,TestGoal);
    const auto* DifficultySummary=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("SetupDifficultySummary")));
    TestTrue(TEXT("Difficulty summary is updated and visibly arranged"),
        SummaryShown(const_cast<UTextBlock*>(DifficultySummary),TEXT("defensiv")));
    auto* NewDifficultyButton=FindNamedButton(FString::Printf(TEXT("SetupDifficulty%d"),TestDifficulty));
    TestTrue(TEXT("Rebuilt difficulty button keeps keyboard focus"),OwnsFocus(NewDifficultyButton));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGalaxyOverviewNavigation,"Pax.Campaign.Input.GalaxyOverviewNavigation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGalaxyOverviewNavigation::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A local campaign with physical systems starts"), Fixture.Initialize(true))) { return false; }
    auto* PC = Fixture.Controller;
    auto* Shell = PC->GetAppShell();
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    const auto* Domain = Fixture.Session->GetCampaign();
    TActorIterator<APaxGalaxyMapActor> MapIt(Fixture.World);
    auto* Map = MapIt ? *MapIt : nullptr;
    TActorIterator<APaxGalaxyCameraRig> RigIt(Fixture.World);
    auto* Orbit = RigIt ? RigIt->GetOrbitComponent() : nullptr;
    if (!TestNotNull(TEXT("The actual campaign galaxy is present"), Map)
        || !TestNotNull(TEXT("The actual campaign orbit camera is present"), Orbit)) { return false; }

    int32 PlanetId = 0;
    int32 SystemId = 0;
    TArray<int32> OwnShips;
    for (const auto& Planet : Domain->GetState().Planets)
    {
        if (Planet.OwnerEmpireId != Fixture.Session->GetPlayerEmpireId() || Planet.bDestroyed) { continue; }
        PlanetId = Planet.Id;
        SystemId = Planet.SystemId;
        break;
    }
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Fixture.Session->GetPlayerEmpireId() && Ship.Hull > 0) { OwnShips.Add(Ship.Id); }
    }
    if (!TestTrue(TEXT("The campaign has a homeworld and selectable owned ships"), PlanetId > 0 && !OwnShips.IsEmpty())) { return false; }
    PC->SelectCampaignShips(OwnShips);
    const TArray<int32> Selected = PC->GetCampaignSelectedShips();
    const uint64 StateBeforeNavigation = Domain->StateHash();

    auto ActivateGalaxyRoute = [&](bool bNavigationControl, bool bUseSlate = false)
    {
        const auto* Region = Shell->WidgetTree->FindWidget(bNavigationControl ? TEXT("DomainNavigation") : TEXT("PlanetPage"));
        if (!Region) { return false; }
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (auto* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (!Button || Button->Action != TEXT("Route") || Button->Id != static_cast<int32>(EPaxAppScreen::Galaxy)) { continue; }
            for (auto* Parent = Button->GetParent(); Parent; Parent = Parent->GetParent())
            {
                if (Parent != Region) { continue; }
                if (bUseSlate) { return SlateClickWidget(Fixture, Button); }
                Button->OnClicked.Broadcast();
                return true;
            }
        }
        return false;
    };
    auto CheckOverview = [&](const TCHAR* Description)
    {
        // Simulate the next detail update while the selected star is still close.
        Map->UpdateSystemDetail(SystemId, 0.f);
        PC->RefreshCampaignPresentation();
        TestTrue(Description, Shell->GetScreen() == EPaxAppScreen::Galaxy && Map->GetFocusedSystemId() == 0
            && Shell->GetHoloSystemWidget() && !Shell->GetHoloSystemWidget()->IsActiveSystem());
    };

    const FVector CameraStart = Map->FindStarPositionById(SystemId) + FVector(1100., 550., 0.);
    Orbit->Focus(CameraStart, 10000.f);
    Shell->ShowPlanet(PlanetId);
    if (!TestTrue(TEXT("Opening the planet really focuses its physical system"),
        Shell->GetScreen() == EPaxAppScreen::Planet && Map->GetFocusedSystemId() == SystemId)) { return false; }
    TestTrue(TEXT("Opening planet inspection starts from the existing camera centre"), Orbit->GetTarget().Equals(CameraStart));
    FVector PlanetPosition;
    if (!TestTrue(TEXT("The selected planet has a world position"), Map->GetPlanetPosition(PlanetId, PlanetPosition))) { return false; }
    Orbit->TickComponent(1.f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("The same camera arrives at the inspected planet"), Orbit->GetTarget().Equals(PlanetPosition));
    if (!TestTrue(TEXT("The planet panel provides a galaxy route"), ActivateGalaxyRoute(false))) { return false; }
    CheckOverview(TEXT("The planet-panel galaxy route restores the overview after the next detail update"));

    PC->FocusSelectedSystem();
    if (!TestEqual(TEXT("The galaxy page can show a focused system"), Map->GetFocusedSystemId(), SystemId)) { return false; }
    if (!TestTrue(TEXT("The navigation bar provides a galaxy route"), ActivateGalaxyRoute(true))) { return false; }
    CheckOverview(TEXT("The galaxy navigation control exits an already active system on the galaxy page"));

    Shell->ShowPlanet(PlanetId);
    if (!TestNotNull(TEXT("The controller has real player input"), PC->PlayerInput.Get())
        || !TestNotNull(TEXT("The controller has real key bindings"), PC->GetInputComponent())) { return false; }
    PC->PlayerInput->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Home, IE_Pressed, 1.f));
    PC->PlayerInput->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Home, IE_Released, 0.f));
    TArray<UInputComponent*> InputStack = { PC->GetInputComponent() };
    PC->PlayerInput->ProcessInputStack(InputStack, 1.f / 60.f, false);
    CheckOverview(TEXT("Home restores the galaxy page as well as the camera"));

    TestTrue(TEXT("Overview navigation keeps the selected ships"), !Selected.IsEmpty() && PC->GetCampaignSelectedShips() == Selected);

    auto* SystemRoute = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("SystemMapNav")));
    auto* PlanetDirectory = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("PlanetDirectoryNav")));
    if (!TestNotNull(TEXT("The left rail has a dedicated system map entry"), SystemRoute)
        || !TestNotNull(TEXT("The left rail has a dedicated planet directory"), PlanetDirectory)) { return false; }
    SystemRoute->OnClicked.Broadcast();
    TestEqual(TEXT("The system button reopens the selected star from the overview"), Map->GetFocusedSystemId(), SystemId);
    TestTrue(TEXT("The user-facing system map uses the readable tactical projection"),
        Map->GetSystemViewMode() == EPaxSystemViewMode::TacticalOverview);

    PlanetDirectory->OnClicked.Broadcast();
    auto* PlanetRow = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("NavPlanet%d"), PlanetId))));
    if (!TestNotNull(TEXT("The planet directory contains the real individual homeworld"), PlanetRow)) { return false; }
    const auto Geometry = FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform());
    auto* Holo = Shell->GetHoloSystemWidget();
    auto* HoloParent = Holo->GetParent();
    Fixture.Session->OnClockChanged.Broadcast();
    Fixture.Session->OnCampaignChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("Clock and campaign refresh retain the same interactive left rail entry and planet row"),
        Shell->WidgetTree->FindWidget(TEXT("SystemMapNav")) == SystemRoute
        && Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("NavPlanet%d"), PlanetId))) == PlanetRow);
    TestTrue(TEXT("Refresh does not detach the system instruments"), HoloParent && Holo->GetParent() == HoloParent);
    PlanetRow->OnClicked.Broadcast();
    TestTrue(TEXT("The specific planet row opens its real administration page"), Shell->GetScreen() == EPaxAppScreen::Planet
        && Shell->GetSelectedPlanetId() == PlanetId);
    auto* Back = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("WorkspaceBackNav")));
    if (!TestNotNull(TEXT("The left rail provides contextual back navigation"), Back)) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Research);
    Back->OnClicked.Broadcast();
    TestTrue(TEXT("Back from research restores the exact planet and its system"), Shell->GetScreen() == EPaxAppScreen::Planet
        && Shell->GetSelectedPlanetId() == PlanetId && Map->GetFocusedSystemId() == SystemId);
    Back->OnClicked.Broadcast();
    TestTrue(TEXT("Back from the administration restores its origin system without opening another planet"),
        Shell->GetScreen() == EPaxAppScreen::Galaxy && Map->GetFocusedSystemId() == SystemId);
    Shell->ShowPlanet(PlanetId);
    SystemRoute->OnClicked.Broadcast();
    TestTrue(TEXT("System map exits planet administration and retains its system"), Shell->GetScreen() == EPaxAppScreen::Galaxy
        && Map->GetFocusedSystemId() == SystemId);
    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.LocalPlayer->RayTarget = Map->FindStarPositionById(SystemId);
    Fixture.Viewport->TestMouse = FVector2D(960, 540);
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos() + FVector2D(5000, 5000));
    Orbit->Focus(Fixture.LocalPlayer->RayTarget + FVector(900, 700, 0), 9000.f);
    const FInputActionBinding* StarPress = nullptr;
    const FInputActionBinding* StarRelease = nullptr;
    auto* Input = PC->GetInputComponent();
    for (int32 Index = 0; Index < Input->GetNumActionBindings(); ++Index)
    {
        auto& Binding = Input->GetActionBinding(Index);
        if (Binding.GetActionName() != TEXT("PaxSelect")) { continue; }
        if (Binding.KeyEvent == IE_Pressed) { StarPress = &Binding; }
        if (Binding.KeyEvent == IE_Released) { StarRelease = &Binding; }
    }
    if (!TestTrue(TEXT("The ordinary star-click actions are bound"), StarPress && StarRelease)) { return false; }
    const FVector CameraBeforeClick = Orbit->GetTarget();
    Holo->SelectStar(false);
    TestFalse(TEXT("The star starts unselected before the ordinary click"), Holo->IsStarSelected());
    StarPress->ActionDelegate.Execute(EKeys::LeftMouseButton);
    StarRelease->ActionDelegate.Execute(EKeys::LeftMouseButton);
    Orbit->TickComponent(1.f, LEVELTICK_All, nullptr);
    // 1.0.7: a single left click selects the star without moving the camera.
    // Double-click or F focuses it on the star.
    TestTrue(TEXT("An ordinary left click keeps the camera on its current target"),
        Orbit->GetTarget().Equals(CameraBeforeClick));
    TestTrue(TEXT("An ordinary left click selects the star and shows its inspector"), Holo->IsStarSelected());
    TestEqual(TEXT("An ordinary left click still selects the physical star in the shell"),
        Shell->GetSelectedSystemId(), SystemId);
    FInputKeyBinding* StarDoubleClick = nullptr;
    for (auto& Binding : Input->KeyBindings)
    {
        if (Binding.Chord.Key == EKeys::LeftMouseButton && Binding.KeyEvent == IE_DoubleClick)
        { StarDoubleClick = &Binding; break; }
    }
    if (!TestNotNull(TEXT("The star double-click binding exists"), StarDoubleClick)) { return false; }
    Holo->SelectStar(false);
    TestFalse(TEXT("The star starts unselected before the double click"), Holo->IsStarSelected());
    StarDoubleClick->KeyDelegate.Execute(EKeys::LeftMouseButton);
    Orbit->TickComponent(1.f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("A double click recentres the camera directly on the central star and selects it"),
        Orbit->GetTarget().Equals(Fixture.LocalPlayer->RayTarget) && Holo->IsStarSelected());

    PC->SelectCampaignShips({OwnShips[0]});
    const auto FindDefense = [&]() -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == TEXT("DefendOrbit") && Button->Id == PlanetId) { return Button; }
        }
        return nullptr;
    };
    auto* Defense = FindDefense();
    if (!TestTrue(TEXT("A local selected ship can defend the homeworld"), Defense && Defense->GetIsEnabled())) { return false; }
    auto& Ship = const_cast<FPaxCampaignShip&>(*Domain->FindShip(OwnShips[0]));
    {
        // The transit predicate can change between full campaign refreshes.
        const TGuardValue<int32> Transit(Ship.TransitTicks, 1);
        Fixture.Session->OnClockChanged.Broadcast();
        Shell->NativeTick(Geometry, .6f);
        TestTrue(TEXT("In-transit command gating disables the existing system-inspector button in place"),
            FindDefense() == Defense && !Defense->GetIsEnabled());
    }
    Fixture.Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("The same button is available again without losing its identity"), FindDefense() == Defense && Defense->GetIsEnabled());

    PC->SelectCampaignShips(Selected);
    PC->ShowGalaxyOverview();
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(1);
    Fixture.ShowScreen(EPaxAppScreen::Research);
    if (!TestEqual(TEXT("Research is the active page before the system rail click"), Shell->GetScreen(), EPaxAppScreen::Research)
        || !TestTrue(TEXT("A real slate click reaches the system rail on research"), SlateClickWidget(Fixture, SystemRoute))) { return false; }
    TestTrue(TEXT("The system rail leaves research and the overview in place during the close animation"),
        Shell->GetScreen() == EPaxAppScreen::Research && Map->GetFocusedSystemId() == 0);
    Fixture.FinishScreenSwitch();
    TestTrue(TEXT("The system rail focuses the selected physical system when the map commits"),
        Shell->GetScreen() == EPaxAppScreen::Galaxy && Map->GetFocusedSystemId() == SystemId && Holo->IsActiveSystem());

    Fixture.ShowScreen(EPaxAppScreen::Research);
    if (!TestTrue(TEXT("Research retains the focused system before the galaxy rail click"),
            Shell->GetScreen() == EPaxAppScreen::Research && Map->GetFocusedSystemId() == SystemId)
        || !TestTrue(TEXT("A real slate click reaches the galaxy rail on research"), ActivateGalaxyRoute(true, true))) { return false; }
    TestTrue(TEXT("The galaxy rail retains the system while the outgoing workspace closes"),
        Shell->GetScreen() == EPaxAppScreen::Research && Map->GetFocusedSystemId() == SystemId);
    Fixture.FinishScreenSwitch();
    CheckOverview(TEXT("The galaxy rail exits the focused system on the committed map"));
    TestTrue(TEXT("Animated map navigation retains the selected ships"), PC->GetCampaignSelectedShips() == Selected);

    Fixture.ShowScreen(EPaxAppScreen::Options);
    PC->RequestCampaignHome();
    Shell->ShowScreen(EPaxAppScreen::Options);
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);
    CheckOverview(TEXT("A canceled home request does not focus a system during a later plain map visit"));
    Fixture.ShowScreen(EPaxAppScreen::Options);
    PC->RequestCampaignHome();
    TestTrue(TEXT("The home system stays deferred and the map hidden while options closes"),
        Shell->GetScreen() == EPaxAppScreen::Options && Map->IsHidden() && Map->GetFocusedSystemId() == 0);
    Fixture.FinishScreenSwitch();
    TestTrue(TEXT("The home request commits to a visible map"),
        Shell->GetScreen() == EPaxAppScreen::Galaxy && !Map->IsHidden());
    TestEqual(TEXT("The committed map already has the projected home system"), Map->GetFocusedSystemId(), SystemId);
    TestTrue(TEXT("The same committed frame activates the home system HUD"), Holo->IsActiveSystem());
    TestTrue(TEXT("Overview navigation never changes the authoritative campaign or its orders"), Domain->StateHash() == StateBeforeNavigation);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTerminalReloadGalaxyFraming,"Pax.Campaign.Input.TerminalReloadGalaxyFraming",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTerminalReloadGalaxyFraming::RunTest(const FString&)
{
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(1);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A real local campaign starts with a physical map"), Fixture.Initialize(true))) { return false; }
    auto& Session = *Fixture.Session;
    auto& Shell = *Fixture.Controller->GetAppShell();
    TActorIterator<APaxGalaxyMapActor> MapIt(Fixture.World);
    auto* Map = MapIt ? *MapIt : nullptr;
    TActorIterator<APaxGalaxyCameraRig> RigIt(Fixture.World);
    auto* Orbit = RigIt ? RigIt->GetOrbitComponent() : nullptr;
    auto* Outcome = Shell.GetWidgetFromName(TEXT("CampaignOutcome"));
    if (!TestNotNull(TEXT("The campaign map exists"), Map) || !TestNotNull(TEXT("The real orbit rig exists"), Orbit)
        || !TestNotNull(TEXT("The actual outcome backdrop exists"), Outcome)) { return false; }

    auto& State = const_cast<FPaxCampaignState&>(Session.GetCampaign()->GetState());
    const int32 Player = Session.GetPlayerEmpireId();
    const auto Home = std::find_if(State.Planets.begin(), State.Planets.end(), [Player](const FPaxCampaignPlanet& Planet)
    { return Planet.OwnerEmpireId == Player && !Planet.bDestroyed; });
    if (!TestTrue(TEXT("The campaign has an owned planet to inspect"), Home != State.Planets.end())) { return false; }
    const int32 PlanetId = Home->Id;
    Shell.ShowPlanet(PlanetId);
    Fixture.FinishScreenSwitch();
    Orbit->TickComponent(1.f, LEVELTICK_All, nullptr);
    FVector PlanetPosition;
    if (!TestTrue(TEXT("Terminal reload will start from a near physical planet camera"), Shell.GetScreen() == EPaxAppScreen::Planet
        && Map->GetFocusedSystemId() == Home->SystemId && Map->GetPlanetPosition(PlanetId, PlanetPosition)
        && Orbit->GetTarget().Equals(PlanetPosition, 1.) && Orbit->GetDistance() < 15000.f)) { return false; }

    // Arrange terminal ownership like CampaignOutcome. Use the regular session clock, save envelope and reload.
    for (auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId != 1) { continue; }
        Planet.OwnerEmpireId = -1;
        Planet.Population = 0;
        Planet.Buildings.clear();
    }
    for (auto& Ship : State.Ships) { if (Ship.OwnerEmpireId == 1) { Ship.Hull = 0; } }
    Session.SetAuthorityPause(false);
    Session.AdvanceForTesting(FPaxCampaign::TickSeconds);
    if (!TestTrue(TEXT("The normal clock opens the genuine victory overlay on the planet"),
        Session.GetOutcome() == EPaxCampaignOutcome::Victory && Outcome->IsVisible())) { return false; }
    const uint64 WonHash = Session.GetCampaign()->StateHash();
    const FString SaveDirectory = FPaths::ProjectSavedDir() / TEXT("PaxTests/TerminalReload") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString SavePath = SaveDirectory / TEXT("slot-1.paxsave");
    ON_SCOPE_EXIT
    {
        IFileManager::Get().Delete(*SavePath, false, true);
        IFileManager::Get().DeleteDirectory(*SaveDirectory, false, false);
    };
    Session.SetSaveDirectoryForTesting(SaveDirectory);
    if (!TestTrue(TEXT("The actual terminal save slot is written and reloaded"), Session.SaveSlot(1) && Session.LoadSlot(1))) { return false; }

    Fixture.FinishScreenSwitch();
    Orbit->TickComponent(1.f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("The reloaded terminal session commits to the galaxy overview and same orbit rig"),
        Shell.GetScreen() == EPaxAppScreen::Galaxy && Map->GetFocusedSystemId() == 0 && Fixture.Controller->GetViewTarget() == Orbit->GetOwner());
    TestTrue(TEXT("The outcome overlay cannot suppress framing the overview camera after terminal reload"),
        Orbit->GetTarget().IsNearlyZero(1.) && FMath::IsNearlyEqual(Orbit->GetDistance(), 110000.f, 1.f));
    TestTrue(TEXT("The same visible result still blocks map and order input"),
        Outcome->IsVisible() && !Shell.AllowsMapInput() && !Shell.AllowsOrderInput());
    TestTrue(TEXT("The loaded terminal result retains the exact won campaign state"),
        Session.GetOutcome() == EPaxCampaignOutcome::Victory && Session.GetCampaign()->StateHash() == WonHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerPhysicalBodyPicking,"Pax.Campaign.Physical.ControllerBodyPicking",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxControllerPhysicalBodyPicking::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    if(!Map||!Rig)return false;
    Shell->ShowScreen(EPaxAppScreen::Galaxy);Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);Map->EnterSystemView(1);
    PC->RefreshCampaignPresentation();
    int32 PlanetId=0,ShipId=0;
    for(const auto& Planet:Session->GetCampaign()->GetState().Planets)if(Planet.SystemId==1&&Planet.TypeId!=2&&!Planet.bDestroyed){PlanetId=Planet.Id;break;}
    for(const auto& Ship:Session->GetCampaign()->GetState().Ships)if(Ship.OwnerEmpireId==0&&Ship.Hull>0){ShipId=Ship.Id;break;}
    if(!PlanetId||!ShipId)return false;
    FVector PlanetWorld;if(!Map->GetPlanetPosition(PlanetId,PlanetWorld))return false;
    auto FrameActualCamera=[&]()
    {
        const double Distance=Map->GetSystemCameraDistance();
        Fixture.LocalPlayer->RayTarget=PlanetWorld;Fixture.LocalPlayer->ProjectionOffset=FVector(0,0,Distance);
        Fixture.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);
        auto* Camera=Rig->GetCameraComponent();Camera->SetWorldLocation(PlanetWorld+Fixture.LocalPlayer->ProjectionOffset);
        Camera->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);Camera->SetFieldOfView(60.f);
        PC->SetViewTarget(Rig);
    };
    FrameActualCamera();
    FVector2D Pixel;if(!PC->ProjectWorldLocationToScreen(PlanetWorld,Pixel,true))return false;
    const double PixelRadius=Map->GetPlanetDisplayRadius(PlanetId)/Map->GetSystemCameraDistance()*1920./(2.*FMath::Tan(UE_PI/6.));
    TestTrue(TEXT("The actual strict planet mesh is smaller than one pixel in the full-system view"),PixelRadius<1.);
    // Offset seven genuine projected pixels: the physical body is intentionally
    // missed, so only the separate ID-bound cartographic target may resolve it.
    Fixture.Viewport->TestMouse=Pixel+FVector2D(7,0);
    const FVector2D Cursor=FSlateApplication::Get().GetCursorPos();Fixture.PaintAt(Cursor+FVector2D(5000,5000));
    FInputActionBinding *SelectPress=nullptr,*SelectRelease=nullptr,*OrderPress=nullptr,*OrderRelease=nullptr;
    auto* Input=PC->GetInputComponent();if(!Input)return false;
    for(int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);
        if(Binding.GetActionName()==TEXT("PaxSelect")) {if(Binding.KeyEvent==IE_Pressed)SelectPress=&Binding;else if(Binding.KeyEvent==IE_Released)SelectRelease=&Binding;}
        if(Binding.GetActionName()==TEXT("PaxOrbitHold")) {if(Binding.KeyEvent==IE_Pressed)OrderPress=&Binding;else if(Binding.KeyEvent==IE_Released)OrderRelease=&Binding;}
    }
    if(!SelectPress||!SelectRelease||!OrderPress||!OrderRelease)return false;
    SelectPress->ActionDelegate.Execute(EKeys::LeftMouseButton);SelectRelease->ActionDelegate.Execute(EKeys::LeftMouseButton);
    TestTrue(TEXT("LMB on the separate strict planet symbol opens the actual planet"),Shell->GetScreen()==EPaxAppScreen::Planet&&Shell->GetSelectedPlanetId()==PlanetId);
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);PC->SelectCampaignShips({ShipId});FrameActualCamera();
    Fixture.Viewport->TestMouse=Pixel+FVector2D(7,0);Fixture.PaintAt(Cursor+FVector2D(5000,5000));
    OrderPress->ActionDelegate.Execute(EKeys::RightMouseButton);OrderRelease->ActionDelegate.Execute(EKeys::RightMouseButton);
    const auto* Ordered=Session->GetCampaign()->FindShip(ShipId);
    TestTrue(TEXT("RMB release on the same symbol sends a real planet-ID navigation command"),Ordered&&Ordered->OrderKind==EPaxCampaignOrderKind::Navigate&&Ordered->NavigationPlanetId==PlanetId);
    for(const auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        // A valid navigation-space corner lies beyond all physical planetary
        // apocentres. It cannot accidentally be an object-ID target.
        const FVector DesiredNavigation(11000.,-10000.,0.);
        Map->SetSystemViewMode(Mode);PlanetWorld=Map->NavigationToWorld(1,DesiredNavigation);FrameActualCamera();
        FVector2D DestinationPixel;if(!PC->ProjectWorldLocationToScreen(PlanetWorld,DestinationPixel,true))return false;
        // UE truncates a deprojected cursor to an integer sampling coordinate.
        // Round to the nearest such coordinate, avoiding a projected 959.99999
        // being mistaken for an exact 960 in a large physical view.
        Fixture.Viewport->TestMouse=FVector2D(FMath::RoundToDouble(DestinationPixel.X),FMath::RoundToDouble(DestinationPixel.Y));
        Fixture.PaintAt(Cursor+FVector2D(5000,5000));
        FVector RayOrigin,RayDirection;
        if(!TestTrue(TEXT("The real free-point cursor produces an engine mouse ray"),PC->DeprojectMousePositionToWorld(RayOrigin,RayDirection)))return false;
        const FVector PlaneNormal=Map->GetActorTransform().GetUnitAxis(EAxis::Z);
        const double Denominator=FVector::DotProduct(RayDirection,PlaneNormal);
        if(!TestTrue(TEXT("The real mouse ray crosses the navigation plane"),FMath::Abs(Denominator)>1.e-9))return false;
        // This is an independent geometric expectation, rather than calling
        // the order resolver's IntersectMovementPlane/WorldToNavigation paths.
        const double AlongRay=FVector::DotProduct(Map->GetActorLocation()-RayOrigin,PlaneNormal)/Denominator;
        const FVector ExpectedWorld=RayOrigin+RayDirection*AlongRay;
        const auto Projection=Map->GetSystemProjection(1);
        const FVector ExpectedNavigation=Projection.ToNavigation(Map->GetActorTransform().InverseTransformVector(ExpectedWorld-Map->FindStarPositionById(1)));
        FVector2D ResolvedPixel;
        const bool Projects=PC->ProjectWorldLocationToScreen(ExpectedWorld,ResolvedPixel,true);
        TestTrue(TEXT("The unrounded ray intersection remains within half a pixel of the intended target"),Projects
            &&FMath::Abs(ResolvedPixel.X-DestinationPixel.X)<=.501&&FMath::Abs(ResolvedPixel.Y-DestinationPixel.Y)<=.501);
        const auto* Camera=Rig->GetCameraComponent();
        const double HalfPixel=Map->GetSystemCameraDistance()*FMath::Tan(UE_PI/6.)/1920.;
        FVector Minimum(TNumericLimits<double>::Max()),Maximum(-TNumericLimits<double>::Max());
        for(int32 Corner=0;Corner<4;++Corner)
        {
            const FVector World=PlanetWorld+Camera->GetRightVector()*((Corner&1)?HalfPixel:-HalfPixel)+Camera->GetUpVector()*((Corner&2)?HalfPixel:-HalfPixel);
            const FVector Navigation=Projection.ToNavigation(Map->GetActorTransform().InverseTransformVector(World-Map->FindStarPositionById(1)));
            Minimum=Minimum.ComponentMin(Navigation);Maximum=Maximum.ComponentMax(Navigation);
        }
        TestTrue(TEXT("Unrounded inverse coordinates stay within the actual half-pixel navigation footprint"),
            ExpectedNavigation.X>=Minimum.X-1.e-5&&ExpectedNavigation.X<=Maximum.X+1.e-5
            &&ExpectedNavigation.Y>=Minimum.Y-1.e-5&&ExpectedNavigation.Y<=Maximum.Y+1.e-5);
        OrderPress->ActionDelegate.Execute(EKeys::RightMouseButton);OrderRelease->ActionDelegate.Execute(EKeys::RightMouseButton);
        const auto* Moved=Session->GetCampaign()->FindShip(ShipId);
        const int32 ExpectedX=FMath::RoundToInt(ExpectedNavigation.X),ExpectedY=FMath::RoundToInt(ExpectedNavigation.Y);
        TestTrue(FString::Printf(TEXT("A real free-point click preserves its independently resolved ray target mode=%d actualXY=(%d,%d) expected=(%d,%d) error=%s"),int32(Mode),Moved?Moved->NavigationTargetX:0,Moved?Moved->NavigationTargetY:0,ExpectedX,ExpectedY,*Session->GetLastError()),Moved&&Moved->OrderKind==EPaxCampaignOrderKind::Navigate&&!Moved->NavigationPlanetId
            &&FMath::Abs(Moved->NavigationTargetX-ExpectedX)<=1&&FMath::Abs(Moved->NavigationTargetY-ExpectedY)<=1);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerContextGestureIntegration,"Pax.Campaign.Input.ControllerContextGesture",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxControllerContextGestureIntegration::RunTest(const FString& Parameters)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("Isolated game world has the actual campaign controller and subsystem"),Fixture.Initialize())) {return false;}
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();UInputComponent* Input=PC->GetInputComponent();
    if (!TestNotNull(TEXT("Actual controller input component"),Input)) {return false;}
    FInputActionBinding* Press=nullptr;FInputActionBinding* Release=nullptr;
    for (int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);if (Binding.GetActionName()!=TEXT("PaxOrbitHold")) {continue;}
        if (Binding.KeyEvent==IE_Pressed) {Press=&Binding;}if (Binding.KeyEvent==IE_Released) {Release=&Binding;}
    }
    if (!TestNotNull(TEXT("Actual RMB pressed action is bound"),Press)||!TestNotNull(TEXT("Actual RMB released action is bound"),Release)) {return false;}
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It) {Map=*It;break;}
    for (TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It) {Rig=*It;break;}
    if (!TestNotNull(TEXT("Actual map was spawned by campaign replacement"),Map)||!TestNotNull(TEXT("Actual orbit rig"),Rig)) {return false;}
    int32 ShipId=0,HomeSystem=0;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships) {if (Ship.OwnerEmpireId==0&&Ship.Hull>0) {ShipId=Ship.Id;HomeSystem=Ship.SystemId;break;}}
    if (!TestTrue(TEXT("A real owned ship is available for orders"),ShipId>0)) {return false;}
    PC->SelectCampaignShips({ShipId});
    auto* Orbit=Rig->GetOrbitComponent();Orbit->Focus(Map->FindStarPositionById(HomeSystem),12000);
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(HomeSystem)+FVector(4500,-8500,1400);
    const FVector2D Cursor=FSlateApplication::Get().GetCursorPos();Fixture.PaintAt(Cursor+FVector2D(5000,5000));
    FInputAxisProperties Properties;
    if (!TestTrue(TEXT("The actual player input exposes loaded MouseX axis properties"),PC->PlayerInput->GetAxisProperties(EKeys::MouseX,Properties))) {return false;}
    TestTrue(TEXT("This regression exercises the shipped 0.07 mouse sensitivity"),FMath::IsNearlyEqual(Properties.Sensitivity,.07f,.0001f));
    int32 Accepted=0;const FDelegateHandle Counter=Session->OnCampaignChanged.AddLambda([&Accepted](){++Accepted;});
    const uint64 Before=Session->GetCampaign()->StateHash();const float StartYaw=Orbit->GetYaw();
    Fixture.Viewport->TestMouse=FVector2D(900,400);Press->ActionDelegate.Execute(EKeys::RightMouseButton);
    Fixture.Viewport->TestMouse=FVector2D(920,400);Release->ActionDelegate.Execute(EKeys::RightMouseButton);
    TestEqual(TEXT("Twenty pixels released before any axis event submit no context command"),Accepted,0);
    TestTrue(TEXT("Release samples all twenty absolute pixels and rotates seven degrees"),FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(StartYaw,Orbit->GetYaw()),7.f,.001f));
    TestTrue(TEXT("Camera-only drag preserves the authoritative state"),Session->GetCampaign()->StateHash()==Before);
    const float ReleasedYaw=Orbit->GetYaw();
    for (const auto& Binding:Input->AxisBindings) {if (Binding.AxisName==TEXT("PaxMouseX")) {Binding.AxisDelegate.Execute(20.f*Properties.Sensitivity);}}
    TestTrue(TEXT("A late sensitivity-scaled axis callback cannot replay the drag"),FMath::IsNearlyEqual(Orbit->GetYaw(),ReleasedYaw,.001f));
    Fixture.Viewport->TestMouse=FVector2D(900,400);Press->ActionDelegate.Execute(EKeys::RightMouseButton);
    Fixture.Viewport->TestMouse=FVector2D(903,401);Release->ActionDelegate.Execute(EKeys::RightMouseButton);
    TestEqual(TEXT("A real short context click submits exactly one accepted command"),Accepted,1);
    const auto* Ordered=Session->GetCampaign()->FindShip(ShipId);
    TestTrue(TEXT("The actual short click creates a real navigation order"),Ordered&&Ordered->OrderKind==EPaxCampaignOrderKind::Navigate);
    const uint64 AfterClick=Session->GetCampaign()->StateHash();Release->ActionDelegate.Execute(EKeys::RightMouseButton);
    TestEqual(TEXT("A duplicate release cannot submit a second command"),Accepted,1);
    TestTrue(TEXT("A duplicate release leaves the navigation state unchanged"),Session->GetCampaign()->StateHash()==AfterClick);
    Press->ActionDelegate.Execute(EKeys::RightMouseButton);
    Fixture.ShowScreen(EPaxAppScreen::Research);
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);
    Release->ActionDelegate.Execute(EKeys::RightMouseButton);
    TestEqual(TEXT("A real screen change cancels a pending context click"),Accepted,1);
    // Locate a real opaque shell panel, then paint that panel under the cursor
    // without moving the hardware cursor. No private production state is set.
    Fixture.PaintAt(FVector2D::ZeroVector);UBorder* HoverPanel=nullptr;TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget:Widgets)
    {
        auto* Frame=Cast<UBorder>(Widget);if (!Frame||Frame->GetBrushColor().A<.01f||Frame->GetCachedGeometry().GetLocalSize().X<150||Frame->GetCachedGeometry().GetLocalSize().Y<200) {continue;}
        HoverPanel=Frame;break;
    }
    if (TestNotNull(TEXT("A real visible opaque inspector is available for hover testing"),HoverPanel))
    {
        const FVector2D Centre=HoverPanel->GetCachedGeometry().LocalToAbsolute(HoverPanel->GetCachedGeometry().GetLocalSize()*.5);
        Fixture.PaintAt(Cursor-Centre);TestTrue(TEXT("The actual inspector geometry contains the unchanged cursor"),HoverPanel->GetCachedGeometry().IsUnderLocation(FSlateApplication::Get().GetCursorPos()));
        Press->ActionDelegate.Execute(EKeys::RightMouseButton);Release->ActionDelegate.Execute(EKeys::RightMouseButton);
        TestEqual(TEXT("Right click starting over actual UI submits no order"),Accepted,1);
        Fixture.PaintAt(Cursor+FVector2D(5000,5000));Press->ActionDelegate.Execute(EKeys::RightMouseButton);
        Fixture.PaintAt(Cursor-Centre);Release->ActionDelegate.Execute(EKeys::RightMouseButton);
        TestEqual(TEXT("Right release over actual UI suppresses a pending world order"),Accepted,1);
    }
    Session->OnCampaignChanged.Remove(Counter);
    UWorld* TestWorld=Fixture.World;UGameViewportClient* PreviousViewport=Fixture.PreviousViewport;Fixture.Cleanup();
    TestTrue(TEXT("The temporary engine game viewport is restored"),GEngine->GameViewport==PreviousViewport);
    bool LeakedContext=false;for (const FWorldContext& Context:GEngine->GetWorldContexts()) {LeakedContext|=Context.World()==TestWorld;}
    TestFalse(TEXT("The isolated test world context is removed"),LeakedContext);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignTouchLifecycleTest,"Pax.Campaign.Input.ControllerTouchLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignTouchLifecycleTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("An isolated campaign has a real local controller"), Fixture.Initialize())) { return false; }
    auto* Controller = Fixture.Controller;
    auto* Session = Fixture.Session;
    auto* Shell = Controller->GetAppShell();
    if (!TestNotNull(TEXT("The campaign shell exists"), Shell)) { return false; }
    // This pin covers map touch, not the title/studio intro. Enter the campaign
    // workspace exactly as a player does before touching the map. Reduced motion
    // commits the pending intro switch immediately in this synchronous fixture.
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    Controller->RefreshCampaignPresentation();
    auto* Input = Controller->GetInputComponent();
    if (!TestNotNull(TEXT("The local controller owns its real input bindings"), Input)) { return false; }
    const FInputTouchBinding* Press = nullptr;
    const FInputTouchBinding* Move = nullptr;
    const FInputTouchBinding* Release = nullptr;
    for (const auto& Binding : Input->TouchBindings)
    {
        if (Binding.KeyEvent == IE_Pressed) { Press = &Binding; }
        if (Binding.KeyEvent == IE_Repeat) { Move = &Binding; }
        if (Binding.KeyEvent == IE_Released) { Release = &Binding; }
    }
    if (!TestNotNull(TEXT("Actual touch press is bound"), Press)
        || !TestNotNull(TEXT("Actual touch move is bound"), Move)
        || !TestNotNull(TEXT("Actual touch release is bound"), Release)) { return false; }

    TActorIterator<APaxGalaxyMapActor> MapIt(Fixture.World);
    TActorIterator<APaxGalaxyCameraRig> RigIt(Fixture.World);
    auto* Map = MapIt ? *MapIt : nullptr;
    auto* Orbit = RigIt ? RigIt->GetOrbitComponent() : nullptr;
    if (!TestNotNull(TEXT("The real campaign supplies the map"), Map)
        || !TestNotNull(TEXT("The real campaign supplies an orbit camera"), Orbit)) { return false; }
    int32 ShipId = 0;
    int32 Home = 0;
    for (const auto& Ship : Session->GetCampaign()->GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Session->GetPlayerEmpireId() && Ship.Hull > 0)
        {
            ShipId = Ship.Id;
            Home = Ship.SystemId;
            break;
        }
    }
    if (!TestTrue(TEXT("The campaign has a living ship to command"), ShipId > 0)) { return false; }
    Controller->SelectCampaignShips({ShipId});

    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.LocalPlayer->RayTarget = Map->FindStarPositionById(Home) + FVector(4500., -8500., 1400.);
    Orbit->Focus(Map->FindStarPositionById(Home), 12000.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    const FVector Center(960., 540., 1.);
    FVector2D Absolute;
    USlateBlueprintLibrary::ScreenToWidgetAbsolute(Controller, FVector2D(Center.X, Center.Y), Absolute);
    if (!TestFalse(TEXT("The touch target lies on the displayed map rather than a control"),
        Controller->GetAppShell()->IsPointerOverControls(Absolute))) { return false; }

    int32 Accepted = 0;
    const FDelegateHandle Counter = Session->OnCampaignChanged.AddLambda([&Accepted] { ++Accepted; });
    ON_SCOPE_EXIT { Session->OnCampaignChanged.Remove(Counter); };

    const uint64 Before = Session->GetCampaign()->StateHash();
    Press->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    FPlatformProcess::Sleep(.55f);
    FCoreDelegates::ApplicationWillDeactivateDelegate.Broadcast();
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Broadcast();
    FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Broadcast();
    FCoreDelegates::ApplicationHasReactivatedDelegate.Broadcast();
    Release->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    TestTrue(TEXT("A held touch from before backgrounding cannot submit a delayed order"),
        Accepted == 0 && Session->GetCampaign()->StateHash() == Before);

    FCoreDelegates::ApplicationWillDeactivateDelegate.Broadcast();
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Broadcast();
    FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Broadcast();
    Press->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    FPlatformProcess::Sleep(.55f);
    Release->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    FCoreDelegates::ApplicationHasReactivatedDelegate.Broadcast();
    TestTrue(TEXT("Returning to the foreground without reactivation still blocks a map gesture"),
        Accepted == 0 && Session->GetCampaign()->StateHash() == Before);

    const FVector Left = Center - FVector(85., 0., 0.);
    const FVector Right = Center + FVector(85., 0., 0.);
    const float StartDistance = Orbit->GetDistance();
    Press->TouchDelegate.Execute(ETouchIndex::Touch1, Left);
    Press->TouchDelegate.Execute(ETouchIndex::Touch2, Right);
    Move->TouchDelegate.Execute(ETouchIndex::Touch2, Right + FVector(15., 0., 0.));
    Move->TouchDelegate.Execute(ETouchIndex::Touch2, Right + FVector(45., 0., 0.));
    const float PinchedDistance = Orbit->GetDistance();
    TestTrue(TEXT("A fresh live two-finger gesture actually zooms"), PinchedDistance < StartDistance);
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Broadcast();
    FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Broadcast();
    Move->TouchDelegate.Execute(ETouchIndex::Touch2, Right + FVector(90., 0., 0.));
    Release->TouchDelegate.Execute(ETouchIndex::Touch1, Left);
    Release->TouchDelegate.Execute(ETouchIndex::Touch2, Right);
    TestTrue(TEXT("Moving either old finger after resume cannot continue zooming or order"),
        FMath::IsNearlyEqual(Orbit->GetDistance(), PinchedDistance) && Accepted == 0
        && Session->GetCampaign()->StateHash() == Before);

    Press->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    FPlatformProcess::Sleep(.55f);
    Release->TouchDelegate.Execute(ETouchIndex::Touch1, Center);
    TestEqual(TEXT("A new held touch after resume submits one command"), Accepted, 1);
    const auto* Ordered = Session->GetCampaign()->FindShip(ShipId);
    TestTrue(TEXT("The valid fresh gesture issued navigation through the real campaign"),
        Ordered && Ordered->OrderKind == EPaxCampaignOrderKind::Navigate);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerBattleTouchDeselectTest,"Pax.Campaign.Input.BattleTouchDeselect",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxControllerBattleTouchDeselectTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("The test starts the real local campaign controller"), Fixture.Initialize())) { return false; }
    auto* Controller = Fixture.Controller;
    auto* Session = Fixture.Session;
    auto* Shell = Controller->GetAppShell();
    const auto& Domain = *Session->GetCampaign();
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    const int32 Player = Session->GetPlayerEmpireId();

    const FPaxCampaignShip* Own = nullptr;
    FPaxCampaignShip* Opponent = nullptr;
    for (auto& Ship : State.Ships)
    {
        if (Ship.Hull <= 0) { continue; }
        if (!Opponent && Domain.IsHostile(Player, Ship.OwnerEmpireId)) { Opponent = &Ship; }
        if (!Own && Ship.OwnerEmpireId == Player)
        {
            const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
            if (Design && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0) { Own = &Ship; }
        }
    }
    if (!TestTrue(TEXT("The campaign supplies a living armed ship and a hostile opponent"), Own && Opponent)) { return false; }
    const int32 ShipId = Own->Id;
    // Arrange contact with a starter ship and let the usual tick create the battle.
    Opponent->SystemId = Own->SystemId;
    Session->SetAuthorityPause(false);
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    Session->SetAuthorityPause(true);
    const auto* Ship = Domain.FindShip(ShipId);
    const auto* Battle = Ship ? Domain.FindBattle(Ship->BattleId) : nullptr;
    if (!TestTrue(TEXT("Production detection starts an active battle with the selected hull available"),
        Battle && Battle->bActive && !Ship->bRetreating)) { return false; }

    Fixture.ShowScreen(EPaxAppScreen::Battle);
    auto* Visuals = Cast<APaxCampaignVisualsActor>(Controller->GetViewTarget());
    if (!TestTrue(TEXT("The live battle camera and campaign order input are active"),
        Visuals && Visuals->GetBattleCamera()->IsActive() && Shell->AllowsOrderInput()
        && !Shell->AllowsMapInput() && Shell->GetSelectedBattleId() == Battle->Id)) { return false; }

    const FInputTouchBinding* Press = nullptr;
    const FInputTouchBinding* Release = nullptr;
    auto* Input = Controller->GetInputComponent();
    if (!TestNotNull(TEXT("The local controller has its production input bindings"), Input)) { return false; }
    for (const auto& Binding : Input->TouchBindings)
    {
        if (Binding.KeyEvent == IE_Pressed) { Press = &Binding; }
        if (Binding.KeyEvent == IE_Released) { Release = &Binding; }
    }
    if (!TestNotNull(TEXT("Touch press is bound"), Press) || !TestNotNull(TEXT("Touch release is bound"), Release)) { return false; }

    FVector OwnWorld;
    if (!TestTrue(TEXT("The own participant has visible 3D geometry"), Visuals->GetShipWorldPosition(ShipId, OwnWorld))) { return false; }
    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.LocalPlayer->RayTarget = OwnWorld;
    Fixture.PaintAt(FVector2D::ZeroVector);
    FVector2D OwnPixel = FVector2D::ZeroVector, EmptyPixel = FVector2D::ZeroVector;
    if (!TestTrue(TEXT("The hull and the free battle plane project into the fixture viewport"),
        Controller->ProjectWorldLocationToScreen(OwnWorld, OwnPixel, true)
        && Controller->ProjectWorldLocationToScreen(OwnWorld + FVector(0., -6200., 0.), EmptyPixel, true)
        && EmptyPixel.X > 100. && EmptyPixel.X < 1550. && EmptyPixel.Y > 90. && EmptyPixel.Y < 980.)) { return false; }
    for (const FVector2D& Pixel : {OwnPixel, EmptyPixel})
    {
        FVector2D Absolute;
        USlateBlueprintLibrary::ScreenToWidgetAbsolute(Controller, Pixel, Absolute);
        if (!TestFalse(TEXT("The touch point is outside the interactive HUD"), Shell->IsPointerOverControls(Absolute))) { return false; }
    }
    FVector RayOrigin, RayDirection;
    if (!TestTrue(TEXT("The empty tap deprojects into the live battle"), Controller->DeprojectScreenPositionToWorld(
        EmptyPixel.X, EmptyPixel.Y, RayOrigin, RayDirection))) { return false; }
    FHitResult Hit;
    FCollisionQueryParams Query;
    Query.bTraceComplex = true;
    if (!TestFalse(TEXT("The empty tap ray misses all selectable geometry"), Fixture.World->LineTraceSingleByChannel(
        Hit, RayOrigin, RayOrigin + RayDirection.GetSafeNormal() * 500000., ECC_Visibility, Query))) { return false; }
    for (const auto& Participant : Domain.GetState().Ships)
    {
        FVector Position;
        FVector2D Pixel;
        if (Visuals->GetShipWorldPosition(Participant.Id, Position) && Controller->ProjectWorldLocationToScreen(Position, Pixel, true)
            && !TestTrue(TEXT("The empty tap lies outside every ship's fallback hit radius"), FVector2D::DistSquared(EmptyPixel, Pixel) > 14. * 14.))
        { return false; }
    }

    const auto Tap = [Press, Release](const FVector2D& Pixel)
    {
        const FVector Location(Pixel.X, Pixel.Y, 1.);
        Press->TouchDelegate.Execute(ETouchIndex::Touch1, Location);
        Release->TouchDelegate.Execute(ETouchIndex::Touch1, Location);
    };
    Controller->SelectCampaignShips({});
    const uint64 Before = Domain.StateHash();
    Tap(OwnPixel);
    if (!TestTrue(TEXT("A short own-hull tap selects exactly that participant"), Controller->GetCampaignSelectedShips() == TArray<int32>{ShipId}))
    { return false; }
    Fixture.PaintAt(FVector2D::ZeroVector);
    FVector2D EmptyAbsolute;
    USlateBlueprintLibrary::ScreenToWidgetAbsolute(Controller, EmptyPixel, EmptyAbsolute);
    if (!TestFalse(TEXT("The empty tap remains outside the HUD after selection"), Shell->IsPointerOverControls(EmptyAbsolute)))
    { return false; }
    Tap(EmptyPixel);
    TestTrue(TEXT("A short tap on empty battle space clears the current ship selection"), Controller->GetCampaignSelectedShips().IsEmpty());
    TestEqual(TEXT("The two selection taps issue no simulation commands"), Domain.StateHash(), Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleCameraViewRecoveryTest,"Pax.Campaign.Input.BattleCameraViewRecovery",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxBattleCameraViewRecoveryTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true,true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    const auto& Domain=*Session->GetCampaign();auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());
    const FPaxCampaignShip* Own=nullptr;FPaxCampaignShip* Opponent=nullptr;
    for(auto& Ship:State.Ships)
    {
        const auto* Design=Domain.FindDesign(Ship.DesignId,Ship.DesignRevision);
        if(Ship.Hull<=0||!Design||Domain.GetDesignWeaponProfile(*Design).WeaponCount<=0)continue;
        if(Ship.OwnerEmpireId==Session->GetPlayerEmpireId())Own=&Ship;
        else if(Domain.IsHostile(Session->GetPlayerEmpireId(),Ship.OwnerEmpireId))Opponent=&Ship;
    }
    if(!Own||!Opponent)return false;
    Opponent->SystemId=Own->SystemId;Opponent->LocalX=Own->LocalX;Opponent->LocalY=Own->LocalY;
    Session->SetAuthorityPause(false);Session->AdvanceForTesting(FPaxCampaign::TickSeconds);Session->SetAuthorityPause(true);
    Own=Domain.FindShip(Own->Id);
    if(!TestTrue(TEXT("Normal detection creates an actual active battle in the free-travel profile"),Own&&Own->BattleId>0))return false;
    Fixture.ShowScreen(EPaxAppScreen::Battle);PC->RefreshCampaignPresentation();
    auto* Visuals=Cast<APaxCampaignVisualsActor>(PC->GetViewTarget());
    if(!TestTrue(TEXT("The real controller initially owns the active battle lens"),Visuals&&Visuals->GetBattleCamera()->IsActive()))return false;
    const uint64 Before=Domain.StateHash();
    // This is the same renderer cut used by the live spectator's CPU switch.
    // Its deferred screen transition has not yet committed at this boundary.
    Visuals->SetBattleView(0);
    PC->RefreshCampaignPresentation();
    TestTrue(TEXT("A still-selected battle reacquires its camera after a renderer cut, even when the controller's cached ID did not change"),
        Shell->GetScreen()==EPaxAppScreen::Battle&&PC->GetViewTarget()==Visuals&&Visuals->GetBattleCamera()->IsActive());
    TestEqual(TEXT("Restoring the presentation lens never issues a campaign command"),Domain.StateHash(),Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleEscortOrdersTest, "Pax.Campaign.Input.BattleEscortOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleEscortOrdersTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("The normal campaign controller is available"), Fixture.Initialize())) { return false; }
    auto* PC = Fixture.Controller;
    auto* Session = Fixture.Session;
    auto* Shell = PC->GetAppShell();

    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.FreeTravelVersion = Setup.RangeTacticsVersion = 1;
    Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.SalvageVersion = Setup.EscortVersion = 1;
    if (!TestTrue(TEXT("Escort campaign starts with live tactical combat enabled"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    if (!Session->SetEmpireAIForTesting(0, false) || !Session->SetEmpireAIForTesting(1, false)) { return false; }

    auto& Domain = const_cast<FPaxCampaign&>(*Session->GetCampaign());
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    const int32 Player = Session->GetPlayerEmpireId();
    auto Own = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    {
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        return Ship.OwnerEmpireId == Player && Ship.Hull > 0 && Design && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0;
    });
    auto Opponent = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const FPaxCampaignShip& Ship)
    { return Ship.Hull > 0 && Domain.IsHostile(Player, Ship.OwnerEmpireId); });
    if (!TestTrue(TEXT("Real starter ships on each side"), Own != State.Ships.end() && Opponent != State.Ships.end())) { return false; }

    // Equip the escort through the real design rules. The protected ship is an ordinary starter hull.
    constexpr int32 PointDefenseTech = 1147;
    auto& Empire = const_cast<FPaxCampaignEmpire&>(*Domain.FindEmpire(Player));
    const auto Grant = [&](const auto& Self, int32 Id) -> bool
    {
        if (Domain.HasTech(Player, Id)) { return true; }
        const auto* Tech = FPaxResearchCatalog::Tech(Id);
        if (!Tech) { return false; }
        for (int32 Required : Tech->Prerequisites) { if (!Self(Self, Required)) { return false; } }
        Empire.CompletedTechIds.push_back(Id);
        Domain.InvalidateDerivedStats();
        return true;
    };
    if (!TestTrue(TEXT("The actual point-defense technology tree is available"), Grant(Grant, PointDefenseTech))) { return false; }
    const int32 Hull = Domain.FindDesign(Own->DesignId, Own->DesignRevision)->HullId;
    const auto Fitted = Domain.DoDesign(Player, "Geleit-Test", Hull, 11071, {20000 + PointDefenseTech});
    if (!TestTrue(UTF8_TO_TCHAR(Fitted.Message.c_str()), Fitted.Ok())) { return false; }
    auto Protected = *Own;
    Protected.Id = State.NextShipId++;
    Protected.CooldownTicks = 100;
    const int32 EscortId = Own->Id, ProtectedId = Protected.Id, EnemyId = Opponent->Id;
    Own->DesignId = Fitted.EntityId;
    Own->DesignRevision = Fitted.Revision;
    const auto* FittedDesign = Domain.FindDesign(Fitted.EntityId, Fitted.Revision);
    if (!TestNotNull(TEXT("The fitted escort design exists"), FittedDesign)) { return false; }
    Own->Hull = Own->MaxHull = Domain.GetDesignHull(*FittedDesign);
    Own->Shield = Own->MaxShield = Domain.GetDesignShield(*FittedDesign);
    Own->CooldownTicks = Opponent->CooldownTicks = 100;
    Opponent->SystemId = Own->SystemId;
    State.Ships.push_back(Protected);
    Session->SetAuthorityPause(false);
    Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    Session->SetAuthorityPause(true);
    const auto* Battle = Domain.FindBattle(Domain.FindShip(EscortId)->BattleId);
    if (!TestTrue(TEXT("The normal simulation opened a battle containing both selectable allies"), Battle && Battle->bActive
        && Domain.FindShip(ProtectedId)->BattleId == Battle->Id && Domain.FindShip(EnemyId)->BattleId == Battle->Id)) { return false; }
    const int32 BattleId = Battle->Id;
    Shell->ShowScreen(EPaxAppScreen::Battle);
    Fixture.FinishScreenSwitch();
    auto* Visuals = Cast<APaxCampaignVisualsActor>(PC->GetViewTarget());
    if (!TestTrue(TEXT("The real battle camera and order input are active"), Visuals && Shell->AllowsOrderInput()
        && Shell->GetSelectedBattleId() == BattleId)) { return false; }

    auto* Input = PC->GetInputComponent();
    if (!TestNotNull(TEXT("The real campaign input bindings exist"), Input)) { return false; }
    FInputActionBinding *SelectPress = nullptr, *SelectRelease = nullptr, *OrderPress = nullptr, *OrderRelease = nullptr;
    for (int32 Index = 0; Index < Input->GetNumActionBindings(); ++Index)
    {
        auto& Binding = Input->GetActionBinding(Index);
        if (Binding.GetActionName() == TEXT("PaxSelect"))
        {
            if (Binding.KeyEvent == IE_Pressed) { SelectPress = &Binding; }
            if (Binding.KeyEvent == IE_Released) { SelectRelease = &Binding; }
        }
        if (Binding.GetActionName() == TEXT("PaxOrbitHold"))
        {
            if (Binding.KeyEvent == IE_Pressed) { OrderPress = &Binding; }
            if (Binding.KeyEvent == IE_Released) { OrderRelease = &Binding; }
        }
    }
    if (!TestTrue(TEXT("Left selection and right order actions are both bound"), SelectPress && SelectRelease && OrderPress && OrderRelease)) { return false; }
    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    // Preserve the real cursor. Paint the virtual test window away from it so it cannot hit an interactive panel.
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos() + FVector2D(5000, 5000));
    const auto ClickWorld = [&](const FVector& WorldPoint, bool bOrder)
    {
        Fixture.LocalPlayer->RayTarget = WorldPoint;
        Fixture.Viewport->TestMouse = FVector2D(960, 540);
        const FKey Key = bOrder ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
        (bOrder ? OrderPress : SelectPress)->ActionDelegate.Execute(Key);
        (bOrder ? OrderRelease : SelectRelease)->ActionDelegate.Execute(Key);
    };
    FVector EscortWorld, ProtectedWorld, EnemyWorld;
    if (!TestTrue(TEXT("All three battle participants have visible hulls"), Visuals->GetShipWorldPosition(EscortId, EscortWorld)
        && Visuals->GetShipWorldPosition(ProtectedId, ProtectedWorld) && Visuals->GetShipWorldPosition(EnemyId, EnemyWorld))) { return false; }
    const auto Action = [&](int32 Target) -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (auto* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == TEXT("EscortShip") && Button->Id == Target) { return Button; }
        }
        return nullptr;
    };

    PC->SelectCampaignShips({EscortId, ProtectedId});
    const auto Geometry = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
    Shell->NativeTick(Geometry, .6f);
    TestNull(TEXT("Multiple selected units do not expose a group escort action"), Action(ProtectedId));
    const auto BeforeSelection = Domain.StateHash();
    ClickWorld(EscortWorld, false);
    if (!TestTrue(TEXT("LMB on the equipped hull selects only that unit without placing an order"),
        PC->GetCampaignSelectedShips() == TArray<int32>{EscortId} && BeforeSelection == Domain.StateHash())) { return false; }
    Shell->NativeTick(Geometry, .6f);
    TestNull(TEXT("Self-escort is absent"), Action(EscortId));
    TestNull(TEXT("Hostile hulls never receive escort actions"), Action(EnemyId));
    FPaxCampaignCommand Available;
    Available.Kind = EPaxCampaignCommandKind::EscortShip;
    Available.EmpireId = Player;
    Available.ShipId = EscortId;
    Available.TargetShipId = ProtectedId;
    Available.DefinitionId = BattleId;
    const auto Allow = Domain.CanCommand(Available);
    if (!TestTrue(UTF8_TO_TCHAR(Allow.Message.c_str()), Allow.Ok())) { return false; }
    auto* Give = Action(ProtectedId);
    if (!TestTrue(TEXT("The eligible ally has an explicit enabled escort button"), Give && Give->GetIsEnabled())) { return false; }
    Give->OnClicked.Broadcast();
    TestEqual(TEXT("The button sets the exact ally as the source's own escort assignment"), Domain.FindShip(EscortId)->EscortTargetShipId, ProtectedId);
    TestTrue(TEXT("Giving escort leaves the escorting ship selected"), PC->GetCampaignSelectedShips() == TArray<int32>{EscortId});
    auto* Cancel = Action(0);
    if (!TestTrue(TEXT("The fixed order block shows an enabled cancellation action"), Cancel && Cancel->GetIsEnabled())) { return false; }
    for (const UWidget* Parent = Cancel->GetParent(); Parent; Parent = Parent->GetParent())
    { TestFalse(TEXT("Cancellation remains outside the scrollable roster"), Parent->IsA<UScrollBox>()); }
    Cancel->OnClicked.Broadcast();
    TestEqual(TEXT("Cancel clears only the selected escort order"), Domain.FindShip(EscortId)->EscortTargetShipId, 0);
    Give = Action(ProtectedId);
    if (!TestNotNull(TEXT("Escort can be assigned again after a cancellation"), Give)) { return false; }
    Give->OnClicked.Broadcast();

    ClickWorld(ProtectedWorld, false);
    if (!TestTrue(TEXT("LMB on the protected hull still selects it independently"), PC->GetCampaignSelectedShips() == TArray<int32>{ProtectedId})) { return false; }
    Shell->NativeTick(Geometry, .6f);
    TestNull(TEXT("A normal armed ship without point defense gains no new escort action"), Action(EscortId));
    ClickWorld(ProtectedWorld + FVector(0., 6200., 0.), true);
    TestTrue(TEXT("RMB moves the protected hull independently while its escort remains assigned"),
        Domain.FindShip(ProtectedId)->bManualBattleMove && !Domain.FindShip(EscortId)->bManualBattleMove
        && Domain.FindShip(EscortId)->EscortTargetShipId == ProtectedId);
    ClickWorld(EnemyWorld, true);
    TestEqual(TEXT("Enemy RMB still sets the selected normal ship's attack target"), Domain.FindShip(ProtectedId)->AttackTargetShipId, EnemyId);
    TestEqual(TEXT("The other ship's escort survives its ally's independent attack"), Domain.FindShip(EscortId)->EscortTargetShipId, ProtectedId);

    ClickWorld(EscortWorld, false);
    if (!TestTrue(TEXT("LMB can independently reselect the escort"), PC->GetCampaignSelectedShips() == TArray<int32>{EscortId})) { return false; }
    ClickWorld(EscortWorld + FVector(0., -6200., 0.), true);
    TestTrue(TEXT("RMB in free battle space sets a manual move and overrides only the selected escort"),
        Domain.FindShip(EscortId)->bManualBattleMove && Domain.FindShip(EscortId)->EscortTargetShipId == 0);
    TestEqual(TEXT("The ally's earlier attack remains in force"), Domain.FindShip(ProtectedId)->AttackTargetShipId, EnemyId);

    auto* Gamepad = Fixture.Instance->GetSubsystem<UPaxGamepadSubsystem>();
    if (!TestNotNull(TEXT("The campaign viewport has the device router"), Gamepad)) { return false; }
    const auto PressPad = [&](FKey Key, int32 DeviceNumber)
    {
        const FKeyEvent Event(Key, FModifierKeysState(), FInputDeviceId::CreateFromInternalId(DeviceNumber),
            false, 0, 0, TOptional<int32>(0));
        const int32 Seat = Gamepad->RouteButtonEvent(Event, true);
        const bool bHandled = Seat > 0 && PC->HandleGamepadButton(Event, true, Seat);
        const int32 ReleaseSeat = Gamepad->RouteButtonEvent(Event, false);
        if (ReleaseSeat > 0) { PC->HandleGamepadButton(Event, false, ReleaseSeat); }
        return bHandled;
    };

    PC->SelectCampaignShips({});
    Fixture.LocalPlayer->RayTarget = ProtectedWorld;
    if (!TestTrue(TEXT("Y enters map control and A selects the visible friendly ship"),
        PressPad(EKeys::Gamepad_FaceButton_Top, 801) && PressPad(EKeys::Gamepad_FaceButton_Bottom, 801)
        && PC->GetCampaignSelectedShips() == TArray<int32>{ProtectedId})) { return false; }
    const auto BeforePadMovement = Domain.StateHash();
    Fixture.LocalPlayer->RayTarget = ProtectedWorld + FVector(0., 6200., 0.);
    TestTrue(TEXT("X from a second device orders movement of the selected ship in the shared empire"),
        PressPad(EKeys::Gamepad_FaceButton_Left, 802) && Domain.StateHash() != BeforePadMovement
        && Domain.FindShip(ProtectedId)->bManualBattleMove && Domain.FindShip(ProtectedId)->AttackTargetShipId == 0);
    TestTrue(TEXT("The other ship retains its separate movement order"),
        Domain.FindShip(EscortId)->bManualBattleMove && Domain.FindShip(EscortId)->EscortTargetShipId == 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerFleetGlyphMarqueeIntegration,"Pax.Campaign.Input.ControllerFleetGlyphMarquee",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxControllerFleetGlyphMarqueeIntegration::RunTest(const FString& Parameters)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("Isolated fleet-selection world uses the actual campaign controller"),Fixture.Initialize())) {return false;}
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Input=PC->GetInputComponent();
    if (!TestNotNull(TEXT("Actual LMB input component"),Input)) {return false;}
    FInputActionBinding* Press=nullptr;FInputActionBinding* Release=nullptr;
    for (int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);if (Binding.GetActionName()!=TEXT("PaxSelect")) {continue;}
        if (Binding.KeyEvent==IE_Pressed) {Press=&Binding;}if (Binding.KeyEvent==IE_Released) {Release=&Binding;}
    }
    if (!TestNotNull(TEXT("Actual LMB pressed action is bound"),Press)||!TestNotNull(TEXT("Actual LMB released action is bound"),Release)) {return false;}
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;APaxFleetGlyphsActor* Glyphs=nullptr;
    for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It) {Map=*It;break;}
    for (TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It) {Rig=*It;break;}
    for (TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It) {Visuals=*It;break;}
    for (TActorIterator<APaxFleetGlyphsActor> It(Fixture.World);It;++It) {Glyphs=*It;break;}
    if (!TestNotNull(TEXT("Actual campaign map"),Map)||!TestNotNull(TEXT("Actual camera rig"),Rig)
        ||!TestNotNull(TEXT("Actual ship visuals"),Visuals)||!TestNotNull(TEXT("Actual controller-owned fleet glyphs"),Glyphs)) {return false;}
    TArray<int32> OwnShips;int32 HomeSystem=0;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {if (Ship.OwnerEmpireId==Session->GetPlayerEmpireId()&&Ship.Hull>0) {OwnShips.Add(Ship.Id);HomeSystem=Ship.SystemId;}}
    OwnShips.Sort();if (!TestEqual(TEXT("Two real starter ships exercise one location cohort"),OwnShips.Num(),2)) {return false;}
    for (int32 Index=0;Index<OwnShips.Num();++Index)
    {
        FPaxCampaignCommand Navigate;Navigate.Kind=EPaxCampaignCommandKind::Navigate;Navigate.EmpireId=Session->GetPlayerEmpireId();
        Navigate.ShipId=OwnShips[Index];Navigate.DestinationSystemId=HomeSystem;Navigate.X=Index?10000:-10000;Navigate.Y=0;
        if (!TestTrue(TEXT("Real navigation separates the own ships within the same system"),Session->SubmitCommand(Navigate))) {return false;}
    }
    Session->SetAuthorityPause(false);Session->AdvanceForTesting(120.);Session->SetAuthorityPause(true);
    for (int32 Index=0;Index<OwnShips.Num();++Index)
    {
        const auto* Ship=Session->GetCampaign()->FindShip(OwnShips[Index]);
        if (!TestTrue(TEXT("Real simulation completed the local journey without transit or combat"),Ship&&Ship->LocalX==(Index?10000:-10000)
            &&Ship->LocalY==0&&Ship->SystemId==HomeSystem&&Ship->TransitTicks==0&&Ship->BattleId==0)) {return false;}
    }
    FPaxCampaignCommand Assign;Assign.Kind=EPaxCampaignCommandKind::FleetAssign;Assign.EmpireId=Session->GetPlayerEmpireId();Assign.DefinitionId=4;
    for (int32 Id:OwnShips) {Assign.ShipIds.push_back(Id);}
    if (!TestTrue(TEXT("Authority assigns the actual separated ships to fleet four"),Session->SubmitCommand(Assign))) {return false;}
    PC->GetAppShell()->SelectSystem(HomeSystem);Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(HomeSystem),12500);
    Map->UpdateSystemDetail(HomeSystem,12500);Glyphs->SetOverviewVisible(false);Glyphs->SetSystemVisible(true);Glyphs->RefreshState();
    FVector GlyphWorld;
    if (!TestTrue(TEXT("The real local fleet cohort has a visible glyph"),Glyphs->GetGlyphWorldLocation(Session->GetPlayerEmpireId(),4,HomeSystem,GlyphWorld))) {return false;}
    // Put the camera between the negative-X member and the mean, looking +X.
    // This is an ordinary perspective view, not a fabricated projection result.
    Fixture.LocalPlayer->RayTarget=GlyphWorld;Fixture.LocalPlayer->ProjectionOffset=FVector(-500,0,0);Fixture.LocalPlayer->ProjectionRotation=FRotator::ZeroRotator;
    auto* Camera=Rig->GetCameraComponent();Camera->SetWorldLocation(GlyphWorld+Fixture.LocalPlayer->ProjectionOffset);
    Camera->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);Camera->SetFieldOfView(60.f);Glyphs->RefreshState();
    FVector2D GlyphPixel;
    if (!TestTrue(TEXT("The fleet mean is genuinely projectable inside the viewport"),PC->ProjectWorldLocationToScreen(GlyphWorld,GlyphPixel,true)
        &&GlyphPixel.X>40&&GlyphPixel.X<1880&&GlyphPixel.Y>40&&GlyphPixel.Y<1040)) {return false;}
    for (int32 Index=0;Index<OwnShips.Num();++Index)
    {
        FBox Bounds;
        if (!TestTrue(TEXT("Both actual ships retain valid hull geometry"),Visuals->GetShipWorldBounds(OwnShips[Index],Bounds)&&Bounds.IsValid)) {return false;}
        int32 ProjectedCorners=0;
        for (int32 Corner=0;Corner<8;++Corner)
        {
            FVector2D Pixel;const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
            if (PC->ProjectWorldLocationToScreen(Point,Pixel,true)) {++ProjectedCorners;}
        }
        if (Index==0) {TestEqual(TEXT("One real member is entirely behind the camera with no projectable hull corner"),ProjectedCorners,0);}
        else {TestTrue(TEXT("The other real member has forward-facing projectable hull corners"),ProjectedCorners>0);}
    }
    const FVector2D Cursor=FSlateApplication::Get().GetCursorPos();Fixture.PaintAt(Cursor+FVector2D(5000,5000));
    const uint64 BeforeSelection=Session->GetCampaign()->StateHash();PC->SelectCampaignShips({});
    Fixture.Viewport->TestMouse=GlyphPixel;Press->ActionDelegate.Execute(EKeys::LeftMouseButton);Release->ActionDelegate.Execute(EKeys::LeftMouseButton);
    TestTrue(TEXT("A real LMB click on the visible diamond selects both members"),PC->GetCampaignSelectedShips()==OwnShips);
    PC->SelectCampaignShips({});
    Fixture.Viewport->TestMouse=GlyphPixel-FVector2D(22,22);Press->ActionDelegate.Execute(EKeys::LeftMouseButton);
    Fixture.Viewport->TestMouse=GlyphPixel+FVector2D(22,22);Release->ActionDelegate.Execute(EKeys::LeftMouseButton);
    TestEqual(TEXT("A real marquee enclosing the visible cohort selects both members even when one hull is behind the camera"),PC->GetCampaignSelectedShips().Num(),OwnShips.Num());
    TestTrue(TEXT("Marquee and diamond click select the same exact actual cohort"),PC->GetCampaignSelectedShips()==OwnShips);
    TestTrue(TEXT("Fleet selection never changes authoritative campaign state"),Session->GetCampaign()->StateHash()==BeforeSelection);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCompactHitRegionsIntegration,"Pax.Campaign.Input.CompactHitRegions",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCompactHitRegionsIntegration::RunTest(const FString& Parameters)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize()){return false;}
    auto* Shell=Fixture.Controller->GetAppShell();Shell->SetInspectorExpanded(false);Fixture.PaintAt(FVector2D::ZeroVector);
    TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);UPaxShellActionButton* Navigation=nullptr;
    for(auto* Widget:Widgets)
    {auto* Button=Cast<UPaxShellActionButton>(Widget);if(Button&&Button->Action==TEXT("Route")&&Button->Id==static_cast<int32>(EPaxAppScreen::Research)){Navigation=Button;break;}}
    if(!TestNotNull(TEXT("Actual compact navigation target"),Navigation)){return false;}
    const auto& Geometry=Navigation->GetCachedGeometry();const FVector2D ButtonCenter=Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5);
    TestTrue(TEXT("Actual painted icon button blocks world commands"),Geometry.GetLocalSize().X>0&&Shell->IsPointerOverControls(ButtonCenter));
    TestFalse(TEXT("The painted free map centre allows world commands"),Shell->IsPointerOverControls(FVector2D(960,540)));
    Shell->SetInspectorExpanded(true);Fixture.PaintAt(FVector2D::ZeroVector);
    auto* Inspector=Shell->WidgetTree->FindWidget(TEXT("CampaignInspector"));if(!TestNotNull(TEXT("Actual context drawer"),Inspector)){return false;}
    const auto& InspectorGeometry=Inspector->GetCachedGeometry();const FVector2D InspectorCenter=InspectorGeometry.LocalToAbsolute(InspectorGeometry.GetLocalSize()*.5);
    TestTrue(TEXT("Opened painted inspector has a bounded width"),InspectorGeometry.GetLocalSize().X>=250&&InspectorGeometry.GetLocalSize().X<=300);
    TestTrue(TEXT("Opened inspector blocks commands across its actual rectangle"),Shell->IsPointerOverControls(InspectorCenter));
    Shell->SetInspectorExpanded(false);Fixture.FinishScreenSwitch();Fixture.PaintAt(FVector2D::ZeroVector);
    TestFalse(TEXT("Collapsed inspector returns its former rectangle to the world"),Shell->IsPointerOverControls(InspectorCenter));
    Fixture.ShowScreen(EPaxAppScreen::Title);Widgets.Reset();Shell->WidgetTree->GetAllWidgets(Widgets);
    for(auto* Widget:Widgets)
    {auto* Button=Cast<UPaxShellActionButton>(Widget);if(Button&&Button->Action==TEXT("AskQuit")){Button->OnClicked.Broadcast();break;}}
    Fixture.PaintAt(FVector2D::ZeroVector);auto* Modal=Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation"));
    TestTrue(TEXT("Actual quit action opens its confirmation"),Modal&&Modal->GetVisibility()!=ESlateVisibility::Collapsed);
    TestTrue(TEXT("An open modal blocks world input outside the modal too"),Shell->IsPointerOverControls(FVector2D(960,540)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerFleetHotkeyContextIntegration,"Pax.Campaign.Input.ControllerFleetHotkeyContext",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxControllerFleetHotkeyContextIntegration::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("Fleet hotkey context uses the actual local campaign controller"),Fixture.Initialize())) {return false;}
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;
    if (!TestNotNull(TEXT("Real player input"),PC->PlayerInput.Get())||!TestNotNull(TEXT("Real controller input stack"),PC->GetInputComponent())) {return false;}
    TArray<int32> OwnShips;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
        if (Ship.OwnerEmpireId==Session->GetPlayerEmpireId()&&Ship.Hull>0) {OwnShips.Add(Ship.Id);}
    OwnShips.Sort();if (!TestEqual(TEXT("The context fixture selects two actual own starter ships"),OwnShips.Num(),2)) {return false;}
    auto Tap=[PC](const FKey& Digit,bool bAssign)
    {
        auto Key=[PC](const FKey& Value,EInputEvent Event)
            {PC->PlayerInput->InputKey(FInputKeyEventArgs::CreateSimulated(Value,Event,Event==IE_Released?0.f:1.f));};
        if (bAssign) {Key(EKeys::LeftControl,IE_Pressed);}
        Key(Digit,IE_Pressed);Key(Digit,IE_Released);
        if (bAssign) {Key(EKeys::LeftControl,IE_Released);}
        TArray<UInputComponent*> Stack;Stack.Add(PC->GetInputComponent());PC->PlayerInput->ProcessInputStack(Stack,1.f/60.f,false);
    };
    FSlateApplication::Get().ClearKeyboardFocus();Fixture.ShowScreen(EPaxAppScreen::Galaxy);PC->SelectCampaignShips(OwnShips);
    Tap(EKeys::One,true);
    const auto* FleetOne=Session->GetCampaign()->GetFleet(Session->GetPlayerEmpireId(),1);
    TestTrue(TEXT("Fast real Ctrl+1 assigns both selected ships in the galaxy"),FleetOne&&FleetOne->ShipIds.size()==2
        &&FleetOne->ShipIds[0]==OwnShips[0]&&FleetOne->ShipIds[1]==OwnShips[1]);
    for (const auto Screen:{EPaxAppScreen::Research,EPaxAppScreen::Shipyard})
    {
        Fixture.ShowScreen(Screen);const uint64 Before=Session->GetCampaign()->StateHash();
        Tap(Screen==EPaxAppScreen::Research?EKeys::Two:EKeys::Three,true);
        TestTrue(TEXT("Research and shipyard consume no fleet command"),Session->GetCampaign()->StateHash()==Before);
    }
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);PC->SelectCampaignShips(OwnShips);
    TSharedRef<SEditableText> Edit=SNew(SEditableText).Text(FText::FromString(TEXT("Research search field")));
    Fixture.Window->SetContent(Edit);Fixture.Window->SlatePrepass(1.f);
    FSlateApplication::Get().SetKeyboardFocus(Edit,EFocusCause::SetDirectly);
    if (!TestTrue(TEXT("An actual Slate editable widget owns keyboard focus"),Edit->HasKeyboardFocus())) {return false;}
    const uint64 BeforeTyping=Session->GetCampaign()->StateHash();Tap(EKeys::Four,true);
    TestTrue(TEXT("Ctrl+digit while editing cannot assign a fleet"),Session->GetCampaign()->StateHash()==BeforeTyping);
    PC->SelectCampaignShips({});Tap(EKeys::One,false);
    TestEqual(TEXT("Plain digit while editing cannot recall a fleet"),PC->GetCampaignSelectedShips().Num(),0);
    FSlateApplication::Get().ClearKeyboardFocus();Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    PC->SelectCampaignShips(OwnShips);Tap(EKeys::Five,true);
    const auto* FleetFive=Session->GetCampaign()->GetFleet(Session->GetPlayerEmpireId(),5);
    TestTrue(TEXT("Leaving the text field restores fresh assignment without replaying blocked keys"),FleetFive&&FleetFive->ShipIds.size()==2
        &&FleetFive->ShipIds[0]==OwnShips[0]&&FleetFive->ShipIds[1]==OwnShips[1]);
    TestTrue(TEXT("A blocked text-field press never appears later as fleet four"),Session->GetCampaign()->GetFleet(Session->GetPlayerEmpireId(),4)==nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxControllerFrontEndVisibilityIntegration,"Pax.Campaign.FrontEnd.ControllerVisibility",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxControllerFrontEndVisibilityIntegration::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("Front-end visibility uses a real local campaign"),Fixture.Initialize())) {return false;}
    auto* PC=Fixture.Controller;auto* Shell=PC->GetAppShell();auto* Session=Fixture.Session;
    APaxGalaxyMapActor* Map=nullptr;for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It) {Map=*It;break;}
    if (!TestNotNull(TEXT("Actual campaign galaxy"),Map)||!TestNotNull(TEXT("Actual selection"),PC->GetSelection())) {return false;}
    AActor* Ring=PC->GetSelection()->GetSelectionRing();
    if (!TestNotNull(TEXT("Independent selection ring really exists before returning to title"),Ring)) {return false;}
    const uint64 Before=Session->GetCampaign()->StateHash();
    Shell->ShowScreen(EPaxAppScreen::Title);Fixture.FinishScreenSwitch();PC->RefreshCampaignPresentation();
    APaxTitleSceneActor* Title=Cast<APaxTitleSceneActor>(PC->GetViewTarget());
    if (!TestNotNull(TEXT("The controller actually renders the full-viewport title camera"),Title)) {return false;}
    TestTrue(TEXT("The live title actor is active and visible"),Title->IsPresentationActive()&&!Title->IsHidden());
    TestTrue(TEXT("Galaxy is hidden behind the title"),Map->IsHidden());
    TestTrue(TEXT("Standalone selection ring cannot leak onto the title"),Ring->IsHidden());
    Shell->ShowScreen(EPaxAppScreen::Options);Fixture.FinishScreenSwitch();PC->RefreshCampaignPresentation();
    TestTrue(TEXT("Front-end options retain the same title scene"),PC->GetViewTarget()==Title&&Title->IsPresentationActive());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);Fixture.FinishScreenSwitch();PC->RefreshCampaignPresentation();
    TestFalse(TEXT("Returning to strategy restores the map"),Map->IsHidden());
    TestFalse(TEXT("Returning to strategy restores the ring"),Ring->IsHidden());
    TestTrue(TEXT("Title is hidden and costs no tick in strategy"),Title->IsHidden()&&!Title->IsActorTickEnabled());
    TestTrue(TEXT("The strategy camera replaces the title view target"),PC->GetViewTarget()!=Title);
    TestTrue(TEXT("All presentation transitions preserve campaign state"),Session->GetCampaign()->StateHash()==Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemPlanetCalloutOrdersTest,"Pax.Campaign.Input.SystemPlanetCalloutOrders",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSystemPlanetCalloutOrdersTest::RunTest(const FString&)
{
    if(!GEngine)return false;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->SetPhysicalScaleView(false);
    Settings->IsolatedFile=FPaths::ProjectSavedDir()/TEXT("Automation")/(FGuid::NewGuid().ToString()+TEXT("-PlanetCallouts.ini"));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true,true))return false;
    auto* PC=Fixture.Controller;auto* Shell=PC->GetAppShell();const auto& Domain=*Fixture.Session->GetCampaign();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!Map||!Rig||!Visuals)return false;
    TArray<int32> OwnShips;int32 Home=0;
    for(const auto& Ship:Domain.GetState().Ships)
        if(Ship.OwnerEmpireId==Fixture.Session->GetPlayerEmpireId()&&Ship.Hull>0&&!Ship.TransitTicks)
        {OwnShips.Add(Ship.Id);Home=Ship.SystemId;}
    if(!TestTrue(TEXT("The start has two ships for isolated orders"),OwnShips.Num()>=2&&Home>0))return false;
    Fixture.Viewport->EnableWidgetProjectionGeometry();Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);Map->EnterSystemView(Home);
    const FVector Star=Map->FindStarPositionById(Home);const double Distance=Map->GetSystemCameraDistance();
    Rig->GetOrbitComponent()->Focus(Star,static_cast<float>(Distance));
    Fixture.LocalPlayer->RayTarget=Star;Fixture.LocalPlayer->ProjectionOffset=FVector(0,0,Distance);
    Fixture.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);Fixture.LocalPlayer->ProjectionFOV=90;
    Rig->GetCameraComponent()->SetWorldLocation(Star+Fixture.LocalPlayer->ProjectionOffset);
    Rig->GetCameraComponent()->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);Rig->GetCameraComponent()->SetFieldOfView(90);
    PC->SetViewTarget(Rig);Visuals->RefreshState();Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),Visuals,nullptr);
    auto* Holo=Shell->GetHoloSystemWidget();if(!Holo)return false;
    FInputActionBinding *Press=nullptr,*Release=nullptr;const FInputTouchBinding *TouchPress=nullptr,*TouchRelease=nullptr;
    auto* Input=PC->GetInputComponent();if(!Input)return false;
    for(int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);
        if(Binding.GetActionName()==TEXT("PaxOrbitHold"))
        {if(Binding.KeyEvent==IE_Pressed)Press=&Binding;else if(Binding.KeyEvent==IE_Released)Release=&Binding;}
    }
    for(const auto& Binding:Input->TouchBindings)
    {if(Binding.KeyEvent==IE_Pressed)TouchPress=&Binding;else if(Binding.KeyEvent==IE_Released)TouchRelease=&Binding;}
    if(!Press||!Release||!TouchPress||!TouchRelease)return false;
    const FVector2D PaintOrigin=FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000);
    const auto OtherBefore=*Domain.FindShip(OwnShips[1]);int32 Tested=0;
    for(bool Touch:{false,true})
    {
        PC->SelectCampaignShips({OwnShips[0]});Fixture.PaintAt(PaintOrigin);Holo->NativeTick(Holo->GetCachedGeometry(),.016f);
        const auto Texts=Holo->GetVisibleCalloutTexts();const auto Bounds=Holo->GetVisibleCompactCalloutBounds();
        if(!TestTrue(TEXT("Actual wide-view planet cards have rendered compact bounds"),Texts.Num()==Bounds.Num()))return false;
        const auto* Planet=Domain.FindPlanet(Touch?Home*10+1:Home*10+2);
        if(!Planet)return false;
        const int32 TargetPlanetId=Planet->Id;
        const FString TargetTitle=FString::Printf(TEXT("%s %d\n"),UTF8_TO_TCHAR(Domain.FindSystem(Home)->Name.c_str()),Planet->OrbitIndex+1);
        const int32 Card=Texts.IndexOfByPredicate([&](const FString& Text){return Text.StartsWith(TargetTitle);});
        if(!TestTrue(TEXT("The target is a genuine painted planetary name card"),Bounds.IsValidIndex(Card)))return false;
        FVector2D Absolute=Holo->GetCachedGeometry().LocalToAbsolute(Bounds[Card].GetCenter());
        const FGeometry Viewport=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Holo);
        FVector2D Pixel=Viewport.AbsoluteToLocal(Absolute)*FVector2D(1920,1080)/Viewport.GetLocalSize();
        if(!TestFalse(TEXT("The planetary name lies outside blocking controls"),Shell->IsPointerOverControls(Absolute)))return false;
        if(Touch)
        {
            const FVector Position(Pixel.X,Pixel.Y,1.);TouchPress->TouchDelegate.Execute(ETouchIndex::Touch1,Position);
            FPlatformProcess::Sleep(.55f);TouchRelease->TouchDelegate.Execute(ETouchIndex::Touch1,Position);
            // The hold can outlast the camera ease and reflow the cards. Resolve
            // the same visible title again instead of clicking its old centre.
            Fixture.PaintAt(PaintOrigin);Holo->NativeTick(Holo->GetCachedGeometry(),.016f);
            const auto CurrentTexts=Holo->GetVisibleCalloutTexts();
            const auto CurrentBounds=Holo->GetVisibleCompactCalloutBounds();
            const int32 CurrentCard=CurrentTexts.IndexOfByPredicate([&](const FString& Text){return Text.StartsWith(TargetTitle);});
            if(!TestTrue(TEXT("The target name card remains painted after the hold"),CurrentBounds.IsValidIndex(CurrentCard)))return false;
            Absolute=Holo->GetCachedGeometry().LocalToAbsolute(CurrentBounds[CurrentCard].GetCenter());
            Pixel=Viewport.AbsoluteToLocal(Absolute)*FVector2D(1920,1080)/Viewport.GetLocalSize();
            if(!TestFalse(TEXT("The refreshed planetary name remains outside blocking controls"),Shell->IsPointerOverControls(Absolute)))return false;
        }
        else
        {Fixture.Viewport->TestMouse=Pixel;Press->ActionDelegate.Execute(EKeys::RightMouseButton);Release->ActionDelegate.Execute(EKeys::RightMouseButton);}
        const auto* Ordered=Domain.FindShip(OwnShips[0]);
        TestTrue(Touch?TEXT("Holding an actual planet label issues a planet-ID course"):
            TEXT("Right-clicking an actual planet label issues a planet-ID course"),
            Ordered&&Ordered->OrderKind==EPaxCampaignOrderKind::Navigate&&Ordered->NavigationPlanetId==TargetPlanetId);
        const auto* Other=Domain.FindShip(OwnShips[1]);
        TestTrue(TEXT("The unselected ship keeps its independent orders"),Other&&Other->OrderKind==OtherBefore.OrderKind
            &&Other->NavigationPlanetId==OtherBefore.NavigationPlanetId&&Other->NavigationTargetX==OtherBefore.NavigationTargetX
            &&Other->NavigationTargetY==OtherBefore.NavigationTargetY);
        if (!Touch && Ordered)
        {
            const int32 ShipId = Ordered->Id;
            const auto* Design = Domain.FindDesign(Ordered->DesignId, Ordered->DesignRevision);
            const FString Title = Design ? UTF8_TO_TCHAR(Design->Name.c_str()) : *FString::Printf(TEXT("Schiff #%d"), ShipId);
            const FString Target = TargetTitle.LeftChop(1);
            const auto HasOwnCourseLabel = [&](const TCHAR* Phase)
            {
                Fixture.PaintAt(PaintOrigin);
                Holo->NativeTick(Holo->GetCachedGeometry(), .016f);
                return Holo->GetVisibleCalloutTexts().Contains(Title + TEXT("\n") + Phase + Target);
            };
            Visuals->RefreshState();
            const uint64 BeforeReadout = Domain.StateHash();
            TestTrue(TEXT("The selected visible ship card names the destination after its real right click"),
                HasOwnCourseLabel(TEXT("Anflug · ")));

            UInstancedStaticMeshComponent* Course = nullptr;
            TArray<UInstancedStaticMeshComponent*> Batches;
            Visuals->GetComponents(Batches);
            for (auto* Batch : Batches)
            {
                if (Batch->GetFName() == TEXT("ActualOrderMarkers")) { Course = Batch; break; }
            }
            FVector Source, Goal;
            if (TestTrue(TEXT("The course filter exposes a live marker batch and flight endpoints"),
                Course && Course->IsVisible() && Visuals->GetShipWorldPosition(ShipId, Source)
                    && Visuals->GetShipDestinationWorldPosition(ShipId, Goal)))
            {
                Source.Z += 60.;
                const FVector Direction = (Goal - Source).GetSafeNormal();
                const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal();
                const double Length = FVector::Dist(Source, Goal);
                bool bLeftWing = false, bRightWing = false;
                for (int32 Index = 0; Index < Course->GetInstanceCount(); ++Index)
                {
                    FTransform Instance;
                    if (!Course->GetInstanceTransform(Index, Instance, true)) { continue; }
                    const FVector Start = Instance.TransformPosition(FVector(-50., 0., 0.));
                    const FVector End = Instance.TransformPosition(FVector(50., 0., 0.));
                    const double Along = FVector::DotProduct(End - Source, Direction);
                    const double Forward = FVector::DotProduct((End - Start).GetSafeNormal(), Direction);
                    if (Along < Length * .45 || Along > Length * .9 || Forward < .55 || Forward > .98
                        || FVector::DistSquared(End, Source + Direction * Along) > FMath::Square(Length * .001)) { continue; }
                    const double SideOffset = FVector::DotProduct(Start - End, Side);
                    bLeftWing |= SideOffset > 0.;
                    bRightWing |= SideOffset < 0.;
                }
                TestTrue(TEXT("The visible course has wings on both sides pointing toward the planet"),
                    bLeftWing && bRightWing);
                Visuals->SetMovementVectorsVisible(false);
                Visuals->RefreshState();
                TestFalse(TEXT("The existing movement filter hides the entire arrow and course"), Course->IsVisible());
                Visuals->SetMovementVectorsVisible(true);
            }
            TestEqual(TEXT("Painting a course and filtering it do not change the order"), Domain.StateHash(), BeforeReadout);

            Fixture.Session->SetAuthorityPause(false);
            Fixture.Session->SetUserPaused(false);
            for (int32 Step = 0; Step < 400; ++Step)
            {
                const auto* Current = Domain.FindShip(ShipId);
                if (!Current || Current->bNavigationArrived) { break; }
                Fixture.Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            }
            Fixture.Session->SetAuthorityPause(true);
            Visuals->RefreshState();
            const auto* Arrived = Domain.FindShip(ShipId);
            TestTrue(TEXT("The real navigation arrives at the named planet"),
                Arrived && Arrived->NavigationPlanetId == TargetPlanetId && Arrived->bNavigationArrived);
            TestEqual(TEXT("Arrival removes the old course and arrow"), Visuals->GetDestinationMarkerCount(), 0);
            TestTrue(TEXT("The selected visible ship card changes from approach to orbit"),
                HasOwnCourseLabel(TEXT("Orbit · ")));
        }
        if(Touch)
        {
            TestEqual(TEXT("The visible planet label resolves to its live identity"),Holo->PickPlanetCallout(Pixel),TargetPlanetId);
            auto* Parent=Holo->GetParent();if(!Parent)return false;
            const auto Visibility=Parent->GetVisibility();Parent->SetVisibility(ESlateVisibility::Collapsed);
            TestEqual(TEXT("A hidden parent disables stale planetary card bounds immediately"),Holo->PickPlanetCallout(Pixel),0);
            Parent->SetVisibility(Visibility);
            auto* Mutable=const_cast<FPaxCampaignPlanet*>(Domain.FindPlanet(TargetPlanetId));
            Mutable->bDestroyed=true;
            TestEqual(TEXT("A destroyed planet cannot be targeted through the previous frame's card"),Holo->PickPlanetCallout(Pixel),0);
            Mutable->bDestroyed=false;
            const uint64 BeforeInspect=Domain.StateHash();FInputActionBinding *SelectPress=nullptr,*SelectRelease=nullptr;
            for(int32 Index=0;Index<Input->GetNumActionBindings();++Index)
            {
                auto& Binding=Input->GetActionBinding(Index);
                if(Binding.GetActionName()==TEXT("PaxSelect"))
                {if(Binding.KeyEvent==IE_Pressed)SelectPress=&Binding;else if(Binding.KeyEvent==IE_Released)SelectRelease=&Binding;}
            }
            if(!SelectPress||!SelectRelease)return false;
            const int32 PickerBefore=Holo->PickPlanetCallout(Pixel);const int32 ScreenBefore=static_cast<int32>(Shell->GetScreen());
            const bool UiBefore=Shell->IsPointerOverControls(Absolute);
            if(!TestEqual(TEXT("The refreshed card still resolves to the intended planet before inspection"),PickerBefore,TargetPlanetId))return false;
            Fixture.Viewport->TestMouse=Pixel;SelectPress->ActionDelegate.Execute(EKeys::LeftMouseButton);SelectRelease->ActionDelegate.Execute(EKeys::LeftMouseButton);
            // Wait for the actual deferred commit, including a possible layout
            // rebuild, rather than assuming a fixed number of virtual frames.
            for(int32 Frame=0;Frame<12&&Shell->GetScreen()!=EPaxAppScreen::Planet;++Frame)
            {
                Shell->NativeTick(FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform()),.06f);
                FPaxScreenSwitchTestAccess::BeginFrame(*Shell);
            }
            TestTrue(FString::Printf(TEXT("Left-clicking the same name opens that planet's administration (before=%d after=%d selected=%d expected=%d picker=%d ui=%d motion=%f)"),
                ScreenBefore,static_cast<int32>(Shell->GetScreen()),Shell->GetSelectedPlanetId(),TargetPlanetId,PickerBefore,UiBefore,PaxUiMotion::Intensity()),
                Shell->GetScreen()==EPaxAppScreen::Planet&&Shell->GetSelectedPlanetId()==TargetPlanetId);
            TestEqual(TEXT("Inspecting a planet label changes no campaign state"),Domain.StateHash(),BeforeInspect);
        }
        ++Tested;
    }
    return Tested==2;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemShipCalloutSelectionTest,"Pax.Campaign.Input.SystemShipCalloutSelection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSystemShipCalloutSelectionTest::RunTest(const FString&)
{
    if(!GEngine)return false;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();Settings->SetPhysicalScaleView(false);
    Settings->IsolatedFile=FPaths::ProjectSavedDir()/TEXT("Automation")/(FGuid::NewGuid().ToString()+TEXT("-ShipCallouts.ini"));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT {GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true,true))return false;
    auto* PC=Fixture.Controller;auto* Shell=PC->GetAppShell();const auto& Domain=*Fixture.Session->GetCampaign();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!Map||!Rig||!Visuals)return false;
    TArray<int32> OwnShips;int32 Home=0;
    for(const auto& Ship:Domain.GetState().Ships)
        if(Ship.OwnerEmpireId==Fixture.Session->GetPlayerEmpireId()&&Ship.Hull>0&&!Ship.TransitTicks)
        {OwnShips.Add(Ship.Id);Home=Ship.SystemId;}
    if(!TestTrue(TEXT("The real start supplies two separately selectable local ships"),OwnShips.Num()>=2&&Home>0))return false;
    Fixture.Viewport->EnableWidgetProjectionGeometry();Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);Map->EnterSystemView(Home);
    const FVector Star=Map->FindStarPositionById(Home);const double Distance=Map->GetSystemCameraDistance();
    Rig->GetOrbitComponent()->Focus(Star,static_cast<float>(Distance));
    Fixture.LocalPlayer->RayTarget=Star;Fixture.LocalPlayer->ProjectionOffset=FVector(0,0,Distance);
    Fixture.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);Fixture.LocalPlayer->ProjectionFOV=90;
    Rig->GetCameraComponent()->SetWorldLocation(Star+Fixture.LocalPlayer->ProjectionOffset);
    Rig->GetCameraComponent()->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);
    Rig->GetCameraComponent()->SetFieldOfView(90);
    PC->SetViewTarget(Rig);Visuals->RefreshState();Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),Visuals,nullptr);
    auto* Holo=Shell->GetHoloSystemWidget();if(!TestNotNull(TEXT("Actual ship name cards exist in the system HUD"),Holo))return false;
    FInputActionBinding *Press=nullptr,*Release=nullptr;
    auto* Input=PC->GetInputComponent();if(!Input)return false;
    for(int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);
        if(Binding.GetActionName()==TEXT("PaxSelect"))
        {if(Binding.KeyEvent==IE_Pressed)Press=&Binding;else if(Binding.KeyEvent==IE_Released)Release=&Binding;}
    }
    if(!Press||!Release)return false;
    const FVector2D PaintOrigin=FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000);
    const uint64 Before=Domain.StateHash();
    const auto CardPixelFor=[&](int32 ShipId,FVector2D& Pixel,bool bEnemy)
    {
        Fixture.PaintAt(PaintOrigin);Holo->NativeTick(Holo->GetCachedGeometry(),.016f);
        const auto Texts=Holo->GetVisibleCalloutTexts();const auto Bounds=Holo->GetVisibleCompactCalloutBounds();
        const auto* Ship=Domain.FindShip(ShipId);const auto* Design=Ship?Domain.FindDesign(Ship->DesignId,Ship->DesignRevision):nullptr;
        const FString Title=Design?FString(UTF8_TO_TCHAR(Design->Name.c_str())):FString::Printf(TEXT("Schiff #%d"),ShipId);
        const FString Detail=bEnemy?TEXT("\nFeindkontakt"):TEXT("\nEigenes Schiff");
        const int32 Card=Texts.IndexOfByPredicate([&](const FString& Text){return Text.StartsWith(Title+Detail);});
        if(!TestTrue(TEXT("Wide system callouts paint the real ship name card"),
            Texts.Num()==Bounds.Num()&&Card!=INDEX_NONE&&Bounds.IsValidIndex(Card)))
        {
            AddInfo(FString::Printf(TEXT("Card context ship=%d enemy=%d texts=%d bounds=%d: %s"),ShipId,bEnemy,Texts.Num(),Bounds.Num(),*FString::Join(Texts,TEXT(" | "))));
            return false;
        }
        const FVector2D Absolute=Holo->GetCachedGeometry().LocalToAbsolute(Bounds[Card].GetCenter());
        const FGeometry Viewport=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Holo);
        Pixel=Viewport.AbsoluteToLocal(Absolute)*FVector2D(1920,1080)/Viewport.GetLocalSize();
        FVector World;FVector2D Marker=Pixel;
        const bool bHasMarker=Visuals->GetShipWorldPosition(ShipId,World)&&PC->ProjectWorldLocationToScreen(World,Marker,true);
        return TestTrue(TEXT("The painted name card sits outside the 14-pixel hull marker and blocking UI"),
            bHasMarker&&FVector2D::DistSquared(Pixel,Marker)>14.*14.&&!Shell->IsPointerOverControls(Absolute));
    };
    const auto ClickAt=[&](const FVector2D& Pixel)
    {
        Fixture.Viewport->TestMouse=Pixel;
        Press->ActionDelegate.Execute(EKeys::LeftMouseButton);Release->ActionDelegate.Execute(EKeys::LeftMouseButton);
    };
    // A visible ship name card is a selection surface. Clicking it selects the
    // same own ship as its hull marker, without changing system, screen or sim.
    for(const int32 ShipId:OwnShips)
    {
        FVector2D Pixel;
        if(!CardPixelFor(ShipId,Pixel,false))return false;
        PC->SelectCampaignShips({});
        ClickAt(Pixel);
        if(!TestTrue(TEXT("Clicking the visible name card selects exactly its actual ship"),
            PC->GetCampaignSelectedShips()==TArray<int32>{ShipId}))return false;
        TestTrue(TEXT("Name selection retains the local system and has no simulation side effect"),
            Map->GetFocusedSystemId()==Home&&Shell->GetScreen()==EPaxAppScreen::Galaxy&&Domain.StateHash()==Before);
    }
    auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());FPaxCampaignShip* Hostile=nullptr;
    for(auto& Ship:State.Ships)
        if(Ship.Hull>0&&Domain.IsHostile(Fixture.Session->GetPlayerEmpireId(),Ship.OwnerEmpireId)){Hostile=&Ship;break;}
    if(!Hostile)return false;
    const auto OwnPosition=Domain.GetShipLocalPosition(OwnShips[0]);
    Hostile->SystemId=Home;Hostile->NavigationPlanetId=0;Hostile->OrderKind=EPaxCampaignOrderKind::None;
    Hostile->LocalX=FMath::RoundToInt(OwnPosition.X+250.);Hostile->LocalY=FMath::RoundToInt(OwnPosition.Y+250.);
    const int32 HostileId=Hostile->Id;Visuals->RefreshState();
    if(!TestTrue(TEXT("The fixture supplies a real hostile contact inside actual current sensor coverage"),
        Domain.CanDetectGalaxyShip(Fixture.Session->GetPlayerEmpireId(),*Hostile)))return false;
    const FInputTouchBinding *TouchPress=nullptr,*TouchRelease=nullptr;
    for(const auto& Binding:Input->TouchBindings)
    {if(Binding.KeyEvent==IE_Pressed)TouchPress=&Binding;else if(Binding.KeyEvent==IE_Released)TouchRelease=&Binding;}
    if(!TouchPress||!TouchRelease)return false;
    auto Tap=[&](const FVector2D& Pixel)
    {
        const FVector Position(Pixel.X,Pixel.Y,1.);
        TouchPress->TouchDelegate.Execute(ETouchIndex::Touch1,Position);
        TouchRelease->TouchDelegate.Execute(ETouchIndex::Touch1,Position);
    };
    FVector2D OwnPixel;
    if(!CardPixelFor(OwnShips[0],OwnPixel,false))return false;
    PC->SelectCampaignShips({});
    const int32 OwnCardId=Holo->PickShipCallout(OwnPixel);
    Tap(OwnPixel);
    TestTrue(TEXT("The same production touch path selects a visible owned name card"),
        OwnCardId==OwnShips[0]&&PC->GetCampaignSelectedShips()==TArray<int32>{OwnShips[0]});
    FVector2D HostilePixel;
    if(!TestTrue(TEXT("An enemy card is rendered before testing its input"),
        CardPixelFor(HostileId,HostilePixel,true)&&Holo->PickShipCallout(HostilePixel)==HostileId))return false;
    const uint64 ContactHash=Domain.StateHash();
    for(bool Touch:{false,true})
    {
        PC->SelectCampaignShips({OwnShips[0]});
        if(Touch)Tap(HostilePixel);else ClickAt(HostilePixel);
        TestTrue(Touch?TEXT("A hostile name tap preserves the current owned selection like a hostile hull tap")
            :TEXT("A hostile name click preserves the current owned selection like a hostile hull click"),
            PC->GetCampaignSelectedShips()==TArray<int32>{OwnShips[0]});
        TestFalse(TEXT("Inspecting a hostile name card never selects the hostile contact"),
            PC->GetCampaignSelectedShips().Contains(HostileId));
        TestEqual(TEXT("Inspecting a hostile card does not issue a simulation command"),Domain.StateHash(),ContactHash);
    }
    if(!TestTrue(TEXT("The owned card has a real picker target before hiding its parent"),
        CardPixelFor(OwnShips[0],OwnPixel,false)&&Holo->PickShipCallout(OwnPixel)==OwnShips[0]))return false;
    UWidget* Parent=Holo->GetParent();if(!Parent)return false;
    const auto ParentVisibility=Parent->GetVisibility();Parent->SetVisibility(ESlateVisibility::Collapsed);
    TestEqual(TEXT("A hidden ancestor disables stale callout hit rectangles before the next layout tick"),Holo->PickShipCallout(OwnPixel),0);
    PC->SelectCampaignShips({});
    ClickAt(OwnPixel);
    TestTrue(TEXT("A hidden HUD cannot turn stale ship-card bounds into selection input"),PC->GetCampaignSelectedShips().IsEmpty());
    Parent->SetVisibility(ParentVisibility);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalWideLabelsIntegration,"Pax.Campaign.Input.PhysicalWidePlanetLabels",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalWideLabelsIntegration::RunTest(const FString& Parameters)
{
    if(!GEngine){return false;}TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());Settings->SetToDefaults();
    Settings->IsolatedFile=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Automation"),FGuid::NewGuid().ToString()+TEXT("-WidePlanetLabels.ini"));
    GEngine->GameUserSettings=Settings.Get();ON_SCOPE_EXIT{GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true)){return false;}
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!Map||!Rig||!Visuals){return false;}int32 Home=0;
    for(const auto& Planet:Session->GetCampaign()->GetState().Planets){if(Planet.OwnerEmpireId==Session->GetPlayerEmpireId()){Home=Planet.SystemId;break;}}
    if(!TestTrue(TEXT("Real physical campaign has an actual home system"),Home>0&&Map->IsPhysicalSystemModel())){return false;}
    Fixture.Viewport->EnableWidgetProjectionGeometry();Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    const uint64 Hash=Session->GetCampaign()->StateHash();
    for(const auto Mode:{EPaxSystemViewMode::PhysicalScale,EPaxSystemViewMode::TacticalOverview})
    {
        const bool Strict=Mode==EPaxSystemViewMode::PhysicalScale;const TCHAR* ModeName=Strict?TEXT("Physical"):TEXT("Tactical");
        // The real controller reapplies the user's mode preference each tick;
        // drive the isolated preference as well as the explicit map context.
        Settings->SetPhysicalScaleView(Strict);Map->SetSystemViewMode(Mode);Map->EnterSystemView(Home);
        const FVector Star=Map->FindStarPositionById(Home);const double Distance=Map->GetSystemCameraDistance()*(Strict?2.:1.);
        Rig->GetOrbitComponent()->Focus(Star,static_cast<float>(Distance));
        TestTrue(TEXT("Each full-system view exceeds its own relative detail threshold"),Rig->GetOrbitComponent()->GetDistance()>Map->GetSystemCameraDistance()*.25);
        if(Strict){TestTrue(TEXT("Strict overview covers the old maximum label cutoff"),Distance>19000);}
        else{TestTrue(TEXT("Tactical overview reproduces the former absolute-cutoff detail-card case"),Distance<19000);}
        // Ordinary top-down perspective of the real system at the actual
        // gameplay camera's 90-degree FOV; no projection results are faked.
        Fixture.LocalPlayer->RayTarget=Star;Fixture.LocalPlayer->ProjectionOffset=FVector(0,0,Distance);Fixture.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);Fixture.LocalPlayer->ProjectionFOV=90;
        Rig->GetCameraComponent()->SetWorldLocation(Star+Fixture.LocalPlayer->ProjectionOffset);Rig->GetCameraComponent()->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);Rig->GetCameraComponent()->SetFieldOfView(90);
        Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),Visuals,nullptr);Fixture.PaintAt(FVector2D::ZeroVector);
        TestTrue(*FString::Printf(TEXT("%s mode survives the real controller presentation tick"),ModeName),Map->GetSystemViewMode()==Mode);
        auto* Holo=Shell->GetHoloSystemWidget();if(!TestNotNull(TEXT("Real owned-player holotable"),Holo)){return false;}
        TestTrue(TEXT("Nested holotable inherits the actual controller player context"),Holo->GetOwningPlayer()==PC);
        TestTrue(TEXT("The named system is active and visible"),Holo->IsActiveSystem());
        const FGeometry ViewportGeometry=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Holo);
        TestTrue(TEXT("Real painted viewport host geometry is available to screen-to-widget projection"),ViewportGeometry.GetLocalSize().Equals(FVector2D(1920,1080),.5));
        AddInfo(FString::Printf(TEXT("%s wide label context: PC=%s active=%d distance=%.2f reference=%.2f HoloSize=%s ViewportSize=%s"),ModeName,
            *GetNameSafe(Holo->GetOwningPlayer()),Holo->IsActiveSystem(),Rig->GetOrbitComponent()->GetDistance(),Map->GetSystemCameraDistance(),
            *Holo->GetCachedGeometry().GetLocalSize().ToString(),*ViewportGeometry.GetLocalSize().ToString()));
        Holo->NativeTick(Holo->GetCachedGeometry(),.016f);
        const TArray<int32> Labels=Holo->GetVisiblePlanetLabelIds();int32 Expected=0,DetailPlanet=0;
        const auto CardBounds=Holo->GetVisibleCompactCalloutBounds();
        const auto& HoloGeometry=Holo->GetCachedGeometry();
        auto TestClearDisc=[&](const FVector& Center,double Radius,const FString& Name)
        {
            // Independently sample the inside of the visible disc through the
            // controller projection. A camera-plane circle is inside the silhouette.
            const FQuat CameraRotation=Fixture.LocalPlayer->ProjectionRotation.Quaternion();
            for(int32 Index=0;Index<8;++Index)
            {
                const double Angle=Index*UE_PI/4.;
                const FVector Offset=(CameraRotation.GetRightVector()*FMath::Cos(Angle)
                    +CameraRotation.GetUpVector()*FMath::Sin(Angle))*(Radius*.92);
                FVector2D Projected;
                if(!PC->ProjectWorldLocationToScreen(Center+Offset,Projected,false)) {continue;}
                const FVector2D Point=HoloGeometry.AbsoluteToLocal(ViewportGeometry.LocalToAbsolute(Projected));
                for(const FBox2D& Card:CardBounds)
                {
                    if(Card.IsInsideOrOn(Point))
                    {
                        AddError(FString::Printf(TEXT("%s compact callout overlaps the visible %s at %s"),ModeName,*Name,*Point.ToString()));
                        return false;
                    }
                }
            }
            return true;
        };
        TestTrue(TEXT("The central star stays clear of all compact callouts"),TestClearDisc(Star,Map->GetSystemStarRadius(),TEXT("star")));
        for(const auto& Planet:Session->GetCampaign()->GetState().Planets)
        {
            if(Planet.SystemId!=Home||Planet.bDestroyed){continue;}
            if(!DetailPlanet){DetailPlanet=Planet.Id;}++Expected;FVector World;const bool HasWorld=Map->GetPlanetPosition(Planet.Id,World);FVector2D Pixel,WidgetPosition;
            const bool PixelProjected=HasWorld&&PC->ProjectWorldLocationToScreen(World,Pixel,false);
            const bool WidgetProjected=HasWorld&&UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,World,WidgetPosition,false);
            AddInfo(FString::Printf(TEXT("%s planet %d: world=%d pixel=%d %s widget=%d %s label=%d"),ModeName,Planet.Id,HasWorld,PixelProjected,*Pixel.ToString(),WidgetProjected,*WidgetPosition.ToString(),Labels.Contains(Planet.Id)));
            TestTrue(*FString::Printf(TEXT("%s wide overview names live planet %d"),ModeName,Planet.Id),Labels.Contains(Planet.Id));
            if(WidgetProjected)
            {
                TestTrue(TEXT("Every projected planetary disc stays clear of all compact callouts"),
                    TestClearDisc(World,Map->GetPlanetDisplayRadius(Planet.Id),FString::Printf(TEXT("planet %d"),Planet.Id)));
            }
        }
        TestEqual(TEXT("The default home system has six live planets"),Expected,6);
        TestEqual(*FString::Printf(TEXT("%s wide labels name exactly the actual living planets"),ModeName),Labels.Num(),Expected);
        TestTrue(TEXT("Planet names use the checked compact cards in overview"),CardBounds.Num()>=Expected);
        FVector PlanetWorld;if(DetailPlanet&&Map->GetPlanetPosition(DetailPlanet,PlanetWorld))
        {
            const double CloseDistance=FMath::Max(51.,Map->GetPlanetDisplayRadius(DetailPlanet)*4.);
            Rig->GetOrbitComponent()->Focus(PlanetWorld,static_cast<float>(CloseDistance));
            TestEqual(*FString::Printf(TEXT("%s close planet focus keeps actual detailed inspection"),ModeName),Holo->GetDetailPlanetId(),DetailPlanet);
        }
    }
    TestTrue(TEXT("Label projection and decluttering preserve campaign state"),Session->GetCampaign()->StateHash()==Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTransitionCalloutClearance,"Pax.Campaign.Physical.TransitionCalloutClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTransitionCalloutClearance::RunTest(const FString&)
{
    if(!GEngine)return false;
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());Settings->SetToDefaults();
    Settings->IsolatedFile=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Automation"),FGuid::NewGuid().ToString()+TEXT("-TransitionCallouts.ini"));
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT{GEngine->GameUserSettings=PreviousSettings.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Shell=PC->GetAppShell();auto* Session=Fixture.Session;
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!TestTrue(TEXT("Cross-layer captions use the actual map, orbit camera and ship presentation"),Map&&Rig&&Visuals))return false;
    Fixture.Viewport->EnableWidgetProjectionGeometry();Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);Shell->SetInspectorExpanded(false);
    const uint64 Hash=Session->GetCampaign()->StateHash();
    for(const auto Mode:{EPaxSystemViewMode::TacticalOverview,EPaxSystemViewMode::PhysicalScale})
    {
        const bool Strict=Mode==EPaxSystemViewMode::PhysicalScale;
        Settings->SetPhysicalScaleView(Strict);Map->SetSystemViewMode(Mode);Map->EnterSystemView(1);
        auto* Nav=Map->GetSystemNavigation();if(!TestNotNull(TEXT("Live system owns real reachable destination captions"),Nav))return false;
        TArray<UStaticMeshComponent*> Nodes;Nav->GetComponents(Nodes);
        Nodes.RemoveAll([](const UStaticMeshComponent* Node){return !Node->ComponentHasTag(TEXT("Pax.TransitionNode"));});
        TArray<UTextRenderComponent*> Labels;Nav->GetComponents(Labels);
        if(!TestTrue(TEXT("The regression contains multiple real destinations"),Nodes.Num()>=2&&Labels.Num()==Nodes.Num()))return false;
        TArray<FVector> NodePositions;for(const auto* Node:Nodes)NodePositions.Add(Node->GetComponentLocation());
        const FVector Star=Map->FindStarPositionById(1);
        auto* Orbit=Rig->GetOrbitComponent();
        // Eight finite, ordinary camera azimuths cover the genuine outer-planet
        // versus reachable-node conflict without moving planets, nodes or labels.
        for(const float Yaw:{0.f,45.f,90.f,135.f,180.f,225.f,270.f,315.f})
        {
            Orbit->Focus(Star,static_cast<float>(Map->GetSystemCameraDistance()));
            Orbit->Orbit(Yaw-Orbit->GetYaw(),-30.f-Orbit->GetPitch());
            auto* Camera=Rig->GetCameraComponent();Camera->SetFieldOfView(60.f);PC->SetViewTarget(Rig);
            Fixture.LocalPlayer->RayTarget=Star;
            Fixture.LocalPlayer->ProjectionOffset=Camera->GetComponentLocation()-Star;
            Fixture.LocalPlayer->ProjectionRotation=Camera->GetComponentRotation();Fixture.LocalPlayer->ProjectionFOV=Camera->FieldOfView;
            Shell->SetHoloContext(Map,Orbit,Visuals,nullptr);Fixture.PaintAt(FVector2D::ZeroVector);
            auto* Holo=Shell->GetHoloSystemWidget();if(!TestNotNull(TEXT("Actual arranged holotable supplies planetary cards"),Holo))return false;
            // Match the normal frame order: world actor first, then the arranged
            // widget publishes this frame's callouts. No extra correction tick.
            Nav->TickActor(0.f,LEVELTICK_All,Nav->PrimaryActorTick);
            Holo->NativeTick(Holo->GetCachedGeometry(),0.f);
            const auto Cards=Holo->GetVisibleCompactCalloutBounds();
            const auto PlanetIds=Holo->GetVisiblePlanetLabelIds();
            if(!TestTrue(TEXT("Cross-layer test really has several visible planet cards"),PlanetIds.Num()>=3&&Cards.Num()>=PlanetIds.Num()))return false;
            const FGeometry HoloGeometry=Holo->GetCachedGeometry();
            const FGeometry ViewportGeometry=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Holo);
            FVector2D ViewportPixels;Fixture.Viewport->GetViewportSize(ViewportPixels);
            if(!TestTrue(TEXT("Actual viewport and holotable geometries have positive dimensions"),ViewportPixels.X>0&&ViewportPixels.Y>0
                &&HoloGeometry.GetLocalSize().X>0&&ViewportGeometry.GetLocalSize().X>0))return false;
            const FVector2D UnitsPerPixel=ViewportGeometry.GetLocalSize()/ViewportPixels;
            TArray<FBox2D> Captions;TArray<FVector> FirstPositions;FString Conflicts;
            for(const auto* Label:Labels)
            {
                FirstPositions.Add(Label->GetComponentLocation());
                if(!TestTrue(TEXT("Every forward reachable-system caption stays visible"),Label->IsVisible()))continue;
                const FBox Bounds=Label->CalcBounds(FTransform(Label->GetRenderMatrix())).GetBox();FBox2D Rect(ForceInit);
                for(int32 Corner=0;Corner<8;++Corner)
                {
                    const FVector World((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
                    FVector2D Pixel;
                    if(PC->ProjectWorldLocationToScreen(World,Pixel,false))
                    {Rect+=HoloGeometry.AbsoluteToLocal(ViewportGeometry.LocalToAbsolute(Pixel*UnitsPerPixel));}
                }
                if(!TestTrue(TEXT("Actual destination font bounds project into the common widget coordinate space"),Rect.bIsValid))continue;
                for(const FBox2D& Card:Cards)if(Rect.Intersect(Card.ExpandBy(3.)))
                {Conflicts+=FString::Printf(TEXT(" [%s with card]"),*Label->Text.ToString());break;}
                for(const FBox2D& Caption:Captions)if(Rect.Intersect(Caption))
                {Conflicts+=FString::Printf(TEXT(" [%s with caption]"),*Label->Text.ToString());break;}
                Captions.Add(Rect);
            }
            TestTrue(*FString::Printf(TEXT("%s yaw %.0f: real destination glyph bounds clear arranged cards and other captions%s"),
                Strict?TEXT("Physical"):TEXT("Tactical"),Yaw,*Conflicts),Conflicts.IsEmpty());
            Nav->TickActor(0.f,LEVELTICK_All,Nav->PrimaryActorTick);Holo->NativeTick(HoloGeometry,0.f);
            const auto RepeatedCards=Holo->GetVisibleCompactCalloutBounds();
            TestTrue(TEXT("Navigation yields to every already-arranged planetary card"),RepeatedCards.Num()==Cards.Num()
                &&Holo->GetVisiblePlanetLabelIds()==PlanetIds);
            for(int32 Index=0;Index<Cards.Num()&&Index<RepeatedCards.Num();++Index)
                TestTrue(TEXT("A paused caption pass does not move a priority card"),Cards[Index].Min.Equals(RepeatedCards[Index].Min,.01)
                    &&Cards[Index].Max.Equals(RepeatedCards[Index].Max,.01));
            for(int32 Index=0;Index<Labels.Num()&&Index<FirstPositions.Num();++Index)
                TestTrue(TEXT("A repeated paused frame has deterministic caption placement"),Labels[Index]->GetComponentLocation().Equals(FirstPositions[Index],1.e-5));
            for(int32 Index=0;Index<Nodes.Num();++Index)
                TestTrue(TEXT("Text clearance never moves a clickable destination"),Nodes[Index]->GetComponentLocation().Equals(NodePositions[Index],1.e-5));
        }
    }
    TestTrue(TEXT("Cross-layer text placement preserves authoritative state"),Session->GetCampaign()->StateHash()==Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalTransitionLabelLayout,"Pax.Campaign.Physical.TransitionLabelLayout",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalTransitionLabelLayout::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;PC->GetAppShell()->ShowScreen(EPaxAppScreen::Galaxy);PC->RefreshCampaignPresentation();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    if(!Map||!Rig)return false;
    Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);Map->EnterSystemView(1);
    auto* Navigation=Map->GetSystemNavigation();if(!TestNotNull(TEXT("Actual physical navigation owns real reachable-system labels"),Navigation))return false;
    TArray<UStaticMeshComponent*> Nodes;Navigation->GetComponents(Nodes);
    Nodes.RemoveAll([](const UStaticMeshComponent* Node){return !Node->ComponentHasTag(TEXT("Pax.TransitionNode"));});
    TArray<UTextRenderComponent*> Labels;Navigation->GetComponents(Labels);
    if(!TestTrue(TEXT("The generated home graph supplies multiple genuine transition labels"),Labels.Num()>=2))return false;
    TArray<FVector> OriginalNodes;for(const auto* Node:Nodes)OriginalNodes.Add(Node->GetComponentLocation());
    const uint64 Hash=Session->GetCampaign()->StateHash();
    const FVector Center=Map->FindStarPositionById(1);const double Distance=Map->GetSystemCameraDistance()*10.;
    // A very wide real perspective intentionally packs actual destinations into
    // a small screen region, exercising label collisions without fake targets.
    Fixture.LocalPlayer->RayTarget=Center;Fixture.LocalPlayer->ProjectionOffset=FVector(0,0,Distance);Fixture.LocalPlayer->ProjectionRotation=FRotator(-90,0,0);
    Rig->GetCameraComponent()->SetWorldLocation(Center+Fixture.LocalPlayer->ProjectionOffset);Rig->GetCameraComponent()->SetWorldRotation(Fixture.LocalPlayer->ProjectionRotation);Rig->GetCameraComponent()->SetFieldOfView(60.f);PC->SetViewTarget(Rig);
    Navigation->TickActor(0.f,LEVELTICK_All,Navigation->PrimaryActorTick);
    TArray<FBox2D> Rectangles;TArray<FVector> FirstPositions;
    for(const auto* Label:Labels)
    {
        TestTrue(TEXT("A forward transition label remains visible and collision-free"),Label->IsVisible()&&Label->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        const FBox Bounds=Label->CalcBounds(FTransform(Label->GetRenderMatrix())).GetBox();FBox2D Rectangle(ForceInit);
        for(int32 Corner=0;Corner<8;++Corner)
        {
            const FVector World((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
            FVector2D Pixel;if(PC->ProjectWorldLocationToScreen(World,Pixel,true))Rectangle+=Pixel;
        }
        TestTrue(TEXT("An actual font render bound projects into the native viewport"),Rectangle.bIsValid);
        for(const FBox2D& Existing:Rectangles)TestFalse(TEXT("Real projected transition label glyph bounds never overlap"),Rectangle.Intersect(Existing));
        Rectangles.Add(Rectangle);FirstPositions.Add(Label->GetComponentLocation());
    }
    Navigation->TickActor(0.f,LEVELTICK_All,Navigation->PrimaryActorTick);
    for(int32 Index=0;Index<Nodes.Num();++Index)TestTrue(TEXT("Decluttering cannot move a navigation node or its collider"),Nodes[Index]->GetComponentLocation().Equals(OriginalNodes[Index],1.e-6));
    for(int32 Index=0;Index<Labels.Num();++Index)TestTrue(TEXT("Repeated paused frames do not accumulate label displacement"),Labels[Index]->GetComponentLocation().Equals(FirstPositions[Index],1.e-6));
    TArray<UTextRenderComponent*> RepeatedLabels;Navigation->GetComponents(RepeatedLabels);
    TestTrue(TEXT("Decluttering never recreates components"),RepeatedLabels==Labels);
    TestTrue(TEXT("Pure label placement leaves authoritative state unchanged"),Hash==Session->GetCampaign()->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalClosePresentation,"Pax.Campaign.Physical.ClosePresentation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalClosePresentation::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;PC->GetAppShell()->ShowScreen(EPaxAppScreen::Galaxy);PC->RefreshCampaignPresentation();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxHoloTableActor* Table=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxHoloTableActor> It(Fixture.World);It;++It){Table=*It;break;}
    if(!Map||!Rig||!Table)return false;
    int32 HomePlanet=0;for(const auto& Planet:Session->GetCampaign()->GetState().Planets)if(Planet.OwnerEmpireId==Session->GetPlayerEmpireId()){HomePlanet=Planet.Id;break;}
    const auto* Planet=Session->GetCampaign()->FindPlanet(HomePlanet);if(!Planet)return false;
    Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);Map->EnterSystemView(Planet->SystemId);PC->RefreshCampaignPresentation();
    auto* Detail=Map->GetSystemDetail();auto* Navigation=Map->GetSystemNavigation();auto* Buildings=Map->GetBuildingVisuals();
    if(!Detail||!Navigation||!Buildings)return false;
    const uint64 Hash=Session->GetCampaign()->StateHash();auto* Orbit=Rig->GetOrbitComponent();
    Orbit->Focus(Map->FindStarPositionById(Planet->SystemId),float(Map->GetSystemCameraDistance()));
    Table->SetLayers(true,true,false,true);Table->RefreshPresentation();
    TestEqual(TEXT("Full-system benchmark retains all sixty-two physical grid lines"),Table->GetGridLineCount(),62);
    TArray<UInstancedStaticMeshComponent*> Batches;Table->GetComponents(Batches);
    TArray<UInstancedStaticMeshComponent*> DetailBatches;Detail->GetComponents(DetailBatches);
    TArray<UStaticMeshComponent*> Nodes;Navigation->GetComponents(Nodes);Nodes.RemoveAll([](const UStaticMeshComponent* Node){return !Node->ComponentHasTag(TEXT("Pax.TransitionNode"));});
    const auto* Grid=Batches.FindByPredicate([](const UInstancedStaticMeshComponent* Batch){return Batch->GetFName()==TEXT("HoloGrid");});
    const int32 GridInstances=Grid?(*Grid)->GetInstanceCount():0;
    const int32 BuiltCount=Buildings->GetRenderedCount(EPaxResearchBuildingScope::Planet);
    TestTrue(TEXT("Actual completed buildings exist before the close-view regression"),BuiltCount>0);
    FTransform BeforeFrame;double BeforeRadius=0.;if(!Detail->GetPlanetSurfaceFrame(HomePlanet,BeforeFrame,BeforeRadius))return false;
    PC->FocusCampaignPlanet(HomePlanet);Orbit->TickComponent(1.f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Planet focus frames the real body at four radii with a twenty-centimetre minimum"),FMath::IsNearlyEqual(double(Orbit->GetDistance()),FMath::Max(20.,BeforeRadius*4.),.001));
    TestTrue(TEXT("The nearest planet surface remains beyond the unchanged ten-centimetre near clip"),Orbit->GetDistance()-BeforeRadius>10.);
    Detail->RefreshAnimation();Table->RefreshPresentation();Navigation->TickActor(0.f,LEVELTICK_All,Navigation->PrimaryActorTick);
    int32 Checked=0;
    for(const auto* Batch:Batches)
    {
        const FName Name=Batch->GetFName();
        if(Name==TEXT("HoloGrid")||Name==TEXT("HoloRim")||Name==TEXT("GravityPin")||Name==TEXT("PlanetElevationPins")||Name==TEXT("ShipElevationPins")||Name==TEXT("PlanetSubOrbits"))
        {++Checked;TestFalse(TEXT("Global hologram guides cannot cross the close planet view"),Batch->IsVisible());}
    }
    TestTrue(TEXT("The close-view checks refer to every actual global guide pool"),Checked>=6);
    for(const auto* Batch:DetailBatches)if(Batch->GetFName()==TEXT("OrbitLines")||Batch->GetFName()==TEXT("HabitableZone"))TestFalse(TEXT("System orbit and HZ guides are hidden while the body is close"),Batch->IsVisible());
    for(const auto* Node:Nodes)TestTrue(TEXT("Distant transition nodes become invisible and unpickable in close view"),!Node->IsVisible()&&Node->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&Navigation->GetLinkedSystemForComponent(Node)==0);
    TArray<UStaticMeshComponent*> Surfaces;Detail->GetComponents(Surfaces);int32 BodyCount=0;
    for(const auto* Surface:Surfaces)if(Surface->GetName().StartsWith(TEXT("PhysicalPlanet_"))){++BodyCount;TestTrue(TEXT("Close LOD preserves actual planet surfaces"),Surface->IsVisible());}
    TestTrue(TEXT("The regression inspected actual planet meshes"),BodyCount>=4);
    FTransform CloseFrame;double CloseRadius=0.;TestTrue(TEXT("Close framing never inflates the real planetary radius"),Detail->GetPlanetSurfaceFrame(HomePlanet,CloseFrame,CloseRadius)&&FMath::IsNearlyEqual(CloseRadius,BeforeRadius,1.e-8));
    TestEqual(TEXT("Completed surface buildings survive close LOD"),Buildings->GetRenderedCount(EPaxResearchBuildingScope::Planet),BuiltCount);
    TestTrue(TEXT("Close LOD preserves the pooled grid geometry"),Grid&&(*Grid)->GetInstanceCount()==GridInstances);
    // Explicit user changes remain authoritative while LOD temporarily hides the
    // presentation; returning to the system must not rewrite the filter.
    Table->SetLayers(false,true,false,true);Orbit->Focus(Map->FindStarPositionById(Planet->SystemId),float(Map->GetSystemCameraDistance()));
    Detail->RefreshAnimation();Table->RefreshPresentation();Navigation->TickActor(0.f,LEVELTICK_All,Navigation->PrimaryActorTick);
    TestEqual(TEXT("Zooming back out restores the full physical grid"),Table->GetGridLineCount(),62);
    for(const auto* Batch:DetailBatches)if(Batch->GetFName()==TEXT("OrbitLines"))TestFalse(TEXT("Zooming out preserves the user's disabled orbit filter"),Batch->IsVisible());
    Table->SetLayers(true,true,false,true);
    for(const auto* Batch:DetailBatches)if(Batch->GetFName()==TEXT("OrbitLines"))TestTrue(TEXT("The original orbit filter can be reenabled after close view"),Batch->IsVisible());
    for(const auto* Node:Nodes)TestTrue(TEXT("Actual transition targets return on zoom-out"),Node->IsVisible()&&Node->GetCollisionEnabled()==ECollisionEnabled::QueryOnly&&Navigation->GetLinkedSystemForComponent(Node)>0);
    const auto CheckInspection=[&](int32 VisiblePlanet)
    {
        int32 VisibleBodies=0;
        for(const auto* Body:Surfaces)
        {
            const FString Name=Body->GetName();
            const bool bSurface=Name.StartsWith(TEXT("PhysicalPlanet_"));
            const bool bAddon=Name.StartsWith(TEXT("PhysicalAtmosphere_"))||Name.StartsWith(TEXT("PhysicalClouds_"))
                ||Name.StartsWith(TEXT("ImportedPlanetRings_"));
            if(!bSurface&&!bAddon)continue;
            const int32 Id=FCString::Atoi(*Name.RightChop(Name.Find(TEXT("_"))+1));
            const bool bExpected=VisiblePlanet==0||VisiblePlanet==Id;
            TestEqual(FString::Printf(TEXT("Actual detail component visibility: %s"),*Name),Body->IsVisible(),bExpected);
            if(bSurface)
            {
                VisibleBodies+=Body->IsVisible()?1:0;
                TestEqual(FString::Printf(TEXT("Geometry pickability follows visibility: %s"),*Name),
                    Body->GetCollisionEnabled(),bExpected?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
                TestEqual(TEXT("Hidden neighbors cannot resolve as planet targets"),Detail->GetPlanetIdForComponent(Body),bExpected?Id:0);
            }
        }
        TestEqual(TEXT("The renderer retains exactly the expected set of physical bodies"),VisibleBodies,VisiblePlanet?1:BodyCount);
    };
    const int32 Neighbor=HomePlanet+1;
    FVector NeighborPosition;
    if(!TestTrue(TEXT("The home ocean world has a second real ocean neighbor"),
        Map->GetPlanetPosition(Neighbor,NeighborPosition)&&Session->GetCampaign()->FindPlanet(Neighbor)->TypeId==1))return false;

    auto* Shell=PC->GetAppShell();
    Shell->ShowPlanet(HomePlanet);
    Orbit->TickComponent(1.f,LEVELTICK_All,nullptr);
    PC->RefreshCampaignPresentation();
    CheckInspection(HomePlanet);
    TestEqual(TEXT("The focal colony's completed buildings remain visible"),Buildings->GetRenderedCount(EPaxResearchBuildingScope::Planet),BuiltCount);

    Shell->ShowPlanet(Neighbor);
    Orbit->TickComponent(1.f,LEVELTICK_All,nullptr);
    PC->RefreshCampaignPresentation();
    CheckInspection(Neighbor);
    Orbit->Focus(NeighborPosition,float(Map->GetSystemCameraDistance()));
    PC->RefreshCampaignPresentation();
    CheckInspection(0);

    Shell->ShowPlanet(Neighbor);
    Orbit->TickComponent(1.f,LEVELTICK_All,nullptr);
    PC->RefreshCampaignPresentation();
    CheckInspection(Neighbor);
    Fixture.ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    if(!TestTrue(TEXT("Returning to the map retains the original system detail"),Map->GetSystemDetail()==Detail))return false;
    CheckInspection(0);
    TArray<UStaticMeshComponent*> AfterInspection;Detail->GetComponents(AfterInspection);
    TestTrue(TEXT("Inspection reuses the existing surface, atmosphere and ring components"),AfterInspection==Surfaces);
    TestTrue(TEXT("Camera and close LOD leave campaign authority unchanged"),Hash==Session->GetCampaign()->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalStellarLighting,"Pax.Campaign.Physical.StellarLighting",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalStellarLighting::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;PC->GetAppShell()->ShowScreen(EPaxAppScreen::Galaxy);PC->RefreshCampaignPresentation();
    APaxGalaxyMapActor* Map=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!Map||!Visuals)return false;
    // Real native directional components exercise the same tagged rig contract
    // as PaxSceneLighting; this fixture does not initialize the game's map mode.
    auto* RigOwner=Fixture.World->SpawnActor<ADirectionalLight>();RigOwner->Tags.Add(TEXT("PaxLighting.Rig"));
    TArray<UDirectionalLightComponent*> RigLights;RigLights.Add(Cast<UDirectionalLightComponent>(RigOwner->GetLightComponent()));
    for(int32 Index=0;Index<2;++Index)
    {
        auto* Light=NewObject<UDirectionalLightComponent>(RigOwner);RigOwner->AddInstanceComponent(Light);Light->SetupAttachment(RigOwner->GetRootComponent());Light->RegisterComponent();RigLights.Add(Light);
    }
    const bool Original[]={true,false,true};for(int32 Index=0;Index<3;++Index)RigLights[Index]->SetAffectTranslucentLighting(Original[Index]);
    const uint64 Hash=Session->GetCampaign()->StateHash();Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);Map->EnterSystemView(1);PC->RefreshCampaignPresentation();Visuals->RefreshState();
    auto* Detail=Map->GetSystemDetail();auto* Buildings=Map->GetBuildingVisuals();if(!Detail||!Buildings)return false;
    const auto* Star=Session->GetCampaign()->FindSystem(1);if(!Star)return false;
    auto ChannelTwo=[this](const UPrimitiveComponent* Mesh,const TCHAR* Message)
    {TestTrue(Message,Mesh&&!Mesh->LightingChannels.bChannel0&&!Mesh->LightingChannels.bChannel1&&Mesh->LightingChannels.bChannel2);};
    TArray<UStaticMeshComponent*> Bodies;Detail->GetComponents(Bodies);int32 Surfaces=0,Clouds=0;
    for(const auto* Mesh:Bodies)
    {
        if(Mesh->GetName().StartsWith(TEXT("PhysicalPlanet_"))){++Surfaces;ChannelTwo(Mesh,TEXT("Physical opaque surfaces receive only the local star channel"));}
        if(Mesh->GetName().StartsWith(TEXT("PhysicalClouds_"))){++Clouds;ChannelTwo(Mesh,TEXT("Physical cloud geometry belongs to the local star channel"));}
    }
    TestTrue(TEXT("Actual generated surfaces and cloud shells were checked"),Surfaces>=4&&Clouds>0);
    auto* Sun=Detail->FindComponentByClass<UPointLightComponent>();if(!TestNotNull(TEXT("Physical detail owns one actual stellar point light"),Sun))return false;
    TestTrue(TEXT("The local star illuminates channel two exclusively"),!Sun->LightingChannels.bChannel0&&!Sun->LightingChannels.bChannel1&&Sun->LightingChannels.bChannel2);
    TestTrue(TEXT("Stellar light units are explicitly candela with inverse-square falloff"),Sun->IntensityUnits==ELightUnits::Candelas&&Sun->bUseInverseSquaredFalloff);
    const double OneAuMeters=Map->GetSystemProjection(1).RadiusForAU(1.)*Detail->GetActorScale3D().GetAbsMax()/100.;
    const double Luminosity=double(Star->Physical.LuminositySolarMillionths)/PaxPhysicalWorld::Million;
    TestTrue(TEXT("Renderer normalization gives forty-eight reference lux per solar luminosity at one displayed AU"),FMath::IsNearlyEqual(double(Sun->Intensity)/(OneAuMeters*OneAuMeters*Luminosity),48.,.001));
    TArray<UPaxShipVisualComponent*> Assemblies;Visuals->GetComponents(Assemblies);int32 ShipParts=0;
    for(const auto* Assembly:Assemblies)for(const UStaticMeshComponent* Mesh:Assembly->GetMeshes())if(Mesh->IsVisible()){++ShipParts;ChannelTwo(Mesh,TEXT("Actual visible system ship parts use the local stellar channel"));}
    TestTrue(TEXT("Actual local campaign ship assemblies were checked"),ShipParts>0);
    TArray<UInstancedStaticMeshComponent*> Built;Buildings->GetComponents(Built);int32 BuildingBatches=0;
    for(const auto* Batch:Built)if(Batch->ComponentHasTag(TEXT("Pax.CompletedBuilding"))&&Batch->GetInstanceCount()>0){++BuildingBatches;ChannelTwo(Batch,TEXT("Actual completed structures use the local stellar channel"));}
    TestTrue(TEXT("Actual completed building batches were checked"),BuildingBatches>0);
    for(const auto* Light:RigLights)TestFalse(TEXT("Physical focus removes the three foreign directional lights from translucent lighting"),Light->bAffectTranslucentLighting);
    PC->ShowGalaxyOverview();PC->RefreshCampaignPresentation();
    for(int32 Index=0;Index<3;++Index)TestTrue(TEXT("Leaving physical focus restores each rig light's original translucent flag"),bool(RigLights[Index]->bAffectTranslucentLighting)==Original[Index]);
    Fixture.ShowScreen(EPaxAppScreen::Title);PC->RefreshCampaignPresentation();
    for(const auto* Light:RigLights)TestFalse(TEXT("The title cannot inherit foreign rig lighting on its cloud layer"),Light->bAffectTranslucentLighting);
    PC->Destroy();Fixture.Controller=nullptr;
    for(int32 Index=0;Index<3;++Index)TestTrue(TEXT("Controller teardown restores exact original rig flags"),bool(RigLights[Index]->bAffectTranslucentLighting)==Original[Index]);
    TestTrue(TEXT("Lighting context never mutates campaign authority"),Hash==Session->GetCampaign()->StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPhysicalSchematicDefense,"Pax.Campaign.Physical.SchematicDefense",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPhysicalSchematicDefense::RunTest(const FString&)
{
    FControllerInputFixture Fixture;if(!Fixture.Initialize(true))return false;
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();Shell->ShowScreen(EPaxAppScreen::Galaxy);PC->RefreshCampaignPresentation();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;APaxFleetGlyphsActor* Glyphs=nullptr;APaxHoloTableActor* Table=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    for(TActorIterator<APaxFleetGlyphsActor> It(Fixture.World);It;++It){Glyphs=*It;break;}
    for(TActorIterator<APaxHoloTableActor> It(Fixture.World);It;++It){Table=*It;break;}
    if(!Map||!Rig||!Visuals||!Glyphs||!Table)return false;
    int32 Home=0;for(const auto& Planet:Session->GetCampaign()->GetState().Planets)if(Planet.OwnerEmpireId==Session->GetPlayerEmpireId()){Home=Planet.Id;break;}
    const auto* Planet=Session->GetCampaign()->FindPlanet(Home);if(!Planet)return false;const int32 SystemId=Planet->SystemId;
    FPaxCampaignCommand Command;Command.EmpireId=Session->GetPlayerEmpireId();Command.Kind=EPaxCampaignCommandKind::FleetAssign;Command.DefinitionId=1;
    for(const auto& Ship:Session->GetCampaign()->GetState().Ships)if(Ship.OwnerEmpireId==Command.EmpireId&&Ship.Hull>0)Command.ShipIds.push_back(Ship.Id);
    if(!TestTrue(TEXT("The native fleet fixture assigns real starter ships"),Session->SubmitCommand(Command)))return false;
    Command.Kind=EPaxCampaignCommandKind::DefendOrbit;Command.PlanetId=Home;if(!TestTrue(TEXT("The actual home defense order is accepted"),Session->SubmitCommand(Command)))return false;
    Session->SetAuthorityPause(false);Session->SetUserPaused(false);Session->AdvanceForTesting(20.);Session->SetUserPaused(true);
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);Map->EnterSystemView(SystemId);
    Rig->GetOrbitComponent()->Focus(Map->FindStarPositionById(SystemId),float(Map->GetSystemCameraDistance()));PC->SetViewTarget(Rig);Visuals->RefreshState();Glyphs->SetOverviewVisible(false);Glyphs->SetSystemVisible(true);Table->RefreshPresentation();
    FVector Center;if(!Map->GetPlanetPosition(Home,Center))return false;
    const double PlannedBodyRadius=FMath::Clamp(double(Planet->Physical.RadiusKm)/26.,200.,300.);
    const uint64 Hash=Session->GetCampaign()->StateHash();int32 Arrived=0;
    for(int32 ShipId:Command.ShipIds)
    {
        const auto* Ship=Session->GetCampaign()->FindShip(ShipId);if(!Ship||!Ship->bNavigationArrived)continue;++Arrived;
        FBox Bounds;if(!TestTrue(TEXT("A real arrived defender owns actual rendered hull bounds"),Visuals->GetShipWorldBounds(ShipId,Bounds)))continue;
        TestTrue(TEXT("The whole schematic defender remains outside the planned readable planetary mesh"),FVector::Distance(Center,Bounds.GetCenter())-Bounds.GetExtent().Size()>PlannedBodyRadius);
    }
    TestTrue(TEXT("Actual simulation advanced starter defenders into a planetary orbit"),Arrived>0);
    FVector Glyph;
    TestTrue(TEXT("The actual saved fleet has a visible local glyph"),Glyphs->GetGlyphWorldLocation(Command.EmpireId,1,SystemId,Glyph));
    TestTrue(TEXT("A schematic cohort glyph cannot be buried inside the readable planet"),FVector::Distance(Center,Glyph)>PlannedBodyRadius+30.);
    TArray<UInstancedStaticMeshComponent*> Batches;Table->GetComponents(Batches);int32 RingSegments=0;
    for(const auto* Batch:Batches)if(Batch->GetFName()==TEXT("PlanetSubOrbits"))for(int32 Index=0;Index<Batch->GetInstanceCount();++Index)
    {
        FTransform Pose;if(!Batch->GetInstanceTransform(Index,Pose,true))continue;
        const double Distance=FVector::Distance(Pose.GetLocation(),Center);
        if(Distance<PlannedBodyRadius+800.){++RingSegments;TestTrue(TEXT("The actual schematic fleet-orbit guide remains outside the planned readable world"),Distance>PlannedBodyRadius+10.);}
    }
    TestTrue(TEXT("The completed defense order has an actual local orbit guide"),RingSegments>=48);
    TestTrue(TEXT("Schematic ships, fleet glyphs and orbit guides do not alter authority"),Hash==Session->GetCampaign()->StateHash());
    return true;
}

// Direct flights within three links are previewed without fuel planning. A real
// right click sends the selected ship to a non-adjacent legal target.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxDirectFlightPreviewTest,"Pax.Campaign.Visual.UiMotion.DirectFlightPreview",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxDirectFlightPreviewTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("An expanded local campaign with the real controller starts"),Fixture.Initialize())) {return false;}
    // The preview is a gameplay-page feature; without paint the real surface
    // close would defer the page switch forever in this headless fixture.
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for (TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    if (!TestNotNull(TEXT("The real galaxy map is present"),Map)||!TestNotNull(TEXT("The real camera rig is present"),Rig)
        ||!TestNotNull(TEXT("The campaign shell is present"),Shell)) {return false;}
    auto* Orbit=Rig->GetOrbitComponent();
    const auto& Domain=*Session->GetCampaign();
    const int32 Empire=Session->GetPlayerEmpireId();
    int32 ShipId=0;
    for (const auto& Ship:Domain.GetState().Ships)
    {if (Ship.OwnerEmpireId==Empire&&Ship.Hull>0) {ShipId=Ship.Id;break;}}
    if (!TestTrue(TEXT("A living own ship exists"),ShipId>0)) {return false;}
    const int32 Origin=Domain.FindShip(ShipId)->SystemId;

    auto PreviewFor=[&](int32 Destination)
    {
        FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::Navigate;Command.EmpireId=Empire;
        Command.DestinationSystemId=Destination;Command.ShipIds={ShipId};
        return Domain.PreviewTravel(Command);
    };
    const auto Connected=Domain.GetNeighborSystemIds(Origin);
    int32 Target=0;FPaxCampaignTravelPreview Expected;
    for (const auto& System:Domain.GetState().Systems)
    {
        if (System.Id==Origin||std::find(Connected.begin(),Connected.end(),System.Id)!=Connected.end()) {continue;}
        auto Preview=PreviewFor(System.Id);
        if (Preview.Result&&Preview.SlowestTransitTicks>0) {Target=System.Id;Expected=Preview;break;}
    }
    if (!TestTrue(TEXT("A non-adjacent system within range is a valid direct flight target"),Target>0)
        ||!TestTrue(TEXT("The preview target is a real system"),Domain.FindSystem(Target)!=nullptr)
        ||!TestTrue(TEXT("The preview lists its ships"),!Expected.Ships.empty())) {return false;}
    const FString TargetName=UTF8_TO_TCHAR(Domain.FindSystem(Target)->Name.c_str());
    const int32 Seconds=FMath::RoundToInt(Expected.SlowestTransitTicks*FPaxCampaign::TickSeconds);
    const int32 FuelBefore=Domain.FindShip(ShipId)->Fuel;

    PC->SelectCampaignShips({ShipId});
    // Settle any pending surface close first, then enter the gameplay page with
    // surface motion off so the headless fixture reaches the real galaxy screen.
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    if (!TestEqual(TEXT("The campaign actually shows the galaxy page"),Shell->GetScreen(),EPaxAppScreen::Galaxy)) {return false;}
    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(Target);
    Fixture.Viewport->TestMouse=FVector2D(960,540);
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000));
    Orbit->Focus(Fixture.LocalPlayer->RayTarget+FVector(900,700,0),9000.f);
    const uint64 BeforePreview=Domain.StateHash();
    PC->PlayerTick(1.f/60.f);

    TestEqual(TEXT("The star under the cursor becomes the preview target"),PC->GetCampaignJumpPreviewSystemId(),Target);
    TestEqual(TEXT("The shell receives the same preview target"),Shell->GetJumpPreviewTargetForTesting(),Target);
    TArray<int32> ExpectedReachable;
    for (const auto& System:Domain.GetState().Systems)
    {if (Domain.CanNavigate(Empire,ShipId,0,0,0,System.Id).Ok()) {ExpectedReachable.Add(System.Id);}}
    TestTrue(TEXT("The highlighted systems are exactly the ones the command admits"),
        PC->GetCampaignJumpPreviewReachable()==ExpectedReachable);
    TestTrue(TEXT("Hovering a target never changes the campaign"),Domain.StateHash()==BeforePreview);

    const FString Details=Shell->GetJumpPreviewDetailsForTesting();
    const FString Short=Shell->GetJumpPreviewShortForTesting();
    if (!TestTrue(TEXT("The preview names the direct flight target"),Details.Contains(TargetName))
        ||!TestTrue(TEXT("The preview shows the real arrival time"),Details.Contains(FString::Printf(TEXT("Ankunft in %d s"),Seconds)))
        ||!TestTrue(TEXT("The hover card no longer exposes fuel or supply planning"),
            !Details.Contains(TEXT("Treibstoff"))&&!Details.Contains(TEXT("Versorgung")))
        ||!TestTrue(TEXT("The footer carries the compact preview"),
            Short.Contains(TEXT("Flugziel"))&&Short.Contains(TargetName)&&Short.Contains(FString::Printf(TEXT("%d s"),Seconds)))) {return false;}
    TestEqual(TEXT("The map marks the hovered target"),Map->GetJumpPreviewHovered(),Target);
    TestTrue(TEXT("The hovered star is visibly enlarged"),Map->GetJumpPreviewStarScale(Target)>1.3f);
    TestTrue(TEXT("The map receives the same reachable set"),Map->GetJumpPreviewReachable()==ExpectedReachable);

    const auto* BeforeOrder=Domain.FindShip(ShipId);
    FInputActionBinding* OrderPress=nullptr;FInputActionBinding* OrderRelease=nullptr;
    auto* Input=PC->GetInputComponent();
    for (int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);
        if (Binding.GetActionName()!=TEXT("PaxOrbitHold")) {continue;}
        if (Binding.KeyEvent==IE_Pressed) {OrderPress=&Binding;}
        if (Binding.KeyEvent==IE_Released) {OrderRelease=&Binding;}
    }
    if (!TestTrue(TEXT("The real context order bindings exist"),OrderPress&&OrderRelease)
        ||!TestTrue(TEXT("The ship is idle before the direct flight order"),BeforeOrder&&BeforeOrder->OrderKind==EPaxCampaignOrderKind::None)) {return false;}
    OrderPress->ActionDelegate.Execute(EKeys::RightMouseButton);
    OrderRelease->ActionDelegate.Execute(EKeys::RightMouseButton);
    const auto* Ordered=Domain.FindShip(ShipId);
    TestTrue(TEXT("The real right click flies directly to the previewed system"),Ordered
        &&Ordered->OrderKind==EPaxCampaignOrderKind::Navigate&&Ordered->DestinationSystemId==Target);
    TestEqual(TEXT("Direct flight does not consume fuel"),Ordered?Ordered->Fuel:-1,FuelBefore);
    TestEqual(TEXT("The flight time matches the direct preview"),Ordered?Ordered->TransitTicks:0,Expected.Ships.front().TransitTicks);

    // Leaving the stars clears the preview without touching the order.
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(Target)+FVector(40000.,40000.,0.);
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000));
    PC->PlayerTick(1.f/60.f);
    TestEqual(TEXT("Open space clears the preview target"),PC->GetCampaignJumpPreviewSystemId(),0);
    TestTrue(TEXT("Clearing the preview clears the shell line"),Shell->GetJumpPreviewDetailsForTesting().IsEmpty());
    TestEqual(TEXT("Open space removes the hovered star highlight"),Map->GetJumpPreviewStarScale(Target),1.f);
    return true;
}
// A complete fleet plans several jump legs on the real galaxy page, sees the
// amber waypoint chain and the sequential duration/supply preview, starts the
// route with a real right click and lets the simulation execute every leg. The
// panel then updates its stage counter, and the cancel action clears the
// authoritative route. Planning alone must never change the campaign.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetRouteWaypointTest,"Pax.Campaign.Visual.UiMotion.FleetRouteWaypoints",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetRouteWaypointTest::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = Setup.FleetRoutingVersion = 1;
    if (!TestTrue(TEXT("A legacy waypoint-routing campaign starts"),Fixture.Initialize(Setup))) {return false;}
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for (TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    if (!TestNotNull(TEXT("The real galaxy map is present"),Map)||!TestNotNull(TEXT("The real camera rig is present"),Rig)
        ||!TestNotNull(TEXT("The campaign shell is present"),Shell)) {return false;}
    auto* Orbit=Rig->GetOrbitComponent();
    const auto& Domain=*Session->GetCampaign();
    const int32 Empire=Session->GetPlayerEmpireId();
    if (!TestTrue(TEXT("The historical routing profile supports waypoint routes"),
        Domain.GetState().Setup.FleetRoutingVersion==1&&Domain.GetState().Setup.FreeTravelVersion==0)) {return false;}

    TArray<int32> Roster;int32 Home=0;
    for (const auto& Ship:Domain.GetState().Ships)
    {
        if (Ship.OwnerEmpireId!=Empire||Ship.Hull<=0) {continue;}
        if (Roster.IsEmpty()) {Home=Ship.SystemId;}
        if (Ship.SystemId==Home&&Roster.Num()<2) {Roster.Add(Ship.Id);}
        if (Roster.Num()==2) {break;}
    }
    if (!TestEqual(TEXT("Two ships form a complete fleet"),Roster.Num(),2)) {return false;}

    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    if (!TestEqual(TEXT("The campaign shows the galaxy page"),Shell->GetScreen(),EPaxAppScreen::Galaxy)) {return false;}
    PC->SelectCampaignShips(Roster);
    PC->RequestCampaignFleetGroup(1,true);
    const auto* Fleet=Domain.GetFleet(Empire,1);
    if (!TestTrue(TEXT("The real fleet assignment stores the complete roster"),Fleet&&Fleet->ShipIds.size()==2)) {return false;}

    int32 First=0,Second=0;
    for (const int32 Candidate:Domain.GetReachableSystemIds(Empire,Home))
    {
        if (Candidate==Home) {continue;}
        if (!First) {First=Candidate;continue;}
    }
    for (const int32 Candidate:Domain.GetReachableSystemIds(Empire,First))
    {
        if (Candidate!=First&&Candidate!=Home) {Second=Candidate;break;}
    }
    if (!TestTrue(TEXT("Two chained waypoints are reachable"),First>0&&Second>0)) {return false;}

    Fixture.Viewport->EnableWidgetProjectionGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    Fixture.Viewport->TestMouse=FVector2D(960,540);
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000));
    Orbit->Focus(Map->FindStarPositionById(First)+FVector(900,700,0),9000.f);

    auto* Plan=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("RoutePlan")));
    if (!TestNotNull(TEXT("The fleet inspector offers a route plan action"),Plan)) {return false;}
    Plan->OnClicked.Broadcast();
    if (!TestTrue(TEXT("The route planner is armed for the fleet"),PC->IsCampaignRoutePlanning())) {return false;}
    const uint64 BeforePlanning=Domain.StateHash();

    FInputActionBinding* SelectPress=nullptr;FInputActionBinding* SelectRelease=nullptr;
    FInputActionBinding* OrderPress=nullptr;FInputActionBinding* OrderRelease=nullptr;
    auto* Input=PC->GetInputComponent();
    for (int32 Index=0;Index<Input->GetNumActionBindings();++Index)
    {
        auto& Binding=Input->GetActionBinding(Index);
        if (Binding.GetActionName()==TEXT("PaxSelect")) {if(Binding.KeyEvent==IE_Pressed)SelectPress=&Binding;else if(Binding.KeyEvent==IE_Released)SelectRelease=&Binding;}
        if (Binding.GetActionName()==TEXT("PaxOrbitHold")) {if(Binding.KeyEvent==IE_Pressed)OrderPress=&Binding;else if(Binding.KeyEvent==IE_Released)OrderRelease=&Binding;}
    }
    if (!TestTrue(TEXT("The real selection and context bindings exist"),SelectPress&&SelectRelease&&OrderPress&&OrderRelease)) {return false;}
    const auto ClickStar=[&](int32 SystemId)
    {
        Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(SystemId);
        Fixture.Viewport->TestMouse=FVector2D(960,540);
        Fixture.PaintAt(FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000));
        SelectPress->ActionDelegate.Execute(EKeys::LeftMouseButton);
        SelectRelease->ActionDelegate.Execute(EKeys::LeftMouseButton);
    };
    ClickStar(First);
    ClickStar(Second);
    TestTrue(TEXT("Both clicked stars become ordered waypoints"),
        PC->GetCampaignRouteWaypoints()==TArray<int32>({First,Second}));
    TestTrue(TEXT("Planning never changes the authoritative campaign"),Domain.StateHash()==BeforePlanning);
    TestEqual(TEXT("The map marks both waypoints"),Map->GetRouteMarkerCount(),2);
    TestEqual(TEXT("The map draws both route legs"),Map->GetRouteLegCount(),2);
    TestTrue(TEXT("The map keeps the planned chain"),Map->GetRoutePlanWaypoints()==TArray<int32>({First,Second}));
    auto* Status=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("RouteStatus")));
    if (!TestNotNull(TEXT("The route panel has a live status"),Status)) {return false;}
    TestTrue(TEXT("The panel shows the planned stage count and destination"),
        Status->GetText().ToString().Contains(TEXT("Planung"))&&Status->GetText().ToString().Contains(TEXT("Etappen")));
    auto* Start=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("RouteStart")));
    if (!TestNotNull(TEXT("The planned route can be started from the panel"),Start)) {return false;}
    TestTrue(TEXT("Two reachable legs enable the start action"),Start->GetIsEnabled());

    // Select the first star again so the cursor ray is over a valid target,
    // then confirm with the real right-click context gesture.
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(Second);
    Fixture.PaintAt(FSlateApplication::Get().GetCursorPos()+FVector2D(5000,5000));
    OrderPress->ActionDelegate.Execute(EKeys::RightMouseButton);
    OrderRelease->ActionDelegate.Execute(EKeys::RightMouseButton);
    Fleet=Domain.GetFleet(Empire,1);
    if (!TestTrue(TEXT("The right click starts the authoritative route"),Fleet&&Fleet->Route.Waypoints.size()==2)) {return false;}
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(0.25);
    Fleet=Domain.GetFleet(Empire,1);
    TestTrue(TEXT("The first leg is already under way"),Fleet&&Fleet->Route.bLegInProgress&&Fleet->Route.NextWaypointIndex==0);
    for (const int32 Id:Roster)
    {
        const auto* Ship=Domain.FindShip(Id);
        TestTrue(TEXT("Every fleet member flies the first leg"),Ship&&Ship->TransitTicks>0&&Ship->DestinationSystemId==First);
    }
    TestTrue(TEXT("The map keeps both markers for the active route"),Map->GetRouteMarkerCount()==2);

    int32 Step=0;
    while (Step<400&&Domain.GetFleet(Empire,1)&&!Domain.GetFleet(Empire,1)->Route.Waypoints.empty())
    {
        Session->AdvanceForTesting(0.25);
        ++Step;
        Fleet=Domain.GetFleet(Empire,1);
        if (Fleet&&Fleet->Route.NextWaypointIndex==1) {break;}
    }
    Fleet=Domain.GetFleet(Empire,1);
    if (!TestTrue(TEXT("Arrival advances the route to its second leg"),Fleet&&Fleet->Route.NextWaypointIndex==1&&Fleet->Route.bLegInProgress)) {return false;}
    TestTrue(TEXT("The second leg is dispatched by the simulation toward the last waypoint"),
        Domain.FindShip(Roster[0])->TransitTicks>0&&Domain.FindShip(Roster[0])->DestinationSystemId==Second);
    PC->PlayerTick(0.f);
    Shell->RefreshFleetRoutePanel();
    Status=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("RouteStatus")));
    if (!TestNotNull(TEXT("The route panel survives the live stage change"),Status)) {return false;}
    TestTrue(TEXT("The panel status follows the live stage"),Status->GetText().ToString().Contains(TEXT("Etappe 2")));

    Step=0;
    while (Step<400&&Domain.GetFleet(Empire,1)&&!Domain.GetFleet(Empire,1)->Route.Waypoints.empty())
    {Session->AdvanceForTesting(0.25);++Step;}
    Fleet=Domain.GetFleet(Empire,1);
    TestTrue(TEXT("The completed route clears itself"),Fleet&&Fleet->Route.Waypoints.empty());
    for (const int32 Id:Roster)
    {
        const auto* Ship=Domain.FindShip(Id);
        TestTrue(TEXT("Every fleet member reaches the last waypoint"),Ship&&Ship->SystemId==Second&&Ship->TransitTicks==0);
    }
    PC->PlayerTick(0.f);
    TestTrue(TEXT("The map clears its markers after completion"),Map->GetRouteMarkerCount()==0);

    // A second plan can be started from the panel button and cancelled again.
    Plan=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("RoutePlan")));
    if (!TestNotNull(TEXT("The fleet can plan another route"),Plan)) {return false;}
    Plan->OnClicked.Broadcast();
    int32 ReturnA=0,ReturnB=0;
    for (const int32 Candidate:Domain.GetReachableSystemIds(Empire,Second))
    {if(Candidate!=Second){ReturnA=Candidate;break;}}
    for (const int32 Candidate:Domain.GetReachableSystemIds(Empire,ReturnA))
    {if(Candidate!=ReturnA&&Candidate!=Second){ReturnB=Candidate;break;}}
    if (!TestTrue(TEXT("The second route has two chained targets"),ReturnA>0&&ReturnB>0)) {return false;}
    ClickStar(ReturnA);
    ClickStar(ReturnB);
    Start=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("RouteStart")));
    if (!TestNotNull(TEXT("The second route can start from the panel"),Start)||!TestTrue(TEXT("The second route is startable"),Start->GetIsEnabled())) {return false;}
    Start->OnClicked.Broadcast();
    Fleet=Domain.GetFleet(Empire,1);
    if (!TestTrue(TEXT("The panel start button submits the real route"),Fleet&&Fleet->Route.Waypoints.size()==2)) {return false;}
    auto* Cancel=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("RouteCancel")));
    if (!TestNotNull(TEXT("An active route offers a cancel action"),Cancel)) {return false;}
    Cancel->OnClicked.Broadcast();
    Fleet=Domain.GetFleet(Empire,1);
    TestTrue(TEXT("Cancel clears the authoritative route"),Fleet&&Fleet->Route.Waypoints.empty());
    PC->PlayerTick(0.f);
    TestEqual(TEXT("Cancel clears the map route"),Map->GetRouteMarkerCount(),0);
    return true;
}
// Three playable races and two seeds must derive a valid frontier, and a live
// campaign must show the AI posture, move its fleet through real ticks, and
// open the highlighted frontier from the empire page with real keyboard input.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAiBorderStrategyTest,"Pax.Campaign.Visual.UiMotion.AiBorderStrategy",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAiBorderStrategyTest::RunTest(const FString&)
{
    for (const int32 Preset : {2, 3, 4})
    {
        for (const int32 Seed : {7, 42})
        {
            FPaxCampaign Sim;
            FPaxCampaignSetup Setup;
            Setup.bExpandedCatalog = true;
            Setup.Seed = Seed;
            Setup.SystemCount = 8;
            Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(Preset);
            Setup.FreeTravelVersion = 1;
            if (!TestTrue(*FString::Printf(TEXT("Preset %d seed %d starts"), Preset, Seed), Sim.NewGame(Setup).Ok())) { return false; }
            Sim.SetEmpireAI(1, true);
            Sim.AdvanceTicks(700);
            const FPaxAiBorderReport Report = Sim.GetAiBorderReport(1);
            AddInfo(FString::Printf(TEXT("Preset %d seed %d: phase %d border %d target %d scout %d strength %d:%d"),
                Preset, Seed, static_cast<int32>(Report.Phase), Report.BorderSystemId, Report.TargetSystemId,
                Report.ScoutDistance, Report.OwnStrength, Report.TargetStrength));
            if (!TestTrue(*FString::Printf(TEXT("Preset %d seed %d has a real frontier and target"),
                Preset, Seed), Report.HomeSystemId > 0 && Report.BorderSystemId > 0 && Report.TargetSystemId > 0)) { return false; }
            if (!TestTrue(*FString::Printf(TEXT("Preset %d seed %d leaves the holding posture"),
                Preset, Seed), Report.Phase != EPaxAiBorderPhase::Holding)) { return false; }
            if (!TestTrue(*FString::Printf(TEXT("Preset %d seed %d keeps a finite scouting distance"),
                Preset, Seed), Report.ScoutDistance >= 0)) { return false; }
        }
    }

    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A direct-travel campaign with a live AI starts"), Fixture.Initialize(false, true))) { return false; }
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    auto* PC = Fixture.Controller;
    auto* Session = Fixture.Session;
    auto* Shell = PC->GetAppShell();
    APaxGalaxyMapActor* Map = nullptr;
    for (TActorIterator<APaxGalaxyMapActor> It(Fixture.World); It; ++It) { Map = *It; break; }
    if (!TestNotNull(TEXT("The real galaxy map is present"), Map) || !TestNotNull(TEXT("The campaign shell is present"), Shell)) { return false; }
    if (!TestTrue(TEXT("The fixture AI can be re-enabled"), Session->SetEmpireAIForTesting(1, true).Ok())) { return false; }
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    Session->SetUserPaused(false);

    bool bSawMassing = false, bSawAttack = false, bSawAssault = false, bSawArkReplacement = false, bSawEscort = false;
    FPaxAiBorderReport Last;
    const auto Sample = [&]()
    {
        Last = Session->GetCampaign()->GetAiBorderReport(1);
        if (Last.Phase == EPaxAiBorderPhase::Massing) { bSawMassing = true; }
        if (Last.bAssaultInProgress) { bSawAssault = true; }
        if (Last.bArkReplacementQueued) { bSawArkReplacement = true; }
        if (Last.bColonyEscort) { bSawEscort = true; }
        if (Last.Phase == EPaxAiBorderPhase::Attacking && !bSawAttack)
        {
            bSawAttack = true;
            AddInfo(FString::Printf(TEXT("Attack sample: assault=%d scouted=%d strength=%d own=%d target=%d border=%d targetSystem=%d committed=%d borderFleet=%d"),
                Last.bAssaultInProgress, Last.bScouted, Last.bStrengthReady, Last.OwnStrength, Last.TargetStrength,
                Last.BorderSystemId, Last.TargetSystemId, Last.CommittedFleetCount, Last.BorderFleetCount));
            TestTrue(TEXT("An attack is only reported after real scouting and a strength advantage"),
                Last.bScouted && Last.bStrengthReady && Last.OwnStrength > Last.TargetStrength);
        }
    };
    for (int32 Step = 0; Step < 2400 && !(bSawAttack && bSawAssault); ++Step)
    {
        Session->AdvanceForTesting(1.0);
        Sample();
    }
    for (int32 Step = 0; Step < 2400 && !(bSawEscort && bSawAssault); ++Step)
    {
        Session->AdvanceForTesting(1.0);
        Sample();
    }
    if (!bSawEscort)
    {
        // Force a remote colony target so the AI's own colonisation loop issues
        // the paid move and its escort from a real idle warship.
        auto& MutState = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
        int32 RemoteSystem = 0;
        for (auto& Planet : MutState.Planets)
        {
            if (Planet.OwnerEmpireId < 0 && !Planet.bDestroyed && Planet.SystemId != Last.HomeSystemId)
            {
                Planet.TypeId = 1;
                Planet.Climate = 0;
                RemoteSystem = Planet.SystemId;
                break;
            }
        }
        if (RemoteSystem)
        {
            for (auto& Planet : MutState.Planets)
            {
                if (Planet.SystemId == Last.HomeSystemId && Planet.OwnerEmpireId < 0) { Planet.bDestroyed = true; }
            }
            for (int32 Step = 0; Step < 400 && !bSawEscort; ++Step)
            {
                Session->AdvanceForTesting(1.0);
                Sample();
            }
        }
    }
    if (!TestTrue(TEXT("The AI frontier mirrors a real border and hostile target"),
        Last.BorderSystemId > 0 && Last.TargetSystemId > 0 && Last.BorderSystemId != Last.TargetSystemId)) { return false; }
    if (!TestTrue(TEXT("The AI gathered a real frontier fleet before attacking"), bSawMassing && Last.OwnStrength > 0)) { return false; }
    if (!TestTrue(TEXT("The AI scouted the target and launched its first attack"), bSawAttack)) { return false; }
    if (!TestTrue(TEXT("The assault really moves AI ships toward the scouted target"), bSawAssault)) { return false; }
    if (!TestTrue(TEXT("The AI replaces a consumed ark through its paid shipyard job"), bSawArkReplacement)) { return false; }
    if (!TestTrue(TEXT("The AI escorts a colonisation move with a warship"), bSawEscort)) { return false; }

    // A hostile ship next to the AI home must pin a real home defender.
    {
        auto& MutState = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
        TArray<int32> AiWarships;
        TArray<int32> PlayerShips;
        for (auto& Ship : MutState.Ships)
        {
            const auto* Design = Session->GetCampaign()->FindDesign(Ship.DesignId, Ship.DesignRevision);
            const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
            if (!Design || !Hull || Hull->Role == "Zivil") { continue; }
            if (Ship.OwnerEmpireId == 1) { if (Ship.Hull > 0) { AiWarships.Add(Ship.Id); } }
            else if (Ship.OwnerEmpireId == 0) { PlayerShips.Add(Ship.Id); }
        }
        const auto Neighbors = Session->GetCampaign()->GetNeighborSystemIds(Last.HomeSystemId);
        if (!TestTrue(TEXT("The AI home has a hostile approach system"), !Neighbors.empty() && AiWarships.Num() >= 2)) { return false; }
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto* Ship = const_cast<FPaxCampaignShip*>(Session->GetCampaign()->FindShip(AiWarships[Index]));
            if (Ship) { Ship->SystemId = Last.HomeSystemId; Ship->TransitTicks = 0; Ship->DestinationSystemId = 0; Ship->BattleId = 0; }
        }
        const int32 PlayerShipId = PlayerShips.Num() ? PlayerShips[0] : 0;
        if (!TestTrue(TEXT("A player ship exists for the home-threat probe"), PlayerShipId > 0)) { return false; }
        auto* Intruder = const_cast<FPaxCampaignShip*>(Session->GetCampaign()->FindShip(PlayerShipId));
        if (Intruder)
        {
            Intruder->Hull = FMath::Max(Intruder->MaxHull, 100);
            Intruder->SystemId = Neighbors[0];
            Intruder->TransitTicks = 0;
            Intruder->DestinationSystemId = 0;
            Intruder->BattleId = 0;
        }
        const FPaxAiBorderReport Threatened = Session->GetCampaign()->GetAiBorderReport(1);
        if (!TestTrue(TEXT("The adjacent hostile fleet marks the home as threatened and reserves a defender"),
            Threatened.bHomeThreatened && Threatened.ReserveShipId > 0)) { return false; }
        const int32 Defender = Threatened.ReserveShipId;
        Session->AdvanceForTesting(5.0);
        const auto* DefendingShip = Session->GetCampaign()->FindShip(Defender);
        TestTrue(TEXT("The reserved home defender stays in its home system"),
            DefendingShip && DefendingShip->SystemId == Last.HomeSystemId && DefendingShip->TransitTicks == 0);
        Last = Session->GetCampaign()->GetAiBorderReport(1);
    }

    const int32 AiEmpire = 1;
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Fixture.Window->SlatePrepass(1.f);
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("AiBorderStatus")));
    auto* Detail = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("AiBorderDetail")));
    auto* Focus = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("AiBorderFocus")));
    if (!TestNotNull(TEXT("The empire page exposes the live AI posture"), Status)
        || !TestNotNull(TEXT("The empire page exposes frontier details"), Detail)
        || !TestNotNull(TEXT("The frontier can be opened on the map"), Focus)) { return false; }
    TestTrue(TEXT("The posture names the race and the current phase"),
        !Status->GetText().ToString().IsEmpty() && Status->GetText().ToString().Contains(TEXT(" · ")));
    TestTrue(TEXT("The detail readout shows border, scouting and strength"),
        Detail->GetText().ToString().Contains(TEXT("Grenzsystem"))
        && Detail->GetText().ToString().Contains(TEXT("Aufklärung"))
        && Detail->GetText().ToString().Contains(TEXT("Stärke")));
    if (!TestTrue(TEXT("The focused frontier action is enabled"), Focus->GetIsEnabled())) { return false; }

    FSlateApplication& App = FSlateApplication::Get();
    if (!TestTrue(TEXT("The frontier action takes real keyboard focus"), App.SetKeyboardFocus(Focus->TakeWidget(), EFocusCause::SetDirectly))) { return false; }
    const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    TestTrue(TEXT("Keyboard activation opens the galaxy page"), Shell->GetScreen() == EPaxAppScreen::Galaxy);
    TestEqual(TEXT("Both the frontier and the target are marked on the real map"), Map->GetAiBorderFocusMarkerCount(), 2);
    TestTrue(TEXT("The map marks the same frontier the report names"),
        Map->GetAiBorderFocusSystems().Num() == 2 && Map->GetAiBorderFocusSystems()[0] == Last.BorderSystemId
        && Map->GetAiBorderFocusSystems()[1] == Last.TargetSystemId);
    TestTrue(TEXT("The campaign state still belongs to the same AI empire"), Session->GetCampaign()->FindEmpire(AiEmpire) != nullptr);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrontierSectorCrisisPin, "Pax.Campaign.Visual.UiMotion.FrontierSectorCrisis",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFrontierSectorCrisisPin::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A frontier campaign starts on the real local controller"), Fixture.Initialize(false, true, true)))
    {
        if (Fixture.Session) { AddInfo(FString::Printf(TEXT("Campaign error: %s"), *Fixture.Session->GetLastError())); }
        return false;
    }
    auto* PC = Fixture.Controller;
    auto* Shell = PC->GetAppShell();
    auto* Session = Fixture.Session;
    const FPaxCampaign* Domain = Session->GetCampaign();
    if (!TestNotNull(TEXT("Campaign domain"), Domain) || !TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }

    const FPaxFrontierSector Pending = Domain->GetFrontierSector();
    if (!TestTrue(TEXT("The frontier sector is a real campaign site"), Pending.SystemId > 0 && Pending.HomeSystemId == 1)
        || !TestEqual(TEXT("The crisis starts pending"), static_cast<int32>(Pending.State), static_cast<int32>(EPaxFrontierSectorState::Pending)))
    {
        return false;
    }

    Session->SetUserPaused(false);
    Session->AdvanceForTesting(151.0);
    const FPaxFrontierSector Opened = Domain->GetFrontierSector();
    if (!TestEqual(TEXT("Real simulation ticks open the crisis"), static_cast<int32>(Opened.State), static_cast<int32>(EPaxFrontierSectorState::Open)))
    {
        return false;
    }

    int32 ShipId = 0;
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId != Session->GetPlayerEmpireId() || Ship.Hull <= 0 || Ship.SystemId != 1) { continue; }
        const auto* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (Hull && Hull->Role != "Zivil") { ShipId = Ship.Id; break; }
    }
    if (!TestTrue(TEXT("A real player warship can answer the crisis"), ShipId > 0)) { return false; }
    FPaxCampaignCommand Move;
    Move.Kind = EPaxCampaignCommandKind::Move;
    Move.EmpireId = Session->GetPlayerEmpireId();
    Move.ShipId = ShipId;
    Move.DestinationSystemId = Opened.SystemId;
    if (!TestTrue(TEXT("The local campaign accepts the real move order"), Session->SubmitCommand(Move))) { return false; }
    Session->AdvanceForTesting(35.0);
    const auto* Ship = Domain->FindShip(ShipId);
    if (!TestTrue(TEXT("The ship reaches the sector through real transit ticks"), Ship && Ship->SystemId == Opened.SystemId && Ship->TransitTicks == 0))
    {
        return false;
    }

    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Fixture.Window->SlatePrepass(1.f);
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FrontierStatus")));
    auto* Detail = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FrontierDetail")));
    auto* Evacuate = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FrontierEvacuate")));
    auto* Trade = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FrontierTrade")));
    auto* Defend = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FrontierDefend")));
    auto* Focus = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FrontierFocus")));
    if (!TestNotNull(TEXT("The empire page exposes the sector status"), Status)
        || !TestNotNull(TEXT("The empire page exposes sector details"), Detail)
        || !TestNotNull(TEXT("Evacuation is selectable"), Evacuate)
        || !TestNotNull(TEXT("Trade is selectable"), Trade)
        || !TestNotNull(TEXT("Gate defence is selectable"), Defend)
        || !TestNotNull(TEXT("The sector can be shown on the map"), Focus))
    {
        return false;
    }
    TestTrue(TEXT("The status names the open crisis and its deadline"),
        Status->GetText().ToString().Contains(TEXT("Krise offen")));
    TestTrue(TEXT("The detail exposes civilians and the home connection"),
        Detail->GetText().ToString().Contains(TEXT("Zivilbev\u00f6lkerung"))
        && Detail->GetText().ToString().Contains(TEXT("Heimatverbindung")));
    TestTrue(TEXT("All three real decisions are available after arrival"),
        Evacuate->GetIsEnabled() && Trade->GetIsEnabled() && Defend->GetIsEnabled() && Focus->GetIsEnabled());

    FSlateApplication& App = FSlateApplication::Get();
    RevealInScrollBox(Evacuate);
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    if (!TestTrue(TEXT("The evacuation row takes explicit real focus"),
        App.SetKeyboardFocus(Evacuate->TakeWidget(), EFocusCause::SetDirectly))) { return false; }
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    for (int32 Step = 0; Step < 3; ++Step)
    {
        SlateGamepadPress(App, EKeys::Gamepad_DPad_Down);
        Fixture.Window->SlatePrepass(1.f);
        Fixture.PaintAt(FVector2D::ZeroVector);
    }
    if (!TestTrue(TEXT("Real D-pad navigation reaches the sector map action"),
        App.GetKeyboardFocusedWidget() == Focus->TakeWidget())) { return false; }
    RevealInScrollBox(Focus);
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    SlateGamepadPress(App, EKeys::Gamepad_FaceButton_Bottom);
    TestTrue(TEXT("Gamepad A switches to the galaxy page"), Shell->GetScreen() == EPaxAppScreen::Galaxy);
    TActorIterator<APaxGalaxyMapActor> MapIt(Fixture.World);
    auto* Map = MapIt ? *MapIt : nullptr;
    if (!TestNotNull(TEXT("The real galaxy map exists"), Map)) { return false; }
    TestEqual(TEXT("Sector and home are marked on the real map"), Map->GetFrontierFocusMarkerCount(), 2);
    TestTrue(TEXT("The map marks the same sector the campaign reports"),
        Map->GetFrontierFocusSystems().Num() == 2 && Map->GetFrontierFocusSystems()[0] == Opened.SystemId
        && Map->GetFrontierFocusSystems()[1] == Opened.HomeSystemId);

    Shell->ShowScreen(EPaxAppScreen::Empire);
    Fixture.Window->SlatePrepass(1.f);
    Evacuate = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FrontierEvacuate")));
    auto* ResolvedStatus = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FrontierStatus")));
    auto* ResolvedDetail = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FrontierDetail")));
    if (!TestNotNull(TEXT("The evacuation action survives the page switch"), Evacuate)
        || !TestNotNull(TEXT("The resolved status is readable"), ResolvedStatus)
        || !TestNotNull(TEXT("The resolved detail is readable"), ResolvedDetail))
    {
        return false;
    }
    const auto* HomeColony = Domain->FindPlanet(Opened.HomeSystemId * 10 + 1);
    const auto* SectorColony = Domain->FindPlanet(Opened.ColonyPlanetId);
    const int32 PopulationBefore = HomeColony ? HomeColony->Population : 0;
    const int32 InfluenceBefore = Domain->FindEmpire(Session->GetPlayerEmpireId())->Stock.Influence;
    RevealInScrollBox(Evacuate);
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    if (!TestTrue(TEXT("A real mouse click activates evacuation"),
        SlateClickWidget(Fixture, Evacuate))) { return false; }

    const FPaxFrontierSector Resolved = Domain->GetFrontierSector();
    TestTrue(TEXT("Evacuation resolves the real campaign site"), Resolved.State == EPaxFrontierSectorState::Resolved && Resolved.bSuccess);
    TestEqual(TEXT("Evacuation records the intended choice"), static_cast<int32>(Resolved.Choice), static_cast<int32>(EPaxFrontierSectorChoice::Evacuate));
    TestTrue(TEXT("The civilian population moves to the home colony"),
        HomeColony && SectorColony && SectorColony->Population == 0
        && HomeColony->Population == PopulationBefore + Opened.CivilianPopulation);
    TestTrue(TEXT("The resolution pays real influence"), Domain->FindEmpire(Session->GetPlayerEmpireId())->Stock.Influence >= InfluenceBefore + FPaxCampaign::FrontierEvacuationReward.Influence);
    TestTrue(TEXT("The result carries a completion rating and continues the open game"),
        Resolved.ResultStars > 0 && Domain->GetOutcome(Session->GetPlayerEmpireId()) == EPaxCampaignOutcome::Ongoing);
    TestTrue(TEXT("The UI shows the completion rating and open-game continuation"),
        ResolvedStatus->GetText().ToString().Contains(TEXT("gesichert"))
        && ResolvedDetail->GetText().ToString().Contains(TEXT("Abschlussbewertung"))
        && ResolvedDetail->GetText().ToString().Contains(TEXT("offene Kampagne")));
    return true;
}
// The two longer branches must not be data-only: a real order starts a convoy
// that returns through transit ticks, and gate defence must spawn a hostile
// raider in the same sector and let the normal battle/tick pipeline resolve it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrontierSectorOperationsPin, "Pax.Campaign.Visual.UiMotion.FrontierSectorOperations",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFrontierSectorOperationsPin::RunTest(const FString&)
{
    const auto Prepare = [this](FControllerInputFixture& F, FPaxFrontierSector& Site, int32& ShipId) -> bool
    {
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = true;
        Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
        Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.SalvageVersion = 1;
        Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        Setup.FreeTravelVersion = Setup.RangeTacticsVersion = Setup.EscortVersion = Setup.CombatBalanceVersion = 1;
        Setup.FrontierSectorVersion = Setup.FreePortVersion = 1;
        if (!TestTrue(TEXT("The current frontier operations campaign starts"), F.Initialize(Setup))) { return false; }
        auto* S = F.Session;
        const FPaxCampaign* D = S ? S->GetCampaign() : nullptr;
        if (!TestNotNull(TEXT("Operations domain"), D)) { return false; }
        S->SetUserPaused(false);
        S->AdvanceForTesting(151.0);
        Site = D->GetFrontierSector();
        if (!TestTrue(TEXT("The operations crisis opens through ticks"), Site.State == EPaxFrontierSectorState::Open)) { return false; }
        for (const auto& Candidate : D->GetState().Ships)
        {
            if (Candidate.OwnerEmpireId != S->GetPlayerEmpireId() || Candidate.Hull <= 0 || Candidate.SystemId != 1) { continue; }
            const auto* Design = D->FindDesign(Candidate.DesignId, Candidate.DesignRevision);
            const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
            if (Hull && Hull->Role != "Zivil") { ShipId = Candidate.Id; break; }
        }
        if (!TestTrue(TEXT("A real warship answers the operations crisis"), ShipId > 0)) { return false; }
        FPaxCampaignCommand Move;
        Move.Kind = EPaxCampaignCommandKind::Move;
        Move.EmpireId = S->GetPlayerEmpireId();
        Move.ShipId = ShipId;
        Move.DestinationSystemId = Site.SystemId;
        if (!TestTrue(TEXT("The operations move order is accepted"), S->SubmitCommand(Move))) { return false; }
        S->AdvanceForTesting(35.0);
        const auto* Ship = D->FindShip(ShipId);
        if (!TestTrue(TEXT("The warship reaches the frontier through transit"), Ship && Ship->SystemId == Site.SystemId && Ship->TransitTicks == 0))
        {
            return false;
        }
        PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
        ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
        auto* Shell = F.Controller->GetAppShell();
        Shell->ShowScreen(Shell->GetScreen());
        Shell->ShowScreen(EPaxAppScreen::Empire);
        F.Window->SlatePrepass(1.f);
        return TestTrue(TEXT("The empire page is live for the operations decision"), Shell->GetScreen() == EPaxAppScreen::Empire);
    };
    const auto Activate = [this](FControllerInputFixture& F, const TCHAR* WidgetName) -> bool
    {
        auto* Button = Cast<UPaxShellActionButton>(F.Controller->GetAppShell()->WidgetTree->FindWidget(WidgetName));
        if (!TestNotNull(*FString::Printf(TEXT("The action %s exists"), WidgetName), Button)
            || !TestTrue(*FString::Printf(TEXT("The action %s is enabled"), WidgetName), Button->GetIsEnabled()))
        {
            return false;
        }
        FSlateApplication& App = FSlateApplication::Get();
        if (!TestTrue(TEXT("The action takes real keyboard focus"), App.SetKeyboardFocus(Button->TakeWidget(), EFocusCause::SetDirectly)))
        {
            return false;
        }
        const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyDownEvent(Enter);
        App.ProcessKeyUpEvent(Enter);
        return true;
    };

    {
        FControllerInputFixture F;
        FPaxFrontierSector Site;
        int32 ShipId = 0;
        if (!Prepare(F, Site, ShipId)) { return false; }
        const int32 EnergyBefore = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Energy;
        const int32 AlloysBefore = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Alloys;
        const int32 InfluenceBefore = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence;
        if (!Activate(F, TEXT("FrontierTrade"))) { return false; }
        Site = F.Session->GetCampaign()->GetFrontierSector();
        if (!TestTrue(TEXT("The trade order starts a real convoy operation"), Site.State == EPaxFrontierSectorState::Active
            && Site.Choice == EPaxFrontierSectorChoice::TradeRoute && Site.ConvoyShipId > 0))
        {
            return false;
        }
        const int32 Convoy = Site.ConvoyShipId;
        F.Session->AdvanceForTesting(140.0);
        Site = F.Session->GetCampaign()->GetFrontierSector();
        const auto* ConvoyShip = F.Session->GetCampaign()->FindShip(Convoy);
        TestTrue(TEXT("The convoy returns home and resolves the route"), Site.State == EPaxFrontierSectorState::Resolved
            && Site.bSuccess && ConvoyShip && ConvoyShip->SystemId == Site.HomeSystemId);
        const auto& Stock = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock;
        TestTrue(TEXT("The completed route pays real energy and alloys"),
            Stock.Energy >= EnergyBefore + FPaxCampaign::FrontierTradeReward.Energy
            && Stock.Alloys >= AlloysBefore + FPaxCampaign::FrontierTradeReward.Alloys);
        TestTrue(TEXT("The completed route pays real influence and a rating"),
            Stock.Influence >= InfluenceBefore + FPaxCampaign::FrontierTradeReward.Influence && Site.ResultStars > 0);
    }

    {
        FControllerInputFixture F;
        FPaxFrontierSector Site;
        int32 ShipId = 0;
        if (!Prepare(F, Site, ShipId)) { return false; }
        const int32 InfluenceBefore = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence;
        if (!Activate(F, TEXT("FrontierDefend"))) { return false; }
        Site = F.Session->GetCampaign()->GetFrontierSector();
        const auto* Raider = Site.RaiderShipId > 0 ? F.Session->GetCampaign()->FindShip(Site.RaiderShipId) : nullptr;
        if (!TestTrue(TEXT("Gate defence spawns a real hostile raider in the sector"),
            Site.State == EPaxFrontierSectorState::Active && Site.Choice == EPaxFrontierSectorChoice::DefendGate
            && Raider && Raider->OwnerEmpireId == 1 && Raider->Hull > 0 && Raider->SystemId == Site.SystemId))
        {
            return false;
        }
        // Stop at the actual resolution. Continuing to 260 seconds after an
        // early defeat lets passive influence income mask the failure penalty;
        // the test owns the battle outcome, not the unrelated economy window.
        for (int32 Step = 0; Step != 260 && Site.State != EPaxFrontierSectorState::Resolved; ++Step)
        {
            F.Session->AdvanceForTesting(1.0);
            Site = F.Session->GetCampaign()->GetFrontierSector();
        }
        if (!TestTrue(TEXT("The normal battle pipeline resolves the gate defence"), Site.State == EPaxFrontierSectorState::Resolved))
        {
            return false;
        }
        const auto& Stock = F.Session->GetCampaign()->FindEmpire(F.Session->GetPlayerEmpireId())->Stock;
        if (Site.bSuccess)
        {
            // The gross reward is paid at resolution; the 260-second advance
            // also charges live fleet upkeep. Compare the net account gain, not
            // the gross reward in isolation.
            TestTrue(TEXT("A successful gate defence pays a net defence reward"),
                Stock.Influence > InfluenceBefore);
        }
        else
        {
            TestTrue(TEXT("A lost gate defence costs real influence"),
                Stock.Influence <= InfluenceBefore);
        }
    }
    return true;
}
// The frontier panel is exercised with the same real input paths as the free
// port: actual Slate mouse clicks, actual gamepad D-pad focus traversal and A,
// page switches, and state changes driven by real campaign ticks.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrontierPointerInputPin, "Pax.Campaign.UI.FrontierPointerInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFrontierPointerInputPin::RunTest(const FString&)
{
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };

    const auto Prepare = [this](FControllerInputFixture& F, FPaxFrontierSector& Site, int32& ShipId) -> bool
    {
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = true;
        Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
        Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.SalvageVersion = 1;
        Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        Setup.FreeTravelVersion = Setup.RangeTacticsVersion = Setup.EscortVersion = Setup.CombatBalanceVersion = 1;
        Setup.FrontierSectorVersion = Setup.FreePortVersion = 1;
        if (!TestTrue(TEXT("The pointer frontier campaign starts"), F.Initialize(Setup))) { return false; }
        auto* Session = F.Session;
        const FPaxCampaign* Domain = Session ? Session->GetCampaign() : nullptr;
        if (!TestNotNull(TEXT("The pointer frontier domain exists"), Domain)) { return false; }
        Session->SetUserPaused(false);
        Session->AdvanceForTesting(151.0);
        Site = Domain->GetFrontierSector();
        if (!TestTrue(TEXT("The pointer crisis opens through real ticks"), Site.State == EPaxFrontierSectorState::Open)) { return false; }
        for (const auto& Candidate : Domain->GetState().Ships)
        {
            if (Candidate.OwnerEmpireId != Session->GetPlayerEmpireId() || Candidate.Hull <= 0 || Candidate.SystemId != 1) { continue; }
            const auto* Design = Domain->FindDesign(Candidate.DesignId, Candidate.DesignRevision);
            const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
            if (Hull && Hull->Role != "Zivil") { ShipId = Candidate.Id; break; }
        }
        if (!TestTrue(TEXT("A real warship answers the pointer crisis"), ShipId > 0)) { return false; }
        FPaxCampaignCommand Move;
        Move.Kind = EPaxCampaignCommandKind::Move;
        Move.EmpireId = Session->GetPlayerEmpireId();
        Move.ShipId = ShipId;
        Move.DestinationSystemId = Site.SystemId;
        if (!TestTrue(TEXT("The pointer move order is accepted"), Session->SubmitCommand(Move))) { return false; }
        Session->AdvanceForTesting(35.0);
        const auto* Ship = Domain->FindShip(ShipId);
        if (!TestTrue(TEXT("The pointer warship reaches the sector through transit"), Ship && Ship->SystemId == Site.SystemId && Ship->TransitTicks == 0))
        {
            return false;
        }
        auto* Shell = F.Controller->GetAppShell();
        Shell->ShowScreen(Shell->GetScreen());
        Shell->ShowScreen(EPaxAppScreen::Empire);
        F.FinishScreenSwitch();
        return TestTrue(TEXT("The pointer campaign is live on the empire page"), Shell->GetScreen() == EPaxAppScreen::Empire);
    };

    const auto Find = [this](FControllerInputFixture& F, const TCHAR* Action) -> UPaxShellActionButton*
    {
        F.Window->SlatePrepass(1.f);
        F.PaintAt(FVector2D::ZeroVector);
        return FindShellButton(F.Controller->GetAppShell(), Action);
    };

    const auto Click = [this](FControllerInputFixture& F, UPaxShellActionButton* Button) -> bool
    {
        if (!Button) { return false; }
        RevealInScrollBox(Button);
        F.Window->SlatePrepass(1.f);
        F.PaintAt(FVector2D::ZeroVector);
        return TestTrue(*FString::Printf(TEXT("The real mouse click reaches %s"), *Button->GetFName().ToString()),
            SlateClickWidget(F, Button));
    };

    const auto GamepadActivate = [this](FControllerInputFixture& F, UPaxShellActionButton* Start,
        int32 DownCount, UPaxShellActionButton* Expected) -> bool
    {
        if (!Start || !Expected) { return false; }
        RevealInScrollBox(Start);
        F.Window->SlatePrepass(1.f);
        F.PaintAt(FVector2D::ZeroVector);
        FSlateApplication& App = FSlateApplication::Get();
        if (!TestTrue(TEXT("The first frontier row takes explicit real focus"),
            App.SetKeyboardFocus(Start->TakeWidget(), EFocusCause::SetDirectly)))
        {
            return false;
        }
        F.Window->SlatePrepass(1.f);
        F.PaintAt(FVector2D::ZeroVector);
        for (int32 Step = 0; Step < DownCount; ++Step)
        {
            SlateGamepadPress(App, EKeys::Gamepad_DPad_Down);
            F.Window->SlatePrepass(1.f);
            F.PaintAt(FVector2D::ZeroVector);
        }
        if (!TestTrue(TEXT("Real D-pad navigation reaches the intended frontier action"),
            App.GetKeyboardFocusedWidget() == Expected->TakeWidget()))
        {
            return false;
        }
        RevealInScrollBox(Expected);
        F.Window->SlatePrepass(1.f);
        F.PaintAt(FVector2D::ZeroVector);
        SlateGamepadPress(App, EKeys::Gamepad_FaceButton_Bottom);
        return true;
    };

    // Real mouse: map focus switches pages, and evacuation resolves the site.
    {
        FControllerInputFixture F;
        FPaxFrontierSector Site;
        int32 ShipId = 0;
        if (!Prepare(F, Site, ShipId)) { return false; }
        const FPaxCampaign* Domain = F.Session->GetCampaign();
        auto* Focus = Find(F, TEXT("FrontierFocus"));
        auto* Evacuate = Find(F, TEXT("FrontierEvacuate"));
        if (!TestNotNull(TEXT("The mouse map action exists"), Focus)
            || !TestNotNull(TEXT("The mouse evacuation action exists"), Evacuate)
            || !TestTrue(TEXT("The mouse map action is enabled"), Focus->GetIsEnabled())
            || !TestTrue(TEXT("The mouse evacuation action is enabled"), Evacuate->GetIsEnabled()))
        {
            return false;
        }
        if (!Click(F, Focus)) { return false; }
        F.FinishScreenSwitch();
        if (!TestTrue(TEXT("The real mouse click switches to the galaxy page"),
            F.Controller->GetAppShell()->GetScreen() == EPaxAppScreen::Galaxy))
        {
            return false;
        }
        TActorIterator<APaxGalaxyMapActor> MapIt(F.World);
        auto* Map = MapIt ? *MapIt : nullptr;
        if (!TestNotNull(TEXT("The real map exists after the mouse page switch"), Map)) { return false; }
        TestEqual(TEXT("The mouse page switch marks sector and home"), Map->GetFrontierFocusMarkerCount(), 2);
        TestTrue(TEXT("The mouse page switch preserves the real sector pair"),
            Map->GetFrontierFocusSystems().Num() == 2 && Map->GetFrontierFocusSystems()[0] == Site.SystemId
            && Map->GetFrontierFocusSystems()[1] == Site.HomeSystemId);

        F.ShowScreen(EPaxAppScreen::Empire);
        Evacuate = Find(F, TEXT("FrontierEvacuate"));
        // The evacuation command transfers into the first owned, populated
        // home-system colony, exactly as DoFrontierSector selects it. Planet
        // 11 is not guaranteed to be that colony in this expanded campaign.
        const FPaxCampaignPlanet* HomeColony = nullptr;
        for (const auto& Planet : Domain->GetState().Planets)
        {
            if (Planet.OwnerEmpireId == F.Session->GetPlayerEmpireId() && Planet.SystemId == Site.HomeSystemId
                && !Planet.bDestroyed && Planet.Population > 0)
            {
                HomeColony = &Planet;
                break;
            }
        }
        const auto* SectorColony = Domain->FindPlanet(Site.ColonyPlanetId);
        const int32 PopulationBefore = HomeColony ? HomeColony->Population : 0;
        const int32 Civilians = Site.CivilianPopulation;
        const int32 InfluenceBefore = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence;
        if (!TestNotNull(TEXT("The evacuation action survives the mouse page return"), Evacuate) || !Click(F, Evacuate)) { return false; }
        Site = Domain->GetFrontierSector();
        TestTrue(TEXT("The real mouse evacuation resolves the frontier site"),
            Site.State == EPaxFrontierSectorState::Resolved && Site.bSuccess
            && Site.Choice == EPaxFrontierSectorChoice::Evacuate);
        TestTrue(TEXT("The mouse evacuation moves the real civilian population"),
            HomeColony && SectorColony && SectorColony->Population == 0
            && HomeColony->Population == PopulationBefore + Civilians);
        TestTrue(TEXT("The mouse evacuation pays real influence and keeps the campaign open"),
            Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence >= InfluenceBefore + FPaxCampaign::FrontierEvacuationReward.Influence
            && Domain->GetOutcome(F.Session->GetPlayerEmpireId()) == EPaxCampaignOutcome::Ongoing);
    }

    // Real mouse: the gate-defence branch must spawn and resolve a real raider.
    {
        FControllerInputFixture F;
        FPaxFrontierSector Site;
        int32 ShipId = 0;
        if (!Prepare(F, Site, ShipId)) { return false; }
        const FPaxCampaign* Domain = F.Session->GetCampaign();
        auto* Defend = Find(F, TEXT("FrontierDefend"));
        if (!TestNotNull(TEXT("The mouse gate-defence action exists"), Defend)
            || !TestTrue(TEXT("The mouse gate-defence action is enabled"), Defend->GetIsEnabled())
            || !Click(F, Defend))
        {
            return false;
        }
        Site = Domain->GetFrontierSector();
        const auto* Raider = Site.RaiderShipId > 0 ? Domain->FindShip(Site.RaiderShipId) : nullptr;
        if (!TestTrue(TEXT("The real mouse gate defence starts an active raid"),
            Site.State == EPaxFrontierSectorState::Active && Site.Choice == EPaxFrontierSectorChoice::DefendGate
            && Raider && Raider->OwnerEmpireId == 1 && Raider->Hull > 0 && Raider->SystemId == Site.SystemId))
        {
            return false;
        }
        const int32 InfluenceBefore = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence;
        // See the keyboard branch: stop at resolution so post-battle income
        // cannot hide the influence penalty of a lost gate defence.
        for (int32 Step = 0; Step != 260 && Site.State != EPaxFrontierSectorState::Resolved; ++Step)
        {
            F.Session->AdvanceForTesting(1.0);
            Site = Domain->GetFrontierSector();
        }
        if (!TestTrue(TEXT("The normal battle pipeline resolves the mouse gate defence"),
            Site.State == EPaxFrontierSectorState::Resolved))
        {
            return false;
        }
        const auto& Stock = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock;
        if (Site.bSuccess)
        {
            // See the keyboard gate-defence branch: upkeep is charged during
            // the same 260-second resolution window.
            TestTrue(TEXT("A successful mouse gate defence pays a net defence reward"),
                Stock.Influence > InfluenceBefore);
        }
        else
        {
            TestTrue(TEXT("A lost mouse gate defence costs real influence"), Stock.Influence <= InfluenceBefore);
        }
    }

    // Real gamepad: D-pad traverses the sector actions, A switches pages and
    // starts the trade route, which then resolves through real transit ticks.
    {
        FControllerInputFixture F;
        FPaxFrontierSector Site;
        int32 ShipId = 0;
        if (!Prepare(F, Site, ShipId)) { return false; }
        auto* Evacuate = Find(F, TEXT("FrontierEvacuate"));
        auto* Focus = Find(F, TEXT("FrontierFocus"));
        if (!TestNotNull(TEXT("The gamepad evacuation start row exists"), Evacuate)
            || !TestNotNull(TEXT("The gamepad map action exists"), Focus)
            || !TestTrue(TEXT("The gamepad map action is enabled"), Focus->GetIsEnabled())
            || !GamepadActivate(F, Evacuate, 3, Focus))
        {
            return false;
        }
        F.FinishScreenSwitch();
        if (!TestTrue(TEXT("Gamepad A switches to the galaxy page"),
            F.Controller->GetAppShell()->GetScreen() == EPaxAppScreen::Galaxy))
        {
            return false;
        }
        TActorIterator<APaxGalaxyMapActor> MapIt(F.World);
        auto* Map = MapIt ? *MapIt : nullptr;
        if (!TestNotNull(TEXT("The real map exists after the gamepad page switch"), Map)) { return false; }
        TestEqual(TEXT("The gamepad page switch marks sector and home"), Map->GetFrontierFocusMarkerCount(), 2);
        TestTrue(TEXT("The gamepad page switch preserves the real sector pair"),
            Map->GetFrontierFocusSystems().Num() == 2 && Map->GetFrontierFocusSystems()[0] == Site.SystemId
            && Map->GetFrontierFocusSystems()[1] == Site.HomeSystemId);

        F.ShowScreen(EPaxAppScreen::Empire);
        Evacuate = Find(F, TEXT("FrontierEvacuate"));
        auto* Trade = Find(F, TEXT("FrontierTrade"));
        if (!TestNotNull(TEXT("The gamepad evacuation start row survives the page return"), Evacuate)
            || !TestNotNull(TEXT("The gamepad trade action exists"), Trade)
            || !TestTrue(TEXT("The gamepad trade action is enabled"), Trade->GetIsEnabled())
            || !GamepadActivate(F, Evacuate, 1, Trade))
        {
            return false;
        }
        const FPaxCampaign* Domain = F.Session->GetCampaign();
        const int32 EnergyBefore = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Energy;
        const int32 AlloysBefore = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Alloys;
        const int32 InfluenceBefore = Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence;
        Site = Domain->GetFrontierSector();
        if (!TestTrue(TEXT("Gamepad A starts the real trade operation"),
            Site.State == EPaxFrontierSectorState::Active && Site.Choice == EPaxFrontierSectorChoice::TradeRoute
            && Site.ConvoyShipId > 0))
        {
            return false;
        }
        const int32 Convoy = Site.ConvoyShipId;
        F.Session->AdvanceForTesting(140.0);
        Site = Domain->GetFrontierSector();
        const auto* ConvoyShip = Domain->FindShip(Convoy);
        TestTrue(TEXT("The gamepad trade convoy returns home and resolves the route"),
            Site.State == EPaxFrontierSectorState::Resolved && Site.bSuccess
            && ConvoyShip && ConvoyShip->SystemId == Site.HomeSystemId);
        TestTrue(TEXT("The gamepad trade route pays real resources, influence and a rating"),
            Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Energy >= EnergyBefore + FPaxCampaign::FrontierTradeReward.Energy
            && Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Alloys >= AlloysBefore + FPaxCampaign::FrontierTradeReward.Alloys
            && Domain->FindEmpire(F.Session->GetPlayerEmpireId())->Stock.Influence >= InfluenceBefore + FPaxCampaign::FrontierTradeReward.Influence
            && Site.ResultStars > 0);
    }
    return true;
}
// The free port is a live simulation object: contact, contract deliveries,
// an escort transit, a raid resolved by the normal battle pipeline, and a
// player blockade all run through the real campaign tick and command path.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFreePortCorridorPin, "Pax.Campaign.Visual.UiMotion.FreePortCorridor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFreePortCorridorPin::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A free-port campaign starts on the real local controller"), Fixture.Initialize(false, true, true, true)))
    {
        if (Fixture.Session) { AddInfo(FString::Printf(TEXT("Campaign error: %s"), *Fixture.Session->GetLastError())); }
        return false;
    }
    auto* PC = Fixture.Controller;
    auto* Shell = PC->GetAppShell();
    auto* Session = Fixture.Session;
    const FPaxCampaign* Domain = Session->GetCampaign();
    if (!TestNotNull(TEXT("Campaign domain"), Domain) || !TestNotNull(TEXT("Campaign shell"), Shell)) { return false; }

    const FPaxCampaignFreePort Pending = Domain->GetFreePort();
    if (!TestTrue(TEXT("The free port is a real neutral harbor"), Pending.SystemId > 0 && Pending.HomeSystemId == 1
        && Pending.SystemId != Pending.HomeSystemId && Pending.PortPlanetId > 0))
    {
        return false;
    }
    TestEqual(TEXT("The harbor starts before the contact tick"), static_cast<int32>(Pending.State), static_cast<int32>(EPaxFreePortState::Hidden));
    TestEqual(TEXT("The contact is scheduled from the simulation clock"), Pending.ContactTick, FPaxCampaign::FreePortContactTick);

    Session->SetUserPaused(false);
    Session->AdvanceForTesting(85.0);
    FPaxCampaignFreePort Port = Domain->GetFreePort();
    if (!TestEqual(TEXT("Real simulation ticks open the harbor offer"), static_cast<int32>(Port.State), static_cast<int32>(EPaxFreePortState::Offered))) { return false; }
    TestTrue(TEXT("Opening the offer does not invent a contract"), Port.ContractLevel == 0 && Port.TradeVolume > 0);

    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Fixture.Window->SlatePrepass(1.f);
    auto* Status = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FreePortStatus")));
    auto* Detail = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("FreePortDetail")));
    auto* Contract = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortContract")));
    auto* Escort = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortEscort")));
    auto* Blockade = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortBlockade")));
    auto* Focus = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortFocus")));
    if (!TestNotNull(TEXT("The empire page exposes the harbor status"), Status)
        || !TestNotNull(TEXT("The empire page exposes harbor details"), Detail)
        || !TestNotNull(TEXT("The contract action is selectable"), Contract)
        || !TestNotNull(TEXT("The escort action is selectable"), Escort)
        || !TestNotNull(TEXT("The blockade action is selectable"), Blockade)
        || !TestNotNull(TEXT("The harbor corridor can be shown on the real map"), Focus))
    {
        return false;
    }
    TestTrue(TEXT("The offer is readable with its remaining window"), Status->GetText().ToString().Contains(TEXT("Angebot")));
    TestTrue(TEXT("The detail exposes trade volume and reputation"),
        Detail->GetText().ToString().Contains(TEXT("Handelsvolumen")) && Detail->GetText().ToString().Contains(TEXT("Ruf")));
    TestTrue(TEXT("The contract is available while the offer is open"), Contract->GetIsEnabled());
    TestFalse(TEXT("The escort needs a running contract"), Escort->GetIsEnabled());

    FSlateApplication& App = FSlateApplication::Get();
    const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
    if (!TestTrue(TEXT("The corridor focus action takes real keyboard focus"), App.SetKeyboardFocus(Focus->TakeWidget(), EFocusCause::SetDirectly))) { return false; }
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    TestTrue(TEXT("Keyboard activation opens the galaxy page"), Shell->GetScreen() == EPaxAppScreen::Galaxy);
    TActorIterator<APaxGalaxyMapActor> MapIt(Fixture.World);
    auto* Map = MapIt ? *MapIt : nullptr;
    if (!TestNotNull(TEXT("The real galaxy map exists"), Map)) { return false; }
    TestEqual(TEXT("The harbor and home are marked on the real map"), Map->GetFreePortFocusMarkerCount(), 2);
    TestTrue(TEXT("The map marks the same corridor the campaign reports"),
        Map->GetFreePortFocusSystems().Num() == 2 && Map->GetFreePortFocusSystems()[0] == Port.SystemId
        && Map->GetFreePortFocusSystems()[1] == Port.HomeSystemId);

    Shell->ShowScreen(EPaxAppScreen::Empire);
    Fixture.Window->SlatePrepass(1.f);
    Contract = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortContract")));
    const auto* Player = Domain->FindEmpire(Session->GetPlayerEmpireId());
    if (!Player) { return false; }
    const int32 InfluenceBefore = Player->Stock.Influence;
    const int32 VolumeBefore = Port.TradeVolume;
    if (!TestTrue(TEXT("The contract action takes real keyboard focus"), App.SetKeyboardFocus(Contract->TakeWidget(), EFocusCause::SetDirectly))) { return false; }
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The real contract changes the campaign state"), Port.State == EPaxFreePortState::Contracted
        && Port.ContractLevel == 1 && Port.TradeVolume > VolumeBefore && Port.Reputation > 0);
    TestTrue(TEXT("The contract costs real influence"), Player->Stock.Influence <= InfluenceBefore - FPaxCampaign::FreePortContractInfluenceCost);

    const int32 DeliveriesBefore = Port.Deliveries;
    Session->AdvanceForTesting(70.0);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("Tick-driven deliveries arrive while the corridor runs"),
        Port.Deliveries > DeliveriesBefore && Port.TradeVolume > VolumeBefore);
    TestTrue(TEXT("The running contract remains readable in the UI"),
        Status->GetText().ToString().Contains(TEXT("Handelskorridor"))
        && Detail->GetText().ToString().Contains(TEXT("Lieferungen")));

    const int32 InfluenceBeforeBlockade = Player->Stock.Influence;
    // The shell deliberately locks one row briefly after a real press. The
    // simulation fast-forward does not advance wall time, so wait out that
    // real input lock before pressing the same contract row again.
    FPlatformProcess::Sleep(0.3f);
    Blockade = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortBlockade")));
    if (!TestTrue(TEXT("The blockade takes real keyboard focus"), App.SetKeyboardFocus(Blockade->TakeWidget(), EFocusCause::SetDirectly))) { return false; }
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The blockade stops the corridor and changes the real state"),
        Port.State == EPaxFreePortState::Blockaded && Port.TradeVolume == 0 && Port.ContractEndsTick == 0);
    TestTrue(TEXT("The blockade frees real influence"), Player->Stock.Influence >= InfluenceBeforeBlockade + FPaxCampaign::FreePortBlockadeInfluenceGain);

    Contract = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortContract")));
    FPlatformProcess::Sleep(0.3f);
    if (!TestTrue(TEXT("The blocked harbor can be reopened through the real contract"), Contract->GetIsEnabled())
        || !TestTrue(TEXT("The reopening contract takes keyboard focus"), App.SetKeyboardFocus(Contract->TakeWidget(), EFocusCause::SetDirectly)))
    {
        return false;
    }
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The second contract restores a tick-driven corridor"), Port.State == EPaxFreePortState::Contracted
        && Port.ContractLevel == 2 && Port.TradeVolume > 0);

    // Additive pointer coverage on the same live corridor: real D-pad focus plus A
    // blocks the reopened corridor, then a real Slate mouse click reopens it. The
    // earlier keyboard contract/blockade/reopen assertions above stay untouched.
    FPlatformProcess::Sleep(0.3f);
    Contract = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortContract")));
    auto* GamepadEscort = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortEscort")));
    Blockade = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortBlockade")));
    if (!TestNotNull(TEXT("The pointer check exposes the contract row"), Contract)
        || !TestNotNull(TEXT("The pointer check exposes the escort row"), GamepadEscort)
        || !TestNotNull(TEXT("The pointer check exposes the blockade row"), Blockade)
        || !TestTrue(TEXT("The escort row is enabled for the gamepad traversal"), GamepadEscort->GetIsEnabled())
        || !TestTrue(TEXT("The blockade row is enabled for the gamepad traversal"), Blockade->GetIsEnabled()))
    {
        return false;
    }
    if (!TestTrue(TEXT("The escort row takes real focus for the gamepad traversal"),
        App.SetKeyboardFocus(GamepadEscort->TakeWidget(), EFocusCause::SetDirectly)))
    {
        return false;
    }
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    SlateGamepadPress(App, EKeys::Gamepad_DPad_Down);
    TestTrue(TEXT("Real D-pad navigation reaches the blockade row"),
        App.GetKeyboardFocusedWidget() == Blockade->TakeWidget());
    SlateGamepadPress(App, EKeys::Gamepad_FaceButton_Bottom);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("Gamepad A blocks the real corridor"), Port.State == EPaxFreePortState::Blockaded
        && Port.TradeVolume == 0);
    TestTrue(TEXT("The gamepad-focused blockade row keeps the shared focus"),
        App.GetKeyboardFocusedWidget() == Blockade->TakeWidget());

    // The real press above locks input briefly; the simulation fast-forward does
    // not advance wall time, so wait before the distinct mouse activation.
    FPlatformProcess::Sleep(0.3f);
    Contract = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortContract")));
    if (!TestNotNull(TEXT("The mouse check exposes the contract row"), Contract)
        || !TestTrue(TEXT("The contract row is enabled after the gamepad blockade"), Contract->GetIsEnabled()))
    {
        return false;
    }
    RevealInScrollBox(Contract);
    Fixture.Window->SlatePrepass(1.f);
    Fixture.PaintAt(FVector2D::ZeroVector);
    if (!TestTrue(TEXT("A real mouse click reopens the corridor"), SlateClickWidget(Fixture, Contract))) { return false; }
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The mouse contract changes the real harbor state"), Port.State == EPaxFreePortState::Contracted
        && Port.TradeVolume > 0);
    TestTrue(TEXT("The clicked contract row keeps the shared focus"),
        App.GetKeyboardFocusedWidget() == Contract->TakeWidget());
    FPlatformProcess::Sleep(0.3f);

    int32 EscortShipId = 0;
    for (const auto& Ship : Domain->GetState().Ships)
    {
        if (Ship.OwnerEmpireId != Session->GetPlayerEmpireId() || Ship.Hull <= 0) { continue; }
        const auto* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (Hull && Hull->Role != "Zivil") { EscortShipId = Ship.Id; break; }
    }
    if (!TestTrue(TEXT("A real warship is available for the corridor"), EscortShipId > 0)) { return false; }
    Escort = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("FreePortEscort")));
    if (!TestTrue(TEXT("Escort becomes available with a running contract"), Escort->GetIsEnabled())
        || !TestTrue(TEXT("The escort action takes real keyboard focus"), App.SetKeyboardFocus(Escort->TakeWidget(), EFocusCause::SetDirectly)))
    {
        return false;
    }
    App.ProcessKeyDownEvent(Enter);
    App.ProcessKeyUpEvent(Enter);
    Port = Domain->GetFreePort();
    if (!TestTrue(TEXT("The escort order is accepted as a real ship assignment"),
        Port.EscortShipId == EscortShipId && Port.EscortShipId > 0))
    {
        return false;
    }
    Session->AdvanceForTesting(45.0);
    const auto* EscortShip = Domain->FindShip(EscortShipId);
    if (!TestTrue(TEXT("The escort traverses the corridor through real transit ticks"),
        EscortShip && EscortShip->SystemId == Port.SystemId && EscortShip->TransitTicks == 0))
    {
        return false;
    }

    Session->AdvanceForTesting(90.0);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The corridor spawns a real raider through ticks"), Port.RaiderShipId > 0
        && (Port.State == EPaxFreePortState::Contested || Port.State == EPaxFreePortState::Contracted
            || Port.State == EPaxFreePortState::Blockaded));
    Session->AdvanceForTesting(150.0);
    Port = Domain->GetFreePort();
    TestTrue(TEXT("The raid resolves through the normal battle and campaign tick pipeline"),
        Port.State == EPaxFreePortState::Contracted || Port.State == EPaxFreePortState::Blockaded);
    TestTrue(TEXT("The resolved corridor remains observable in the real UI"),
        Status->GetText().ToString().Contains(TEXT("Handelskorridor")) || Status->GetText().ToString().Contains(TEXT("gesperrt")));

    const auto Saved = Domain->Serialize();
    FPaxCampaign Reloaded;
    const auto Load = FPaxCampaign::Deserialize(Saved, Reloaded);
    TestTrue(TEXT("The free-port corridor persists through format 14"), Load.Ok()
        && Reloaded.GetFreePort().State == Port.State
        && Reloaded.GetFreePort().ContractLevel == Port.ContractLevel
        && Reloaded.GetFreePort().TradeVolume == Port.TradeVolume
        && Reloaded.GetFreePort().Deliveries == Port.Deliveries);
    return true;
}

// Real Slate touch events on the shipped HUD and the real scene viewport.
// Every action below starts as an OS-style touch event, passes through the
// production Slate hit test and APlayerController::InputTouch, and changes the
// authoritative campaign through the same commands as the other input paths.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTouchMapControlsPin,"Pax.Campaign.Visual.UiMotion.TouchMapControls",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTouchMapControlsPin::RunTest(const FString&)
{
    FControllerInputFixture Fixture;
    if (!TestTrue(TEXT("A real campaign starts for the touch map"),Fixture.Initialize(false,false,false,false,true))) {return false;}
    PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
    ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
    FSlateApplication& App=FSlateApplication::Get();
    auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
    APaxGalaxyMapActor* Map=nullptr;APaxGalaxyCameraRig* Rig=nullptr;
    for(TActorIterator<APaxGalaxyMapActor> It(Fixture.World);It;++It){Map=*It;break;}
    for(TActorIterator<APaxGalaxyCameraRig> It(Fixture.World);It;++It){Rig=*It;break;}
    APaxCampaignVisualsActor* Visuals=nullptr;
    for(TActorIterator<APaxCampaignVisualsActor> It(Fixture.World);It;++It){Visuals=*It;break;}
    if(!TestNotNull(TEXT("The real touch map exists"),Map)||!TestNotNull(TEXT("The real orbit camera exists"),Rig)
        ||!TestNotNull(TEXT("The real campaign visuals exist"),Visuals)||!TestNotNull(TEXT("The real shell exists"),Shell)) {return false;}
    auto* Orbit=Rig->GetOrbitComponent();
    if(!TestNotNull(TEXT("The orbit component exists"),Orbit)) {return false;}
    Shell->ShowScreen(Shell->GetScreen());
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    PC->RefreshCampaignPresentation();
    Fixture.Viewport->EnableTouchInputGeometry();
    Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
    const FVector2D DesktopOrigin=Fixture.TouchDesktopOrigin;
    Fixture.PaintAt(DesktopOrigin);

    // Touch events accumulate in UPlayerInput exactly like OS input and are
    // dispatched by the next real input tick, not by the Slate callback itself.
    const auto FlushInput=[&]()
    {
        TArray<UInputComponent*> Stack;Stack.Add(PC->GetInputComponent());
        PC->PlayerInput->ProcessInputStack(Stack,1.f/60.f,false);
    };
    auto* EmpireNav=FindShellButton(Shell,TEXT("Route"),static_cast<int32>(EPaxAppScreen::Empire));
    auto* GalaxyNav=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("GalaxyMapNav")));
    if(!TestNotNull(TEXT("The touch shell exposes the empire route"),EmpireNav)
        ||!TestNotNull(TEXT("The touch shell exposes the galaxy route"),GalaxyNav)) {return false;}
    if(!TestTrue(TEXT("The empire route is a real painted touch target"),
        SlateTap(Fixture,CachedWidgetCentre(EmpireNav)))) {return false;}
    FlushInput();
    TestEqual(TEXT("A real touch tap opens the empire panel"),Shell->GetScreen(),EPaxAppScreen::Empire);
    const TSharedPtr<SWidget> FocusAfterEmpire=App.GetKeyboardFocusedWidget();
    TestTrue(TEXT("The touched rail row keeps the shared focus after the screen change"),
        FocusAfterEmpire==EmpireNav->TakeWidget());
    // The same focus then feeds the ordinary D-pad navigation, so touch does not
    // create a dead end that needs a second input path.
    SlateGamepadPress(App,EKeys::Gamepad_DPad_Down);
    const TSharedPtr<SWidget> FocusAfterPad=App.GetKeyboardFocusedWidget();
    TestTrue(TEXT("Real D-pad navigation continues from the touched rail row"),
        FocusAfterPad.IsValid()&&FocusAfterPad!=Shell->TakeWidget()&&FocusAfterPad!=EmpireNav->TakeWidget());
    GalaxyNav=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("GalaxyMapNav")));
    if(!TestTrue(TEXT("The galaxy row is still a real target"),GalaxyNav&&SlateTap(Fixture,CachedWidgetCentre(GalaxyNav)))) {return false;}
    FlushInput();
    TestEqual(TEXT("A real touch tap returns to the map"),Shell->GetScreen(),EPaxAppScreen::Galaxy);
    const TSharedPtr<SWidget> FocusAfterGalaxy=App.GetKeyboardFocusedWidget();
    TestTrue(TEXT("The galaxy row does not keep HUD focus over the map"),
        FocusAfterGalaxy!=GalaxyNav->TakeWidget());
    TestTrue(TEXT("The map screen still accepts campaign order input"),Shell->AllowsMapInput());

    Fixture.PaintAt(DesktopOrigin);
    const FVector2D Centre=DesktopOrigin+FVector2D(960.,540.);
    if (!TestFalse(TEXT("The map gesture starts on free world space"),Shell->IsPointerOverControls(Centre))) {return false;}
    const FWidgetPath TouchPath=App.LocateWindowUnderMouse(Centre,App.GetInteractiveTopLevelWindows(),false,
        App.GetCursorUser()->GetUserIndex());
    if (!TestTrue(TEXT("The map gesture hits the fixture's virtual Slate window"),
        TouchPath.IsValid() && &TouchPath.GetDeepestWindow().Get() == Fixture.Window.Get())) {return false;}
    const float YawBefore=Orbit->GetYaw();
    const float PitchBefore=Orbit->GetPitch();
    const int32 TouchEventsBefore=Fixture.Viewport->GetTouchEventCount();
    if (!TestTrue(TEXT("A real one-finger drag reaches the scene viewport"),
        SlateTouchStart(Fixture,1,Centre)&&SlateTouchMove(Fixture,1,Centre+FVector2D(120.,50.))
        &&SlateTouchEnd(Fixture,1,Centre+FVector2D(120.,50.)))) {return false;}
    FlushInput();
    TestTrue(TEXT("All three Slate touches crossed SViewport into the real controller"),
        Fixture.Viewport->GetTouchEventCount()-TouchEventsBefore>=3);
    TestTrue(TEXT("The real touch drag orbits the map camera"),
        !FMath::IsNearlyEqual(Orbit->GetYaw(),YawBefore,0.5f)||!FMath::IsNearlyEqual(Orbit->GetPitch(),PitchBefore,0.5f));

    const FVector2D Left=Centre-FVector2D(80.,0.),Right=Centre+FVector2D(80.,0.);
    const float DistanceBefore=Orbit->GetDistance();
    if (!TestTrue(TEXT("A real two-finger pinch reaches the scene viewport"),
        SlateTouchStart(Fixture,2,Left)&&SlateTouchStart(Fixture,3,Right)
        &&SlateTouchMove(Fixture,3,Right+FVector2D(30.,0.))&&SlateTouchMove(Fixture,3,Right+FVector2D(90.,0.))
        &&SlateTouchEnd(Fixture,2,Left)&&SlateTouchEnd(Fixture,3,Right+FVector2D(90.,0.)))) {return false;}
    FlushInput();
    TestTrue(TEXT("The real two-finger pinch zooms the map"),Orbit->GetDistance()<DistanceBefore);

    // Select a star through the same Slate touch hit test, then select the real
    // own hull. Both are ordinary map taps, not direct widget/controller calls.
    const auto& Domain=*Session->GetCampaign();
    const int32 Player=Session->GetPlayerEmpireId();
    int32 Home=0;int32 ShipId=0;
    for(const auto& Ship:Domain.GetState().Ships)
    {if(Ship.OwnerEmpireId==Player&&Ship.Hull>0){ShipId=Ship.Id;Home=Ship.SystemId;break;}}
    if(!TestTrue(TEXT("A living own ship is available"),ShipId>0&&Home>0)) {return false;}
    int32 Star=0;
    for(const auto& System:Domain.GetState().Systems){if(System.Id!=Home){Star=System.Id;break;}}
    if(!TestTrue(TEXT("A second star is available"),Star>0)) {return false;}
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(Star);
    Fixture.PaintAt(DesktopOrigin);
    if(!TestTrue(TEXT("A real tap on a star reaches the map"),SlateTap(Fixture,Centre))) {return false;}
    FlushInput();
    TestEqual(TEXT("The star tap changes the selected sector"),Shell->GetSelectedSystemId(),Star);

    FVector ShipWorld;
    if(!TestTrue(TEXT("The own hull has a visible world position"),Visuals->GetShipWorldPosition(ShipId,ShipWorld))) {return false;}
    PC->SelectCampaignShips({});
    Fixture.LocalPlayer->RayTarget=ShipWorld;
    Fixture.PaintAt(DesktopOrigin);
    if(!TestTrue(TEXT("A real tap on the own hull reaches the map"),SlateTap(Fixture,Centre))) {return false;}
    FlushInput();
    TestTrue(TEXT("The hull tap switches the map selection"),PC->GetCampaignSelectedShips()==TArray<int32>{ShipId});

    int32 Target=0;
    for(const int32 Candidate:Domain.GetReachableSystemIds(Player,Home))
    {
        if(Candidate==Home) {continue;}
        if(Domain.CanNavigate(Player,ShipId,0,0,0,Candidate).Ok()) {Target=Candidate;break;}
    }
    if(!TestTrue(TEXT("A reachable navigation target exists"),Target>0)) {return false;}
    Fixture.LocalPlayer->RayTarget=Map->FindStarPositionById(Target);
    Fixture.PaintAt(DesktopOrigin);
    const uint64 BeforeOrder=Domain.StateHash();
    if(!TestTrue(TEXT("A real long touch reaches the scene viewport"),
        SlateTouchStart(Fixture,1,Centre))) {return false;}
    FlushInput();
    FPlatformProcess::Sleep(.55f);
    if(!TestTrue(TEXT("A real long touch releases back to the scene viewport"),
        SlateTouchEnd(Fixture,1,Centre))) {return false;}
    FlushInput();
    const auto* Ordered=Domain.FindShip(ShipId);
    TestTrue(TEXT("The real long touch issues exactly one navigation command"),
        Ordered&&Ordered->OrderKind==EPaxCampaignOrderKind::Navigate&&Ordered->DestinationSystemId==Target
        &&Domain.StateHash()!=BeforeOrder);
    Session->SetUserPaused(false);
    for(int32 Step=0;Step<1200&&Domain.FindShip(ShipId)&&Domain.FindShip(ShipId)->TransitTicks>0;++Step)
    {Session->AdvanceForTesting(.25);}
    const auto* Arrived=Domain.FindShip(ShipId);
    TestTrue(TEXT("Real simulation ticks carry the touch order to its destination"),
        Arrived&&Arrived->SystemId==Target&&Arrived->TransitTicks==0);
    return true;
}

// The harbor actions are exercised twice against fresh campaigns: once with
// real Slate mouse clicks and once with real gamepad focus navigation plus A.
// Neither path calls OnClicked or the shell handler directly.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFreePortPointerInputPin,"Pax.Campaign.UI.FreePortPointerInput",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFreePortPointerInputPin::RunTest(const FString&)
{
    const auto RunCase=[this](bool bGamepad)->bool
    {
        FControllerInputFixture Fixture;
        if(!TestTrue(bGamepad?TEXT("A real campaign starts for the gamepad harbor check")
            :TEXT("A real campaign starts for the mouse harbor check"),Fixture.Initialize(false,true,true,true)))
        {return false;}
        auto* PC=Fixture.Controller;auto* Session=Fixture.Session;auto* Shell=PC->GetAppShell();
        const FPaxCampaign* Domain=Session->GetCampaign();
        if(!TestNotNull(TEXT("The harbor campaign domain exists"),Domain)||!TestNotNull(TEXT("The harbor shell exists"),Shell)) {return false;}
        Session->SetUserPaused(false);
        Session->AdvanceForTesting(85.0);
        if(!TestTrue(TEXT("Real ticks open the harbor offer"),
            Domain->GetFreePort().State==EPaxFreePortState::Offered)) {return false;}
        PaxUiMotion::SetSurfaceMotionOverrideForTesting(0);
        ON_SCOPE_EXIT { PaxUiMotion::SetSurfaceMotionOverrideForTesting(-1); };
        Shell->ShowScreen(Shell->GetScreen());
        Shell->ShowScreen(EPaxAppScreen::Empire);
        Fixture.Viewport->EnableWidgetProjectionGeometry();
        Fixture.Window->SetContent(Fixture.Viewport->GetTestLayer());
        Fixture.PaintAt(FVector2D::ZeroVector);
        const auto* Player=Domain->FindEmpire(Session->GetPlayerEmpireId());
        if(!TestNotNull(TEXT("The player empire exists"),Player)) {return false;}

        const auto State=[&]() {return Domain->GetFreePort().State;};
        const auto Buttons=[&](UPaxShellActionButton*& Contract,UPaxShellActionButton*& Escort,
            UPaxShellActionButton*& Blockade)->bool
        {
            Contract=FindShellButton(Shell,TEXT("FreePortContract"));
            Escort=FindShellButton(Shell,TEXT("FreePortEscort"));
            Blockade=FindShellButton(Shell,TEXT("FreePortBlockade"));
            return TestNotNull(TEXT("The real harbor contract row exists"),Contract)
                &&TestNotNull(TEXT("The real harbor escort row exists"),Escort)
                &&TestNotNull(TEXT("The real harbor blockade row exists"),Blockade);
        };
        UPaxShellActionButton* Contract=nullptr;UPaxShellActionButton* Escort=nullptr;UPaxShellActionButton* Blockade=nullptr;
        if(!Buttons(Contract,Escort,Blockade)) {return false;}
        RevealInScrollBox(Contract);Fixture.Window->SlatePrepass(1.f);Fixture.PaintAt(FVector2D::ZeroVector);

        if(!bGamepad)
        {
            if(!TestTrue(TEXT("A real mouse click activates the harbor contract"),SlateClickWidget(Fixture,Contract))) {return false;}
            TestTrue(TEXT("The mouse contract changes the real harbor state"),State()==EPaxFreePortState::Contracted);
            if(!Buttons(Contract,Escort,Blockade)) {return false;}
            RevealInScrollBox(Escort);Fixture.Window->SlatePrepass(1.f);Fixture.PaintAt(FVector2D::ZeroVector);
            if(!TestTrue(TEXT("A real mouse click activates the harbor escort"),SlateClickWidget(Fixture,Escort))) {return false;}
            TestTrue(TEXT("The mouse escort assigns a real warship"),Domain->GetFreePort().EscortShipId>0);
            if(!Buttons(Contract,Escort,Blockade)) {return false;}
            RevealInScrollBox(Blockade);Fixture.Window->SlatePrepass(1.f);Fixture.PaintAt(FVector2D::ZeroVector);
            if(!TestTrue(TEXT("A real mouse click activates the harbor blockade"),SlateClickWidget(Fixture,Blockade))) {return false;}
            TestTrue(TEXT("The mouse blockade changes the real corridor state"),State()==EPaxFreePortState::Blockaded);
            TestTrue(TEXT("The clicked blockade row keeps the shared focus"),
                FSlateApplication::Get().GetKeyboardFocusedWidget()==Blockade->TakeWidget());
            return true;
        }

        FSlateApplication& App=FSlateApplication::Get();
        if(!TestTrue(TEXT("The contract row takes explicit real focus"),
            App.SetKeyboardFocus(Contract->TakeWidget(),EFocusCause::SetDirectly))) {return false;}
        SlateGamepadPress(App,EKeys::Gamepad_FaceButton_Bottom);
        TestTrue(TEXT("Gamepad A changes the real harbor state"),State()==EPaxFreePortState::Contracted);
        if(!Buttons(Contract,Escort,Blockade)) {return false;}
        Fixture.Window->SlatePrepass(1.f);Fixture.PaintAt(FVector2D::ZeroVector);
        SlateGamepadPress(App,EKeys::Gamepad_DPad_Down);
        TestTrue(TEXT("Real D-pad navigation reaches the escort row after the contract"),
            App.GetKeyboardFocusedWidget()==Escort->TakeWidget());
        SlateGamepadPress(App,EKeys::Gamepad_FaceButton_Bottom);
        TestTrue(TEXT("Gamepad A assigns the real harbor escort"),Domain->GetFreePort().EscortShipId>0);
        if(!Buttons(Contract,Escort,Blockade)) {return false;}
        Fixture.Window->SlatePrepass(1.f);Fixture.PaintAt(FVector2D::ZeroVector);
        SlateGamepadPress(App,EKeys::Gamepad_DPad_Down);
        TestTrue(TEXT("Real D-pad navigation reaches the blockade row after the escort"),
            App.GetKeyboardFocusedWidget()==Blockade->TakeWidget());
        SlateGamepadPress(App,EKeys::Gamepad_FaceButton_Bottom);
        TestTrue(TEXT("Gamepad A changes the real corridor state"),State()==EPaxFreePortState::Blockaded);
        return true;
    };
    return RunCase(false)&&RunCase(true);
}
