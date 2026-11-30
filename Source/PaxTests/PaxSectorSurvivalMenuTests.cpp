#include "Misc/AutomationTest.h"
#include "PaxControllerInputTestAdapters.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalMenuWidget.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "PaxUiMotion.h"
#include "PaxUiTestSettings.h"
#include "FPaxSectorSurvival.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ComboBoxString.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Input/Events.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
// The existing test viewport replaces only OS/rendering boundaries. Controllers,
// local player ownership, subsystems, widget construction and OnClicked are real.
struct FSurvivalUiFixture
{
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport;
    TStrongObjectPtr<UPaxControllerTestLocalPlayer> LocalPlayer;
    UWorld* World=nullptr;
    APlayerController* Controller=nullptr;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    UPaxCampaignSubsystem* Campaign=nullptr;
    UPaxPlayerProfileSubsystem* Profile=nullptr;
    TSharedPtr<SVirtualWindow> Window;
    TSharedPtr<SWidget> PreviousFocus;
    UGameViewportClient* PreviousViewport=nullptr;
    UWorld* PreviousWorld=nullptr;
    bool bGlobalsCaptured=false;
    FString ProfileFile;
    FNetDelegates::FReceivedNetworkEncryptionToken PreviousToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    FNetDelegates::FReceivedNetworkEncryptionAck PreviousAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    FNetDelegates::FReceivedNetworkEncryptionFailure PreviousFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;

    bool Initialize(bool bArena)
    {
        if(!GEngine||!FSlateApplication::IsInitialized())return false;
        PreviousViewport=GEngine->GameViewport;PreviousWorld=GWorld;
        PreviousFocus=FSlateApplication::Get().GetKeyboardFocusedWidget();bGlobalsCaptured=true;
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxArenaMenuUi")));
        World=Instance->GetWorld();if(!World)return false;
        Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>();Campaign=Instance->GetSubsystem<UPaxCampaignSubsystem>();
        if(!Profile||!Campaign)return false;
        // Redirect before any test selection, campaign research or run outcome
        // can save. Never overwrite or delete the player's actual profile.
        ProfileFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation/SurvivalMenu")/
            (FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".profile")));
        Profile->SetProfilePathForTesting(ProfileFile);
        auto* Baseline=NewObject<UPaxPlayerProfileSubsystem>(Instance.Get());
        if(!Profile->DecodeProfile(Baseline->EncodeProfile()))return false;
        FURL URL;
        if(bArena){URL.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));World->SetGameMode(URL);}
        World->InitializeActorsForPlay(URL);
        Viewport.Reset(NewObject<UPaxControllerTestViewportClient>(GEngine));Viewport->Configure(World,Instance.Get());
        Instance->GetWorldContext()->GameViewport=Viewport.Get();GEngine->GameViewport=Viewport.Get();
        Window=SNew(SVirtualWindow).Size(FVector2D(1920,1080));Window->SetContent(Viewport->GetTestLayer());
        FSlateApplication::Get().RegisterVirtualWindow(Window.ToSharedRef());
        LocalPlayer.Reset(NewObject<UPaxControllerTestLocalPlayer>(GEngine));LocalPlayer->ViewportClient=Viewport.Get();
        if(bArena)
        {
            Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());if(!Mode)return false;
            auto* PC=World->SpawnActor<APaxSectorSurvivalPlayerController>();Controller=PC;
            PC->SetPlayer(LocalPlayer.Get());Mode->PostLogin(PC);PC->DispatchBeginPlay();
        }
        else
        {
            auto* PC=World->SpawnActor<APaxGalaxyPlayerController>();Controller=PC;
            PC->SetPlayer(LocalPlayer.Get());PC->DispatchBeginPlay();
        }
        return Controller&&Controller->IsLocalController()&&Controller->GetLocalPlayer()==LocalPlayer.Get();
    }
    void AdvanceShellFrame(UPaxAppShellWidget& Shell,float DeltaSeconds)
    {
        // SlatePrepass only measures layout. Drive the real closing tween and
        // then its next-frame publication, without advancing the campaign world.
        const FGeometry Geometry=FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform());
        Shell.NativeTick(Geometry,DeltaSeconds);
        FPaxScreenSwitchTestAccess::BeginFrame(Shell);
        Window->SlatePrepass(1.f);
    }
    ~FSurvivalUiFixture()
    {
        if(Controller&&IsValid(Controller))Controller->Destroy();
        if(Viewport)Viewport->ClearTestLayer();
        if(Window&&FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef());
        Window.Reset();
        if(LocalPlayer){LocalPlayer->PlayerController=nullptr;LocalPlayer->ViewportClient=nullptr;}
        if(Instance)Instance->Shutdown();
        if(World&&GEngine){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
        if(Viewport)Viewport->Configure(nullptr,nullptr);
        if(GEngine&&bGlobalsCaptured)GEngine->GameViewport=PreviousViewport;
        if(bGlobalsCaptured)GWorld=PreviousWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PreviousToken;
        FNetDelegates::OnReceivedNetworkEncryptionAck=PreviousAck;
        FNetDelegates::OnReceivedNetworkEncryptionFailure=PreviousFailure;
        if(bGlobalsCaptured&&FSlateApplication::IsInitialized())
        {FSlateApplication::Get().ClearKeyboardFocus();if(PreviousFocus)FSlateApplication::Get().SetKeyboardFocus(PreviousFocus);}
        if(!ProfileFile.IsEmpty())IFileManager::Get().Delete(*ProfileFile,false,true);
    }
};
void Walk(UWidget* Widget,TArray<UWidget*>& Out)
{
    if(!Widget||Out.Contains(Widget))return;Out.Add(Widget);
    if(auto* User=Cast<UUserWidget>(Widget))if(User->WidgetTree)Walk(User->WidgetTree->RootWidget,Out);
    if(auto* Panel=Cast<UPanelWidget>(Widget))for(int32 Index=0;Index<Panel->GetChildrenCount();++Index)Walk(Panel->GetChildAt(Index),Out);
}
UPaxShellActionButton* Action(UUserWidget* Widget,FName Name,int32 Id=INDEX_NONE)
{
    TArray<UWidget*> All;Walk(Widget,All);
    for(auto* Entry:All)if(auto* Button=Cast<UPaxShellActionButton>(Entry))
        if(Button->Action==Name&&(Id==INDEX_NONE||Button->Id==Id))return Button;
    return nullptr;
}
FString Caption(UPaxShellActionButton* Button)
{const auto* Text=Button?Cast<UTextBlock>(Button->GetContent()):nullptr;return Text?Text->GetText().ToString():FString();}
TArray<UPaxShellActionButton*> Buttons(UUserWidget* Widget)
{
    TArray<UWidget*> All;Walk(Widget,All);TArray<UPaxShellActionButton*> Result;
    for(auto* Entry:All)if(auto* Button=Cast<UPaxShellActionButton>(Entry))Result.Add(Button);
    return Result;
}
UPaxSectorSurvivalWidget* OwnedHud(APlayerController* Controller)
{
    for(TObjectIterator<UPaxSectorSurvivalWidget> It;It;++It)
        if(It->GetOwningPlayer()==Controller&&It->IsInViewport())return *It;
    return nullptr;
}
FVector2D Pilot(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player)
{
    // Pick an open heading for the solo opening instead of running toward a fixed corner.
    static const FVector2D Headings[]={
        {1,0},{.924,.383},{.707,.707},{.383,.924},{0,1},{-.383,.924},{-.707,.707},{-.924,.383},
        {-1,0},{-.924,-.383},{-.707,-.707},{-.383,-.924},{0,-1},{.383,-.924},{.707,-.707},{.924,-.383},{0,0}};
    const FVector2D Position(Player.Position.X,Player.Position.Y);
    constexpr double HorizontalLimit=FPaxSectorSurvival::ArenaHalfWidth-140.;
    constexpr double VerticalLimit=FPaxSectorSurvival::ArenaHalfHeight-140.;
    FVector2D BestHeading=FVector2D::ZeroVector;
    double BestScore=-1.e30;
    for(const FVector2D& Heading:Headings)
    {
        FVector2D Next=Position+Heading*850.;
        Next.X=FMath::Clamp(Next.X,-HorizontalLimit,HorizontalLimit);
        Next.Y=FMath::Clamp(Next.Y,-VerticalLimit,VerticalLimit);
        double Score=(Heading.IsNearlyZero()?0.:280.)-
            FVector2D::DistSquared(Next,FVector2D(-1000.,0.))/100000.;
        for(const auto& Enemy:State.Enemies)
        {
            const double Distance=FVector2D::DistSquared(Next,FVector2D(Enemy.Position.X,Enemy.Position.Y));
            if(Distance<3000.*3000.)
                Score-=420000000./FMath::Max(9000.,Distance)+(Distance<710.*710.?140000.:0.);
        }
        double Current=3800.*3800.,Toward=Current;
        for(const auto& Pickup:State.Loot)
        {
            const FVector2D Location(Pickup.Position.X,Pickup.Position.Y);
            Current=FMath::Min(Current,FVector2D::DistSquared(Position,Location));
            Toward=FMath::Min(Toward,FVector2D::DistSquared(Next,Location));
        }
        Score+=(Current-Toward)/380.;
        if(Score>BestScore){BestScore=Score;BestHeading=Heading;}
    }
    return BestHeading;
}
}

// Break caught: a visible but unwired title button, missing owning local player,
// unreachable modal, incorrect race/role population, or Back resetting a campaign.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalTitleEntryUiTest,"Pax.Survival.UI.TitleEntryAndBackPreserveCampaign",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalTitleEntryUiTest::RunTest(const FString&)
{
    FSurvivalUiFixture F;if(!TestTrue(TEXT("Real Galaxy PC and local-player shell fixture"),F.Initialize(false)))return false;
    if(!TestTrue(TEXT("An isolated profile can select the crystalline starter"),F.Profile->SetSelectedArchetype(21)))return false;
    auto* PC=Cast<APaxGalaxyPlayerController>(F.Controller);auto* Shell=PC?PC->GetAppShell():nullptr;
    if(!TestNotNull(TEXT("The real controller created its own campaign shell"),Shell))return false;
    FPaxCampaignSetup Setup;Setup.SystemCount=8;Setup.bExpandedCatalog=false;
    if(!TestTrue(TEXT("A real existing campaign is available for the return regression"),F.Campaign->NewCampaign(Setup)))return false;
    F.Campaign->SetAuthorityPause(true);Shell->SkipStudioIntro();Shell->ShowScreen(EPaxAppScreen::Title);
    Shell->TakeWidget();F.Window->SlatePrepass(1.f);
    F.AdvanceShellFrame(*Shell,PaxUiMotion::DurationSeconds(EPaxMotion::TabClose));
    auto* Entry=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("TitleSurvival")));
    auto* Modal=Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("ShellConfirmation")));
    auto* ModalLayer=Shell->WidgetTree->FindWidget(TEXT("ShellConfirmationLayer"));
    if(!TestNotNull(TEXT("Actual titled Sector Survival button"),Entry)||!TestNotNull(TEXT("Actual shell modal host"),Modal)
        ||!TestNotNull(TEXT("Setup shares the dialog's full-screen blocker"),ModalLayer))return false;
    TestTrue(TEXT("The title action is enabled and visible"),Entry->GetIsEnabled()&&Entry->GetVisibility()==ESlateVisibility::Visible);
    const auto* Campaign=F.Campaign->GetCampaign();const uint64 Hash=Campaign->StateHash();
    const TArray<uint8> ProfileBefore=F.Profile->EncodeProfile();
    Entry->OnClicked.Broadcast();F.Window->SlatePrepass(1.f);
    TArray<UWidget*> All;Walk(Shell,All);UPaxSectorSurvivalMenuWidget* Menu=nullptr;
    for(auto* Widget:All)if(auto* Found=Cast<UPaxSectorSurvivalMenuWidget>(Widget)){Menu=Found;break;}
    if(!TestNotNull(TEXT("Actual OnClicked opens the owned Survival setup widget in the shell"),Menu))return false;
    TestTrue(TEXT("Setup and its parent layer are visible for the same local player"),
        ModalLayer->IsVisible()&&Modal->IsVisible()&&Menu->GetOwningPlayer()==PC);
    Menu->TakeWidget();All.Reset();Walk(Menu,All);UComboBoxString* Race=nullptr;UComboBoxString* Role=nullptr;
    for(auto* Widget:All)if(auto* Choice=Cast<UComboBoxString>(Widget))
    {if(Choice->FindOptionIndex(TEXT("Terraner"))!=INDEX_NONE)Race=Choice;else if(Choice->GetOptionCount()==10)Role=Choice;}
    if(!TestNotNull(TEXT("Actual race choice"),Race)||!TestNotNull(TEXT("Actual role choice"),Role))return false;
    TestEqual(TEXT("All three races are exposed"),Race->GetOptionCount(),3);
    TestEqual(TEXT("The isolated profile's selected starter opens in its own race"),Race->GetSelectedIndex(),2);
    TestEqual(TEXT("The starter role is selected"),Role->GetSelectedIndex(),0);
    const auto* Guest=Cast<UComboBoxString>(Menu->WidgetTree->FindWidget(TEXT("SurvivalGuestArchetype")));
    TestTrue(TEXT("Two-seat setup keeps all thirty guest options in its retained selector"),Guest&&Guest->GetOptionCount()==30);
    TestTrue(TEXT("All pilot selectors have a themed label for selected text and popup rows"),
        Guest&&Guest->OnGenerateWidgetEvent.IsBound()&&Race->OnGenerateWidgetEvent.IsBound()&&Role->OnGenerateWidgetEvent.IsBound());
    const auto* Hull=Cast<UTextBlock>(Menu->WidgetTree->FindWidget(TEXT("SurvivalSetupHull")));
    const auto* Shield=Cast<UTextBlock>(Menu->WidgetTree->FindWidget(TEXT("SurvivalSetupShield")));
    if(!TestNotNull(TEXT("Retained setup hull value"),Hull)||!TestNotNull(TEXT("Retained setup shield value"),Shield))return false;
    TestTrue(TEXT("Hull and shield use their own shared instrument colors"),
        Hull->GetColorAndOpacity().GetSpecifiedColor()==FPaxUiTheme::MetricColor(EPaxUiMetric::Health)&&
        Shield->GetColorAndOpacity().GetSpecifiedColor()==FPaxUiTheme::MetricColor(EPaxUiMetric::Shield));
    for(int32 Index=0;Index<3;++Index)
    {
        Race->SetSelectedIndex(Index);
        TestEqual(TEXT("Each actual race selection populates ten roles"),Role->GetOptionCount(),10);
        TestEqual(TEXT("Each race defaults to its playable starter"),Role->GetSelectedIndex(),0);
        const auto* Starter=FPaxSurvivalCatalog::Archetype(Index*10+1);
        TestTrue(TEXT("Color readouts change to the selected starter's actual hull and shield"),Starter&&
            Hull->GetText().ToString()==FString::Printf(TEXT("Hülle %d"),Starter->Health)&&
            Shield->GetText().ToString()==FString::Printf(TEXT("Schild %d"),Starter->Shield));
        auto* Solo=Action(Menu,TEXT("Solo"));auto* Host=Action(Menu,TEXT("Host"));
        if(!TestNotNull(TEXT("Real Solo action"),Solo)||!TestNotNull(TEXT("Real LAN-host action"),Host))return false;
        TestTrue(TEXT("All three baseline race starters can be launched"),Solo->GetIsEnabled()&&Host->GetIsEnabled());
        int32 LockedRole=9;
        const auto Unlocked=F.Profile->GetUnlockedArchetypes();
        while(LockedRole>0&&Unlocked.Contains(Index*10+LockedRole+1))--LockedRole;
        if(!TestTrue(TEXT("The isolated profile still has a locked role to exercise"),LockedRole>0))return false;
        Role->SetSelectedIndex(LockedRole);
        TestFalse(TEXT("A locked nonstarter cannot launch Solo"),Solo->GetIsEnabled());
        TestFalse(TEXT("A locked nonstarter cannot launch a LAN lobby"),Host->GetIsEnabled());
        Role->SetSelectedIndex(0);
    }
    auto* Back=Action(Menu,TEXT("Back"));if(!TestNotNull(TEXT("Actual modal Back button"),Back))return false;
    bool bBackScrolls=false;
    for(UWidget* Parent=Back->GetParent();Parent;Parent=Parent->GetParent())bBackScrolls|=Parent->IsA<UScrollBox>();
    TestFalse(TEXT("Setup Back is reachable without scrolling through the pilots and LAN rooms"),bBackScrolls);
    Back->OnClicked.Broadcast();
    F.AdvanceShellFrame(*Shell,PaxUiMotion::DurationSeconds(EPaxMotion::ModalClose));
    TestTrue(TEXT("Back closes the modal and its blocker and leaves the title route active"),
        !ModalLayer->IsVisible()&&!Modal->IsVisible()&&Shell->GetScreen()==EPaxAppScreen::Title);
    TestTrue(TEXT("Cancelling setup preserves the same active campaign object"),F.Campaign->HasActiveGame()&&F.Campaign->GetCampaign()==Campaign);
    TestEqual(TEXT("Opening, browsing and cancelling cannot reset or advance the campaign"),F.Campaign->GetCampaign()->StateHash(),Hash);
    TestTrue(TEXT("Uncommitted setup browsing cannot write a different profile selection"),F.Profile->EncodeProfile()==ProfileBefore);
    return true;
}

// Regression: the in-run Menu action used to travel immediately to the title.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalPauseMenuUiTest,"Pax.Survival.UI.MenuPreservesRunAndRequiresExitConfirmation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalPauseMenuUiTest::RunTest(const FString&)
{
    FSurvivalUiFixture F;if(!TestTrue(TEXT("Real isolated arena and local HUD"),F.Initialize(true)))return false;
    auto* PC=Cast<APaxSectorSurvivalPlayerController>(F.Controller);auto* Hud=OwnedHud(PC);
    if(!TestNotNull(TEXT("Owned arena HUD"),Hud))return false;
    PC->PlayerTick(1.f/30.f);F.Mode->Tick(1.f/30.f);Hud->RefreshView();
    auto* Menu=Action(Hud,TEXT("Menu"));
    if(!TestNotNull(TEXT("Menu has its own non-travel action"),Menu))return false;
    auto* MenuFrame=Cast<UBorder>(Hud->WidgetTree->FindWidget(TEXT("SurvivalPauseMenu")));
    auto* MenuSize=Cast<USizeBox>(Hud->WidgetTree->FindWidget(TEXT("SurvivalPauseSize")));
    auto* Timer=Cast<UTextBlock>(Hud->WidgetTree->FindWidget(TEXT("SurvivalWaveClock")));
    auto* MenuTitle=Cast<UTextBlock>(Hud->WidgetTree->FindWidget(TEXT("SurvivalPauseTitle")));
    auto* Continue=Action(Hud,TEXT("MenuContinue"));auto* Quit=Action(Hud,TEXT("MenuLeave"));
    auto* Confirm=Action(Hud,TEXT("MenuLeaveConfirm"));auto* Cancel=Action(Hud,TEXT("MenuCancelLeave"));
    if(!TestNotNull(TEXT("Retained menu panel"),MenuFrame)||!TestNotNull(TEXT("Responsive pause width"),MenuSize)||
       !TestNotNull(TEXT("Retained wave clock"),Timer)||!TestNotNull(TEXT("Retained pause title"),MenuTitle)||!TestNotNull(TEXT("Continue action"),Continue)||
       !TestNotNull(TEXT("Separate quit request"),Quit)||!TestNotNull(TEXT("Explicit exit confirmation"),Confirm)||
       !TestNotNull(TEXT("Cancel exit action"),Cancel))return false;
    const FString PreviousTravel=F.Instance->GetWorldContext()->TravelURL;
    const auto* State=PC->GetSurvivalState();const uint64 Before=State->ServerTick;
    PC->SetMoveInput(FVector2D(1,0));Menu->OnClicked.Broadcast();Hud->RefreshView();
    F.Window->SlatePrepass(1.f);
    const float PauseWidth=MenuSize->GetWidthOverride();
    const FString PauseTitle=MenuTitle->GetText().ToString();
    TestTrue(TEXT("The clock is a single readout in the paused HUD"),!Timer->GetAutoWrapText()&&!Timer->GetText().ToString().Contains(TEXT("\n")));
    TestTrue(TEXT("Menu opens in the existing arena"),MenuFrame->GetVisibility()==ESlateVisibility::Visible);
    TestTrue(TEXT("Solo arena pauses"),State->bSoloPaused);
    TestFalse(TEXT("Menu stops local steering"),PC->CanSendSurvivalInput());
    TestTrue(TEXT("Menu clears held movement"),PC->GetMoveInput().IsNearlyZero());
    TestEqual(TEXT("Opening Menu cannot request map travel"),F.Instance->GetWorldContext()->TravelURL,PreviousTravel);
    F.Mode->Tick(1.f);TestEqual(TEXT("Time stays fixed while menu is open"),State->ServerTick,Before);
    TestTrue(TEXT("Exit confirmation is initially hidden"),Confirm->GetVisibility()==ESlateVisibility::Collapsed);
    Quit->OnClicked.Broadcast();Hud->RefreshView();
    F.Window->SlatePrepass(1.f);
    TestTrue(TEXT("Exit confirmation preserves the responsive pause width"),PauseWidth>0.f&&MenuSize->GetWidthOverride()==PauseWidth);
    TestTrue(TEXT("Leaving first exposes a confirmation"),Confirm->GetVisibility()==ESlateVisibility::Visible);
    TestEqual(TEXT("Requesting exit still cannot travel"),F.Instance->GetWorldContext()->TravelURL,PreviousTravel);
    Cancel->OnClicked.Broadcast();Hud->RefreshView();
    F.Window->SlatePrepass(1.f);
    TestEqual(TEXT("Cancel retains the same menu width"),MenuSize->GetWidthOverride(),PauseWidth);
    TestTrue(TEXT("Cancel restores the same bounded single-line pause title"),
        Hud->WidgetTree->FindWidget(TEXT("SurvivalPauseTitle"))==MenuTitle&&MenuTitle->GetText().ToString()==PauseTitle
        &&!MenuTitle->GetAutoWrapText()&&MenuTitle->GetClipping()==EWidgetClipping::ClipToBounds);
    TestTrue(TEXT("Cancelling leaves the same paused menu"),State->bSoloPaused&&MenuFrame->GetVisibility()==ESlateVisibility::Visible);
    TestTrue(TEXT("Cancelling hides the exit confirmation"),Confirm->GetVisibility()==ESlateVisibility::Collapsed);
    const auto Retained=Buttons(Hud);for(int32 Pass=0;Pass<20;++Pass)Hud->RefreshView();
    const auto After=Buttons(Hud);TestEqual(TEXT("Menu updates retain controls"),After.Num(),Retained.Num());
    for(auto* Control:Retained)TestTrue(TEXT("Menu retains every button identity"),After.Contains(Control));
    Continue->OnClicked.Broadcast();Hud->RefreshView();
    TestTrue(TEXT("Continue closes the menu"),MenuFrame->GetVisibility()==ESlateVisibility::Collapsed);
    TestFalse(TEXT("Continue resumes its paused solo run"),State->bSoloPaused);
    TestTrue(TEXT("Individual movement becomes available again"),PC->CanSendSurvivalInput());
    TestEqual(TEXT("Continue preserves current wave tick"),State->ServerTick,Before);
    TestEqual(TEXT("Continue never travels to title"),F.Instance->GetWorldContext()->TravelURL,PreviousTravel);
    // Deliberately no delay: pause/resume must not inherit the shop rate limit.
    for(int32 Pass=0;Pass<3;++Pass)
    {
        Menu->OnClicked.Broadcast();TestTrue(TEXT("Rapid reopening pauses immediately"),State->bSoloPaused);
        Continue->OnClicked.Broadcast();TestFalse(TEXT("Rapid Continue resumes immediately"),State->bSoloPaused);
    }
    Menu->OnClicked.Broadcast();Quit->OnClicked.Broadcast();Confirm->OnClicked.Broadcast();
    TestTrue(TEXT("Only explicit confirmation queues the title travel"),F.Instance->GetWorldContext()->TravelURL.Contains(TEXT("/Game/Pax/Maps/Galaxy")));
    return true;
}

// Break caught: Build being an unreachable action, no actual acquired items in
// its text, stale price labels, or Refresh reconstructing controls/spending cash.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalBuildUiTest,"Pax.Survival.UI.ShopBuildRetainsControlsAndAuthority",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalBuildUiTest::RunTest(const FString&)
{
    FSurvivalUiFixture F;if(!TestTrue(TEXT("Real Survival controller and local HUD fixture"),F.Initialize(true)))return false;
    auto* PC=Cast<APaxSectorSurvivalPlayerController>(F.Controller);auto* Hud=OwnedHud(PC);
    if(!TestNotNull(TEXT("BeginPlay created the real owned HUD"),Hud))return false;
    PC->PlayerTick(1.f/30.f);
    for(int32 Step=0;Step<600;++Step)
    {
        const auto* View=PC->GetSurvivalState();if(!View||View->Phase!=EPaxSurvivalNetPhase::Wave)break;
        const auto* Own=View->FindPlayer(PC->GetLocalSurvivalPlayerId());if(!Own)return false;
        PC->SetMoveInput(Pilot(*View,*Own));PC->PlayerTick(1.f/30.f);F.Mode->Tick(1.f/30.f);
    }
    PC->SetMoveInput(FVector2D::ZeroVector);Hud->RefreshView();F.Window->SlatePrepass(1.f);
    const auto* State=PC->GetSurvivalState();
    const int32 Id=PC->GetLocalSurvivalPlayerId();const auto* Own=State?State->FindPlayer(Id):nullptr;
    const FString ShopCheck=FString::Printf(TEXT("Real input reached the first shop (phase=%d tick=%llu health=%d/%d position=(%.0f, %.0f) inputAck=%u)"),
        State?int32(State->Phase):-1,static_cast<unsigned long long>(State?State->ServerTick:0),Own?Own->Health:0,Own?Own->MaxHealth:0,
        Own?Own->Position.X:0.,Own?Own->Position.Y:0.,Own?Own->InputSequence:0);
    if(!TestTrue(ShopCheck,State&&State->Phase==EPaxSurvivalNetPhase::Shop&&State->ServerTick==600))return false;
    if(!TestTrue(TEXT("Accepted player input and real combat preceded the shop"),Own&&Own->InputSequence>0&&Own->Kills>0))return false;
    auto* Weapon=Action(Hud,TEXT("Sell"),0);
    auto* WeaponCell=Weapon?Cast<USizeBox>(Weapon->GetParent()):nullptr;
    auto* WeaponLines=Weapon?Cast<UVerticalBox>(Weapon->GetContent()):nullptr;
    if(TestNotNull(TEXT("Separate one-line weapon and rank readouts"),WeaponLines))
    {
        TestEqual(TEXT("The active weapon has exactly two separate rows"),WeaponLines->GetChildrenCount(),2);
        TestTrue(TEXT("The weapon cell clips long text before the next slot"),
            WeaponCell&&WeaponCell->GetClipping()==EWidgetClipping::ClipToBounds);
    }
    FPaxSurvivalNetOffer Chosen;const FPaxSurvivalItemDefinition* Item=nullptr;
    for(const auto& Offer:State->Shop)if(Offer.PlayerId==Id&&Offer.Kind==uint8(EPaxSurvivalOfferKind::Item)&&!Offer.bSold&&Offer.Price<=Own->Currency)
        if(const auto* Definition=FPaxSurvivalCatalog::Item(Offer.DefinitionId))
            if(Definition->Stat!=EPaxSurvivalStat::Pickup){Chosen=Offer;Item=Definition;break;}
    if(!TestNotNull(TEXT("The real shop offers an affordable numeric-effect module"),Item))return false;
    auto* Buy=Action(Hud,TEXT("Buy"),Chosen.Id);auto* Reroll=Action(Hud,TEXT("Reroll"));auto* Build=Action(Hud,TEXT("Build"));
    if(!TestNotNull(TEXT("Actual acquired-module purchase control"),Buy)||!TestNotNull(TEXT("Actual reroll control"),Reroll)||!TestNotNull(TEXT("Actual Build control"),Build))return false;
    TArray<UWidget*> OfferWidgets;Walk(Buy,OfferWidgets);
    const FString Price=FString::Printf(TEXT("%d Schrott"),Chosen.Price);
    TestTrue(TEXT("Offer exposes its own visible price field with the authoritative amount"),
        OfferWidgets.ContainsByPredicate([&Price](UWidget* Widget){
            const auto* Label=Cast<UTextBlock>(Widget);
            return Label&&Label->IsVisible()&&Label->GetText().ToString()==Price;
        }));
    TestTrue(TEXT("Reroll displays its actual quoted cost"),Caption(Reroll).Contains(FString::Printf(TEXT("%d Schrott"),F.Mode->GetSimulation().GetRerollPrice(Id))));
    const int32 CurrencyBefore=Own->Currency;
    if(!TestTrue(TEXT("The actual item purchase button is usable"),Buy->GetIsEnabled()&&Buy->GetVisibility()==ESlateVisibility::Visible))return false;
    Buy->OnClicked.Broadcast();Hud->RefreshView();Own=State->FindPlayer(Id);
    if(!TestTrue(TEXT("The actual OnClicked purchased and equipped the offered item"),Own&&Own->Items.Contains(Chosen.DefinitionId)))return false;
    TestEqual(TEXT("Actual purchase charges only the displayed price"),Own->Currency,CurrencyBefore-Chosen.Price);
    const int32 Cash=Own->Currency;const uint64 Hash=F.Mode->GetSimulation().StateHash();
    const auto Retained=Buttons(Hud);const auto SlateRoot=Hud->TakeWidget();
    Build->OnClicked.Broadcast();F.Window->SlatePrepass(1.f);
    TArray<UWidget*> All;Walk(Hud,All);UTextBlock* OwnedDetails=nullptr;
    const FString ItemName=UTF8_TO_TCHAR(Item->Name.c_str());
    for(auto* Widget:All)if(auto* Text=Cast<UTextBlock>(Widget))
        if(Text->GetVisibility()==ESlateVisibility::Visible&&Text->GetText().ToString().Contains(ItemName+TEXT(" ×1"))){OwnedDetails=Text;break;}
    if(!TestNotNull(TEXT("The actual Build click exposes the actually owned module and count"),OwnedDetails))return false;
    const FString Details=OwnedDetails->GetText().ToString();const int32 NameAt=Details.Find(ItemName+TEXT(" ×1"));
    FString ItemBlock=Details.Mid(NameAt);const int32 End=ItemBlock.Find(TEXT("\n\n"));if(End!=INDEX_NONE)ItemBlock=ItemBlock.Left(End);
    TestTrue(TEXT("The owned module exposes its actual positive numeric effect"),ItemBlock.Contains(FString::Printf(TEXT("%+d"),Item->Value)));
    const auto* WeaponDetails=Cast<UTextBlock>(Hud->WidgetTree->FindWidget(TEXT("SurvivalBuildWeapons")));
    if(!TestNotNull(TEXT("Build has a separate retained weapon section"),WeaponDetails))return false;
    const FString Weapons=WeaponDetails->GetText().ToString();
    TestTrue(TEXT("Build distinguishes base manual reach from automatic targeting"),WeaponDetails->IsVisible()
        &&Weapons.Contains(TEXT("Basis "))&&Weapons.Contains(TEXT("Schaden"))
        &&Weapons.Contains(TEXT("manuelle Reichweite"))&&Weapons.Contains(TEXT("automatische Erfassung bis 22 m")));
    TestEqual(TEXT("Build toggles to its retained offers-return control"),Caption(Build),FString(TEXT("Angebote")));
    TestTrue(TEXT("Build hides purchase rows rather than replacing the controls"),Buy->GetVisibility()==ESlateVisibility::Collapsed);
    for(int32 Pass=0;Pass<30;++Pass){Hud->RefreshView();F.Window->SlatePrepass(1.f);}
    const auto After=Buttons(Hud);TestEqual(TEXT("Repeated refresh retains every existing button"),After.Num(),Retained.Num());
    for(auto* Button:Retained)TestTrue(TEXT("Refresh preserves the identity of each actual control"),After.Contains(Button));
    TestTrue(TEXT("Refresh preserves the same Slate root"),&Hud->TakeWidget().Get()==&SlateRoot.Get());
    Build->OnClicked.Broadcast();Hud->RefreshView();
    TestTrue(TEXT("The same Build control returns to the original offer rows"),Action(Hud,TEXT("Buy"),Chosen.Id)==Buy&&Buy->GetVisibility()==ESlateVisibility::Visible&&Caption(Build)==TEXT("Build ansehen"));
    TestEqual(TEXT("Build browsing and rerendering cannot spend currency"),State->FindPlayer(Id)->Currency,Cash);
    TestEqual(TEXT("Build browsing and rerendering cannot mutate the run"),F.Mode->GetSimulation().StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalTouchPhaseTest,"Pax.Survival.UI.TouchCannotLeakAcrossShopAndRetainedLayout",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalTouchPhaseTest::RunTest(const FString&)
{
    FSurvivalUiFixture F;
    if(!TestTrue(TEXT("Real local Survival viewport"),F.Initialize(true)))return false;
    auto* PC=Cast<APaxSectorSurvivalPlayerController>(F.Controller);
    auto* Hud=OwnedHud(PC);
    if(!TestNotNull(TEXT("Owned HUD"),Hud))return false;
    const auto Layout=FGeometry::MakeRoot(FVector2D(960,540),FSlateLayoutTransform());
    PC->PlayerTick(1.f/30.f);
    Hud->NativeTick(Layout,1.f/60.f);
    auto* PhaseSize=Cast<USizeBox>(Hud->WidgetTree->FindWidget(TEXT("SurvivalPhaseSize")));
    if(!TestNotNull(TEXT("Retained responsive phase surface"),PhaseSize))return false;
    TestTrue(TEXT("960x540 layout leaves an arena margin and bounds phase height"),
        PhaseSize->GetWidthOverride()<960.f&&PhaseSize->GetMaxDesiredHeight()<540.f);
    const auto InitialLayout=PhaseSize->GetWidthOverride();
    Hud->NativeTick(Layout,1.f/60.f);
    TestEqual(TEXT("Equal geometry retains the same phase width"),PhaseSize->GetWidthOverride(),InitialLayout);

    const auto Touch=[](uint32 Pointer,FVector2D At,FVector2D From){
        return FPointerEvent(FInputDeviceId::CreateFromInternalId(0),Pointer,At,From,1.f,true);
    };
    const FVector2D Left(160,260),Right(790,260),LeftMoved(160,180),RightMoved(868,260);
    TestTrue(TEXT("Wave accepts separate movement and aim fingers"),
        Hud->NativeOnTouchStarted(Layout,Touch(1,Left,Left)).IsEventHandled()
        &&Hud->NativeOnTouchStarted(Layout,Touch(2,Right,Right)).IsEventHandled());
    Hud->NativeOnTouchMoved(Layout,Touch(1,LeftMoved,Left));
    Hud->NativeOnTouchMoved(Layout,Touch(2,RightMoved,Right));
    Hud->NativeOnTouchEnded(Layout,Touch(2,RightMoved,RightMoved));
    TestTrue(TEXT("Lifting aim preserves the movement finger"),PC->GetMoveInput().X>0.);
    Hud->NativeOnTouchEnded(Layout,Touch(1,LeftMoved,LeftMoved));

    const auto* View=PC->GetSurvivalState();
    if(!TestNotNull(TEXT("Authoritative arena view"),View))return false;
    for(int32 Tick=0;Tick<599&&View->Phase==EPaxSurvivalNetPhase::Wave;++Tick)
    {
        PC->SetMoveInput(Pilot(*View,*View->FindPlayer(PC->GetLocalSurvivalPlayerId())));
        PC->PlayerTick(1.f/30.f);F.Mode->Tick(1.f/30.f);
    }
    if(!TestTrue(TEXT("Real game reached its final first-wave tick"),View->Phase==EPaxSurvivalNetPhase::Wave&&View->ServerTick==599))return false;
    Hud->NativeOnTouchStarted(Layout,Touch(3,Left,Left));
    Hud->NativeOnTouchMoved(Layout,Touch(3,LeftMoved,Left));
    TestTrue(TEXT("Movement was held at the wave boundary"),!PC->GetMoveInput().IsNearlyZero());
    F.Mode->Tick(1.f/30.f);
    TestTrue(TEXT("Shop snapshot promptly clears held movement before the HUD tick"),
        View->Phase==EPaxSurvivalNetPhase::Shop&&PC->GetMoveInput().IsNearlyZero());
    TestFalse(TEXT("Touching blank arena during Shop cannot start a new stick"),
        Hud->NativeOnTouchStarted(Layout,Touch(4,Left,Left)).IsEventHandled());
    TestFalse(TEXT("A cancelled wave finger is no longer tracked"),
        Hud->NativeOnTouchMoved(Layout,Touch(3,LeftMoved,Left)).IsEventHandled());
    Hud->NativeTick(Layout,1.f/60.f);
    auto* Ready=Action(Hud,TEXT("Ready"));
    if(!TestNotNull(TEXT("Retained Ready button in the actual shop"),Ready))return false;
    Ready->OnClicked.Broadcast();
    TestTrue(TEXT("Inherited touch input cannot move the next wave's ship"),
        View->Phase==EPaxSurvivalNetPhase::Wave&&View->Wave==2&&PC->GetMoveInput().IsNearlyZero());
    return true;
}
