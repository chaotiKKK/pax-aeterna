#include "PaxSurvivalUiTour.h"

#include "FPaxSectorSurvival.h"
#include "PaxAppShellWidget.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGameUserSettings.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalMenuWidget.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalQaBootstrap.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxShellActionButton.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace PaxSurvivalUiTour
{
namespace
{
constexpr const TCHAR* ImageStages[]={TEXT("entry"),TEXT("setup"),TEXT("pause"),TEXT("confirm"),
    TEXT("canceled"),TEXT("continued"),TEXT("defeat"),TEXT("returned-title")};

bool NormalizeAbsolute(FString& Path)
{
    if(Path.IsEmpty()||FPaths::IsRelative(Path)||Path.Contains(TEXT("\n"))||Path.Contains(TEXT("\r")))return false;
    FPaths::NormalizeFilename(Path);
    return FPaths::CollapseRelativeDirectories(Path)&&!FPaths::IsRelative(Path);
}
}

FRequest ParseRequest(const TCHAR* CommandLine)
{
    FRequest Request;
    TMap<FString,FString> Options;
    TSet<FString> Assigned;
    TSet<FString> Duplicates;
    const TCHAR* Cursor=CommandLine?CommandLine:TEXT("");
    FString Token;
    while(FParse::Token(Cursor,Token,false))
    {
        if(!Token.RemoveFromStart(TEXT("-")))continue;
        FString Key,Value;
        const bool bAssigned=Token.Split(TEXT("="),&Key,&Value);
        if(!bAssigned)Key=Token;
        Key.ToLowerInline();
        Request.bRequested|=Key.StartsWith(TEXT("paxsurvivaluitour"));
        if(Options.Contains(Key))Duplicates.Add(Key);
        Options.Add(Key,Value.TrimQuotes());
        if(bAssigned)Assigned.Add(Key);
    }
    if(!Request.bRequested)return Request;
    const auto Reject=[&Request](const TCHAR* Reason){Request.Error=Reason;return Request;};
    for(const auto& Entry:Options)
    {
        const FString& Key=Entry.Key;
        if(Key.StartsWith(TEXT("paxsurvivaluitour"))&&Key!=TEXT("paxsurvivaluitour")&&
            Key!=TEXT("paxsurvivaluitourtheme")&&Key!=TEXT("paxsurvivaluitourdefeat"))return Reject(TEXT("Unknown Survival UI tour argument"));
        if(Duplicates.Contains(Key)&&(Key.StartsWith(TEXT("paxsurvivaluitour"))||Key==TEXT("userdir")))
            return Reject(TEXT("Duplicate Survival UI tour argument"));
        if(Key==TEXT("nullrhi")||Key.StartsWith(TEXT("paxsurvivalcapture"))||Key.StartsWith(TEXT("paxsurvivallan"))||
            Key==TEXT("paxpresentationcapture")||Key==TEXT("paxbenchmark")||Key==TEXT("paxcampaignbenchmark")||
            Key.StartsWith(TEXT("paxlantest"))||Key.StartsWith(TEXT("paxgamepadhardware"))||Key==TEXT("paxruntimeassetaudit")||
            Key==TEXT("paxaudiodeviceaudit")||Key==TEXT("paxcampaignplaythrough"))return Reject(TEXT("Use the rendered tour by itself"));
    }
    Request.Prefix=Options.FindRef(TEXT("paxsurvivaluitour"));
    Request.UserDir=Options.FindRef(TEXT("userdir"));
    const FString Theme=Options.FindRef(TEXT("paxsurvivaluitourtheme"));
    Request.bDefeat=Options.Contains(TEXT("paxsurvivaluitourdefeat"));
    if((Theme!=TEXT("0")&&Theme!=TEXT("1"))||Assigned.Contains(TEXT("paxsurvivaluitourdefeat")))
        return Reject(TEXT("Specify theme 0 or 1 and use the defeat flag without a value"));
    Request.Theme=FCString::Atoi(*Theme);
    if(!NormalizeAbsolute(Request.Prefix)||FPaths::GetCleanFilename(Request.Prefix).IsEmpty()||!NormalizeAbsolute(Request.UserDir))
        return Reject(TEXT("An absolute evidence prefix and separate UserDir are required"));
    return Request;
}

bool ValidateFreshEvidence(const FRequest& Request,FString& Error)
{
    if(!Request.IsValid()){Error=Request.Error;return false;}
    PaxSurvivalQa::FRequest ExistingGuard;
    ExistingGuard.bRequested=true;
    ExistingGuard.Mode=PaxSurvivalQa::EMode::Capture;
    ExistingGuard.Output=Request.Prefix;
    ExistingGuard.UserDir=Request.UserDir;
    if(!PaxSurvivalQa::ValidateFreshEvidence(ExistingGuard,Error))return false;
    for(const TCHAR* Stage:ImageStages)
        if(IFileManager::Get().FileExists(*(Request.Prefix+TEXT("-")+Stage+TEXT(".png"))))
        {Error=TEXT("Survival UI tour refuses an existing stage image");return false;}
    return true;
}

namespace
{
enum class EStep
{
    Options, Theme, Back, Entry, OpenSetup, Setup, Launch, OpenPause, Pause, Leave, Confirm,
    Cancel, Canceled, Resume, Continued, Defeat, ReturnMenu, ReturnPrompt, ReturnConfirm, ReturnedTitle, Done
};

struct FFrame
{
    const TCHAR* Name=nullptr;
    uint64 Tick=0;
    uint64 Hash=0;
    int32 Wave=0;
    int32 Health=0;
    EPaxSurvivalNetPhase Phase=EPaxSurvivalNetPhase::Inactive;
    bool bPaused=false;
    FIntPoint Size=FIntPoint::ZeroValue;
};

const TCHAR* Truth(bool Value){return Value?TEXT("true"):TEXT("false");}
bool ReadPngSize(const FString& Path,FIntPoint& Size)
{
    TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
    if(!File||File->TotalSize()<1024)return false;
    uint8 Bytes[24]{};
    File->Serialize(Bytes,sizeof(Bytes));
    constexpr uint8 Signature[]={137,80,78,71,13,10,26,10};
    if(File->IsError()||FMemory::Memcmp(Bytes,Signature,sizeof(Signature))||FMemory::Memcmp(Bytes+12,"IHDR",4))return false;
    const auto BigEndian=[&Bytes](int32 I)
    {return int32((uint32(Bytes[I])<<24)|(uint32(Bytes[I+1])<<16)|(uint32(Bytes[I+2])<<8)|Bytes[I+3]);};
    Size=FIntPoint(BigEndian(16),BigEndian(20));
    return Size.X>=64&&Size.Y>=64;
}

bool OnScreen(const UWidget* Widget,const UWorld& World,FIntPoint Viewport)
{
    if(!Widget)return false;
    for(auto* Branch=Widget;Branch;Branch=Branch->GetParent())
    {
        if(!Branch->IsVisible()||Branch->GetRenderOpacity()<.98f)return false;
        if(const auto* Switcher=Cast<UWidgetSwitcher>(Branch->GetParent());Switcher&&Switcher->GetActiveWidget()!=Branch)return false;
    }
    const auto& Geometry=Widget->GetCachedGeometry();
    const FVector2D Size(Geometry.GetLocalSize());
    if(Size.X<1.||Size.Y<1.)return false;
    FVector2D Pixel,Logical;
    USlateBlueprintLibrary::LocalToViewport(&World,Geometry,Size*.5,Pixel,Logical);
    return Pixel.X>=0.&&Pixel.Y>=0.&&Pixel.X<Viewport.X&&Pixel.Y<Viewport.Y;
}

UPaxShellActionButton* FindAction(UUserWidget* Root,const UWorld& World,FIntPoint Viewport,FName Action,int32 Id=INDEX_NONE)
{
    if(!Root||!Root->WidgetTree)return nullptr;
    TArray<UWidget*> Controls;
    Root->WidgetTree->GetAllWidgets(Controls);
    for(auto* Widget:Controls)
        if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==Action&&
            (Id==INDEX_NONE||Button->Id==Id)&&Button->GetIsEnabled()&&OnScreen(Button,World,Viewport))return Button;
    return nullptr;
}

template<class T> T* FindOwnedWidget(APlayerController& PC)
{
    TArray<UUserWidget*> Widgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC,Widgets,T::StaticClass(),false);
    for(auto* Widget:Widgets)if(Widget->GetOwningPlayer()==&PC&&Widget->GetWorld()==PC.GetWorld()&&Widget->IsVisible())return Cast<T>(Widget);
    return nullptr;
}

struct FTour
{
    FRequest Request;
    EStep Step=EStep::Options;
    TOptional<FFrame> Pending;
    TArray<FFrame> Frames;
    TWeakObjectPtr<UWorld> Arena;
    TWeakObjectPtr<UPaxSectorSurvivalWidget> PausedHud;
    uint64 StepFrame=0,PausedTick=0,PausedHash=0,LastWaveTick=0;
    double Started=0.,RequestedAt=0.;
    int32 Actions=0,ReadyPressedWave=0;
    bool bResumed=false,bCanceled=false,bDefeatObserved=false,bReturned=false;

    bool Finish(bool Pass,const TCHAR* Reason)
    {
        FString Rows;
        for(const auto& Frame:Frames)
            Rows+=FString::Printf(TEXT("%s{\"stage\":\"%s\",\"viewport\":[%d,%d],\"serverTick\":\"%llu\",\"stateHash\":\"%llu\",\"wave\":%d,\"health\":%d,\"phase\":%d,\"paused\":%s}"),
                Rows.IsEmpty()?TEXT(""):TEXT(","),Frame.Name,Frame.Size.X,Frame.Size.Y,
                static_cast<unsigned long long>(Frame.Tick),static_cast<unsigned long long>(Frame.Hash),Frame.Wave,Frame.Health,
                static_cast<int32>(Frame.Phase),Truth(Frame.bPaused));
        const FString Json=FString::Printf(TEXT("{\"schema\":1,\"valid\":%s,\"detail\":\"%s\",\"theme\":%d,\"scriptedUiActions\":true,\"actionCount\":%d,\"driverInjectedPilotInput\":false,\"hardwareInputVerified\":false,\"pauseCanceledPreservingRun\":%s,\"resumedSameRun\":%s,\"naturalDefeatRequested\":%s,\"naturalDefeatObserved\":%s,\"returnedToTitle\":%s,\"frames\":[%s]}\n"),
            Truth(Pass),Reason,Request.Theme,Actions,Truth(bCanceled),Truth(bResumed),Truth(Request.bDefeat),Truth(bDefeatObserved),Truth(bReturned),*Rows);
        const FString Temp=Request.Prefix+TEXT(".json.pending");
        const FString Final=Request.Prefix+TEXT(".json");
        const bool bSaved=FFileHelper::SaveStringToFile(Json,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            &&IFileManager::Get().Move(*Final,*Temp,false,true);
        UE_LOG(LogTemp,Display,TEXT("PaxSurvivalUiTour %s"),*Json.TrimEnd());
        FPlatformMisc::RequestExitWithStatus(false,Pass&&bSaved?0:1);
        return false;
    }

    void Advance(EStep Next){Step=Next;StepFrame=GFrameCounter;}

    bool Click(UPaxShellActionButton* Button,EStep Next)
    {
        if(!Button)return false;
        Advance(Next);
        ++Actions;
        Button->OnClicked.Broadcast();
        return true;
    }

    FString ImagePath(const TCHAR* Stage) const{return Request.Prefix+TEXT("-")+Stage+TEXT(".png");}

    void Capture(const TCHAR* Name,EStep Next,FIntPoint Size,const APaxSectorSurvivalGameState* State=nullptr,
        const APaxSectorSurvivalGameMode* Mode=nullptr,const FPaxSurvivalNetPlayer* Pilot=nullptr)
    {
        if(GFrameCounter<StepFrame+3||FScreenshotRequest::IsScreenshotRequested())return;
        Pending=FFrame{Name,State?State->ServerTick:0,Mode?Mode->GetSimulation().StateHash():0,
            State?State->Wave:0,Pilot?Pilot->Health:0,State?State->Phase:EPaxSurvivalNetPhase::Inactive,State&&State->bSoloPaused,Size};
        RequestedAt=FPlatformTime::Seconds();
        FScreenshotRequest::RequestScreenshot(ImagePath(Name),true,false);
        Advance(Next);
    }

    bool PrepareProfile(APlayerController& Player)
    {
        auto* Instance=Player.GetGameInstance();
        auto* Profile=Instance?Instance->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
        if(!Profile)return false;
        auto* Blank=NewObject<UPaxPlayerProfileSubsystem>(Instance);
        Profile->SetProfilePathForTesting(Request.Prefix+TEXT(".profile.bin"));
        return Profile->DecodeProfile(Blank->EncodeProfile())&&Profile->SetSelectedArchetype(1)&&Profile->SaveProfile();
    }

    bool StepInTitle(UWorld& World,FIntPoint Size,APaxGalaxyPlayerController& PC)
    {
        auto* Shell=PC.GetAppShell();
        if(!Shell||!Shell->IsInViewport()||Shell->IsStudioIntroActive())return true;
        const bool bTitle=Shell->GetScreen()==EPaxAppScreen::Title;
        auto* Settings=UPaxGameUserSettings::GetPaxSettings();
        switch(Step)
        {
        case EStep::Options:
            if(bTitle)
                if(auto* Options=FindAction(Shell,World,Size,TEXT("Route"),static_cast<int32>(EPaxAppScreen::Options)))
                {
                    if(!PrepareProfile(PC))return Finish(false,TEXT("Could not create the isolated tour profile"));
                    Click(Options,EStep::Theme);
                }
            break;
        case EStep::Theme:
            if(Shell->GetScreen()==EPaxAppScreen::Options)
                Click(FindAction(Shell,World,Size,TEXT("InterfaceTheme"),Request.Theme),EStep::Back);
            break;
        case EStep::Back:
            if(!Settings||Settings->GetInterfaceTheme()!=Request.Theme)return Finish(false,TEXT("The selected palette did not apply"));
            Click(FindAction(Shell,World,Size,TEXT("Route"),static_cast<int32>(EPaxAppScreen::Title)),EStep::Entry);
            break;
        case EStep::Entry:
            if(bTitle&&FindAction(Shell,World,Size,TEXT("SurvivalMenu")))Capture(ImageStages[0],EStep::OpenSetup,Size);
            break;
        case EStep::OpenSetup:
            if(bTitle)Click(FindAction(Shell,World,Size,TEXT("SurvivalMenu")),EStep::Setup);
            break;
        case EStep::Setup:
        case EStep::Launch:
            if(auto* Setup=FindOwnedWidget<UPaxSectorSurvivalMenuWidget>(PC);Setup&&Setup->WidgetTree&&bTitle&&OnScreen(Setup,World,Size))
            {
                auto* Solo=FindAction(Setup,World,Size,TEXT("Solo"));
                const auto* Guest=Cast<UComboBoxString>(Setup->WidgetTree->FindWidget(TEXT("SurvivalGuestArchetype")));
                const auto* Hull=Cast<UTextBlock>(Setup->WidgetTree->FindWidget(TEXT("SurvivalSetupHull")));
                if(!Solo||!Guest||Guest->GetOptionCount()!=30||!OnScreen(Hull,World,Size))break;
                if(Step==EStep::Setup)Capture(ImageStages[1],EStep::Launch,Size);
                else Click(Solo,EStep::OpenPause);
            }
            break;
        case EStep::ReturnedTitle:
            if(bTitle&&FindAction(Shell,World,Size,TEXT("SurvivalMenu"))&&Arena.Get()!=&World)
            {
                bReturned=true;
                Capture(ImageStages[7],EStep::Done,Size);
            }
            break;
        default:break;
        }
        return true;
    }

    bool StepInArena(UWorld& World,FIntPoint Size,APaxSectorSurvivalPlayerController& PC)
    {
        const auto* State=PC.GetSurvivalState();
        auto* Hud=FindOwnedWidget<UPaxSectorSurvivalWidget>(PC);
        const auto* Mode=World.GetAuthGameMode<APaxSectorSurvivalGameMode>();
        if(!State||!Hud||!Hud->IsInViewport()||!Mode||State->bLobby)return true;
        const auto* Pilot=State->FindPlayer(PC.GetLocalSurvivalPlayerId());
        if(!Pilot||!Pilot->bConnected)return true;
        if(State->bLocalCoop||Pilot->ArchetypeId!=1||State->SimulationRulesVersion!=FPaxSectorSurvival::RulesVersion)
            return Finish(false,TEXT("Unexpected arena startup mode or starter ship"));
        if(!PC.GetMoveInput().IsNearlyZero())return Finish(false,TEXT("External movement entered the neutral capture"));
        const auto Action=[&](FName Name){return FindAction(Hud,World,Size,Name);};
        const auto Take=[&](int32 NameIndex,EStep Next){Capture(ImageStages[NameIndex],Next,Size,State,Mode,Pilot);};
        const bool bFrozen=State->bSoloPaused&&State->ServerTick==PausedTick&&Mode->GetSimulation().StateHash()==PausedHash;
        switch(Step)
        {
        case EStep::OpenPause:
            if(State->Phase==EPaxSurvivalNetPhase::Wave&&State->ServerTick>=60&&PC.CanSendSurvivalInput())
            {
                Arena=&World;
                PausedHud=Hud;
                PausedTick=Mode->GetSimulation().GetState().ElapsedTicks;
                PausedHash=Mode->GetSimulation().StateHash();
                Click(Action(TEXT("Menu")),EStep::Pause);
            }
            break;
        case EStep::Pause:
        case EStep::Leave:
        case EStep::Confirm:
        case EStep::Cancel:
        case EStep::Canceled:
        case EStep::Resume:
            if(!bFrozen||PausedHud.Get()!=Hud||Arena.Get()!=&World||!Hud->IsMenuOpen()||PC.CanSendSurvivalInput())
                return Finish(false,TEXT("The pause menu did not retain and freeze the authoritative run"));
            switch(Step)
            {
            case EStep::Pause:if(Action(TEXT("MenuContinue")))Take(2,EStep::Leave);break;
            case EStep::Leave:Click(Action(TEXT("MenuLeave")),EStep::Confirm);break;
            case EStep::Confirm:if(Action(TEXT("MenuLeaveConfirm"))&&Action(TEXT("MenuCancelLeave")))Take(3,EStep::Cancel);break;
            case EStep::Cancel:Click(Action(TEXT("MenuCancelLeave")),EStep::Canceled);break;
            case EStep::Canceled:
                if(Action(TEXT("MenuContinue"))&&!Action(TEXT("MenuLeaveConfirm")))
                {bCanceled=true;Take(4,EStep::Resume);}
                break;
            case EStep::Resume:Click(Action(TEXT("MenuContinue")),EStep::Continued);break;
            default:break;
            }
            break;
        case EStep::Continued:
            if(Arena.Get()!=&World||PausedHud.Get()!=Hud)return Finish(false,TEXT("Continuing replaced the same run"));
            if(!Hud->IsMenuOpen()&&!State->bSoloPaused&&PC.CanSendSurvivalInput()&&State->ServerTick>=PausedTick+9)
            {
                bResumed=true;
                Take(5,Request.bDefeat?EStep::Defeat:EStep::ReturnMenu);
            }
            break;
        case EStep::Defeat:
            if(State->Phase==EPaxSurvivalNetPhase::Wave)LastWaveTick=State->ServerTick;
            if(State->Phase==EPaxSurvivalNetPhase::Shop&&ReadyPressedWave!=State->Wave&&PC.CanSubmitAction())
            {
                const int32 ShopWave=State->Wave;
                if(Click(Action(TEXT("Ready")),EStep::Defeat))
                {
                    ReadyPressedWave=ShopWave;
                    if(!PC.GetLastSurvivalError().IsEmpty())return Finish(false,TEXT("Authority rejected readiness in the passive tour"));
                }
                return true;
            }
            if(State->Phase==EPaxSurvivalNetPhase::Victory)return Finish(false,TEXT("The neutral run unexpectedly won"));
            if(State->Phase==EPaxSurvivalNetPhase::Defeat&&Pilot->Health==0&&LastWaveTick>PausedTick&&Action(TEXT("Ready")))
            {
                const auto& Events=Mode->GetSimulation().GetEvents();
                for(const auto& Event:Events)if(Event.Kind==EPaxSurvivalEventKind::Defeat)bDefeatObserved=true;
                if(bDefeatObserved)Take(6,EStep::ReturnMenu);
            }
            break;
        case EStep::ReturnMenu:Click(Action(TEXT("Menu")),EStep::ReturnPrompt);break;
        case EStep::ReturnPrompt:Click(Action(TEXT("MenuLeave")),EStep::ReturnConfirm);break;
        case EStep::ReturnConfirm:Click(Action(TEXT("MenuLeaveConfirm")),EStep::ReturnedTitle);break;
        default:break;
        }
        return true;
    }

    bool Tick(float)
    {
        const double Now=FPlatformTime::Seconds();
        if(Started==0.)Started=Now;
        if(Now-Started>150.)return Finish(false,TEXT("Timed out waiting for a real UI state"));
        if(Pending)
        {
            FIntPoint Size;
            if(!FScreenshotRequest::IsScreenshotRequested()&&ReadPngSize(ImagePath(Pending->Name),Size))
            {
                if(Size!=Pending->Size)return Finish(false,TEXT("The PNG does not match the actual viewport"));
                Frames.Add(*Pending);
                Pending.Reset();
                StepFrame=GFrameCounter;
            }
            else if(Now-RequestedAt>8.)return Finish(false,TEXT("A stage screenshot did not finish"));
            return true;
        }
        if(Step==EStep::Done)
        {
            const bool bValid=Frames.Num()==(Request.bDefeat?8:7)&&bCanceled&&bResumed&&bReturned&&(!Request.bDefeat||bDefeatObserved);
            return Finish(bValid,bValid?TEXT("Completed the real Survival UI tour"):TEXT("A required UI stage is missing"));
        }
        if(!GEngine)return true;
        for(const auto& Context:GEngine->GetWorldContexts())
        {
            auto* World=Context.World();
            if(Context.WorldType!=EWorldType::Game||!World||!World->HasBegunPlay())continue;
            const auto* Client=World->GetGameViewport();
            if(!Client||!Client->Viewport)continue;
            const FIntPoint Size=Client->Viewport->GetSizeXY();
            if(Size.X<64||Size.Y<64)continue;
            if(World->GetNetMode()!=NM_Standalone)return Finish(false,TEXT("The tour requires a standalone viewport"));
            if(auto* PC=Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());PC&&PC->GetLocalPlayer())return StepInTitle(*World,Size,*PC);
            if(auto* PC=Cast<APaxSectorSurvivalPlayerController>(World->GetFirstPlayerController());PC&&PC->GetLocalPlayer())return StepInArena(*World,Size,*PC);
        }
        return true;
    }
};

TUniquePtr<FTour> Tour;
FTSTicker::FDelegateHandle Handle;
}
}

bool StartPaxSurvivalUiTour()
{
    using namespace PaxSurvivalUiTour;
    FRequest Request=ParseRequest(FCommandLine::Get());
    if(!Request.bRequested)return false;
    if(Handle.IsValid())return true;
    FString Error;
    if(Request.IsValid()&&ValidateFreshEvidence(Request,Error)&&
        !IFileManager::Get().MakeDirectory(*FPaths::GetPath(Request.Prefix),true))Error=TEXT("Could not create the evidence directory");
    if(!Request.IsValid()||!Error.IsEmpty())
    {
        UE_LOG(LogTemp,Error,TEXT("PaxSurvivalUiTour could not start: %s"),*(Request.Error.IsEmpty()?Error:Request.Error));
        FPlatformMisc::RequestExitWithStatus(false,2);
        return true;
    }
    Tour=MakeUnique<FTour>();
    Tour->Request=MoveTemp(Request);
    Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Tour.Get(),&FTour::Tick));
    return true;
}

void StopPaxSurvivalUiTour()
{
    using namespace PaxSurvivalUiTour;
    if(Handle.IsValid())FTSTicker::GetCoreTicker().RemoveTicker(Handle);
    Handle.Reset();
    Tour.Reset();
}
