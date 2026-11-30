#include "PaxGamepadHardwareProbe.h"
#include "PaxGamepadSubsystem.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalWidget.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectIterator.h"
#include "UObject/Package.h"
#if PLATFORM_WINDOWS
#include "GameInputBaseModule.h"
#include "GameInputDeveloperSettings.h"
#endif

namespace
{
FString Escape(FString Value)
{Value.ReplaceInline(TEXT("\\"),TEXT("\\\\"));Value.ReplaceInline(TEXT("\""),TEXT("\\\""));Value.ReplaceInline(TEXT("\r"),TEXT("\\r"));Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));return Value;}
bool Absolute(FString& Path)
{if(Path.IsEmpty()||FPaths::IsRelative(Path)||Path.Contains(TEXT("\n"))||Path.Contains(TEXT("\r")))return false;FPaths::NormalizeFilename(Path);return FPaths::CollapseRelativeDirectories(Path);}
const TCHAR* Bool(bool Value){return Value?TEXT("true"):TEXT("false");}
uint64 Delta(uint64 Value,uint64 Base){return Value>=Base?Value-Base:0;}
}

PaxGamepadHardwareQa::FRequest PaxGamepadHardwareQa::Parse(const TCHAR* CommandLine)
{
    FRequest R;TMap<FString,FString> Args;TSet<FString> Duplicate;const TCHAR* Cursor=CommandLine?CommandLine:TEXT("");FString Token;
    while(FParse::Token(Cursor,Token,false))
    {if(!Token.RemoveFromStart(TEXT("-")))continue;FString Key,Value;if(!Token.Split(TEXT("="),&Key,&Value))Key=Token;Key=Key.ToLower();if(Args.Contains(Key))Duplicate.Add(Key);Args.Add(Key,Value.TrimQuotes());}
    R.bRequested=Args.Contains(TEXT("paxgamepadhardwareprobe"));if(!R.bRequested)return R;
    const auto Reject=[&](const TCHAR* Why){R.Error=Why;return R;};
    if(Duplicate.Contains(TEXT("paxgamepadhardwareprobe"))||Duplicate.Contains(TEXT("userdir")))return Reject(TEXT("Duplicate hardware probe paths"));
    for(const auto& Arg:Args)
        if(Arg.Key.StartsWith(TEXT("paxsurvivalcapture"))||Arg.Key.StartsWith(TEXT("paxsurvivallan"))||Arg.Key.StartsWith(TEXT("paxpresentation"))
            ||Arg.Key.Contains(TEXT("benchmark"))||Arg.Key==TEXT("paxlantest")||Arg.Key==TEXT("paxcampaignplaythrough")||Arg.Key==TEXT("nullrhi")
            ||(Arg.Key==TEXT("execcmds")&&Arg.Value.Contains(TEXT("Automation"),ESearchCase::IgnoreCase)))return Reject(TEXT("Physical hardware observation cannot run with capture, LAN, automation or autopilot probes"));
    R.Output=Args.FindRef(TEXT("paxgamepadhardwareprobe"));R.UserDir=Args.FindRef(TEXT("userdir"));
    if(!Absolute(R.Output)||!Absolute(R.UserDir)||FPaths::GetCleanFilename(R.Output).IsEmpty())return Reject(TEXT("Explicit absolute QA prefix and UserDir required"));
    const FString Parent=FPaths::GetPath(R.Output);
    if(!FPaths::IsUnderDirectory(R.Output,TEXT("C:/PaxBuilds"))||!FPaths::IsUnderDirectory(R.UserDir,Parent)||FPaths::IsSamePath(R.UserDir,Parent)
        ||FPaths::IsUnderDirectory(R.Output,FPaths::ProjectDir())||FPaths::IsSamePath(R.UserDir,FPaths::ProjectSavedDir()))return Reject(TEXT("Hardware QA requires isolated output below C:/PaxBuilds and a strict child UserDir"));
    R.bValid=true;return R;
}

namespace
{
struct FHardwareProbe
{
    PaxGamepadHardwareQa::FRequest Request;
    double Started=FPlatformTime::Seconds(),ReadyAt=0.,MovementAt=0.,NextPauseAttempt=0.;
    FString ReadyUtc,ProfilePath;TWeakObjectPtr<UGameInstance> ProfileInstance;
    TWeakObjectPtr<APaxSectorSurvivalPlayerController> Controller;
    FPaxGamepadHardwareObservation Baseline,Observed;
    FVector MovementStart=FVector::ZeroVector;double MaxDistance=0.;
    uint32 MovementAck=0,LastAck=0;int32 PlayerId=0,HudCount=0,LocalPlayers=0,Width=0,Height=0;
    uint64 FocusedSamples=0,InputMatchSamples=0;bool bPauseOwned=false,bProfileIsolated=false,bFinished=false,bKeyboardContamination=false,bBackend=false;
    bool Write(const FString& Suffix,const FString& Json)
    {
        const FString File=Request.Output+Suffix,Pending=File+TEXT(".pending");auto& Files=IFileManager::Get();
        return !Files.FileExists(*File)&&!Files.FileExists(*Pending)&&Files.MakeDirectory(*FPaths::GetPath(File),true)
            &&FFileHelper::SaveStringToFile(Json,*Pending,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)&&Files.Move(*File,*Pending,false,false);
    }
    void Isolate(UWorld* World)
    {
        auto* Instance=World?World->GetGameInstance():nullptr;if(!Instance||World->WorldType!=EWorldType::Game||ProfileInstance.Get()==Instance)return;
        if(auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>())
        {ProfilePath=Request.Output+TEXT(".profile.bin");Profile->SetProfilePathForTesting(ProfilePath);ProfileInstance=Instance;bProfileIsolated=true;}
    }
    bool Finish(bool bPass,const FString& Detail,bool bExit=true)
    {
        bFinished=true;auto* PC=Controller.Get();auto* World=PC?PC->GetWorld():nullptr;
#if PLATFORM_ANDROID
        constexpr const TCHAR* IdentityField=TEXT("androidPackage");
        const FString Identity=FPlatformProcess::GetGameBundleId();
#else
        constexpr const TCHAR* IdentityField=TEXT("executable");
        const FString Identity=FPlatformProcess::ExecutablePath();
#endif
        const FString Json=FString::Printf(TEXT("{\"schema\":1,\"kind\":\"PaxPassiveGamepadHardware\",\"pass\":%s,\"detail\":\"%s\",\"releaseVersion\":\"%s\",\"%s\":\"%s\",\"map\":\"%s\",\"userDir\":\"%s\",\"profilePath\":\"%s\",\"profileIsolated\":%s,\"readyUtc\":\"%s\",\"elapsedSeconds\":%.3f,\"measurementSeconds\":%.3f,\"gameInputInterface\":%s,\"slateAcceptedAxisEvents\":\"%llu\",\"slateAcceptedMoveAxisEvents\":\"%llu\",\"buttonProofKey\":\"Gamepad_FaceButton_Bottom\",\"buttonProofPolicy\":\"NonRepeatingFaceButtonBottomOnly\",\"slateAcceptedButtonDownEvents\":\"%llu\",\"inputDeviceId\":%d,\"lastAxis\":\"%s\",\"lastButton\":\"%s\",\"seat\":1,\"playerId\":%d,\"localPlayers\":%d,\"primaryHudCount\":%d,\"viewport\":[%d,%d],\"focusedSamples\":\"%llu\",\"controllerInputMatchSamples\":\"%llu\",\"movementStartAck\":%u,\"lastOwnedAck\":%u,\"ownedMovementCm\":%.3f,\"keyboardMovementObserved\":%s,\"initialPauseViaNormalAction\":%s,\"autopilot\":false,\"injectedInput\":false,\"hardwareAttribution\":\"Real Slate input device id and seat observed; no Bluetooth VID/PID binding or two-physical-controller claim\"}\n"),
            Bool(bPass),*Escape(Detail),*Escape(GetDefault<UGeneralProjectSettings>()->ProjectVersion),IdentityField,*Escape(Identity),*Escape(World?World->GetOutermost()->GetName():FString()),*Escape(Request.UserDir),*Escape(ProfilePath),Bool(bProfileIsolated),*ReadyUtc,FPlatformTime::Seconds()-Started,ReadyAt>0.?FPlatformTime::Seconds()-ReadyAt:0.,Bool(bBackend),
            static_cast<unsigned long long>(Delta(Observed.AxisEvents,Baseline.AxisEvents)),static_cast<unsigned long long>(Delta(Observed.MoveAxisEvents,Baseline.MoveAxisEvents)),static_cast<unsigned long long>(Delta(Observed.ButtonDownEvents,Baseline.ButtonDownEvents)),Observed.DeviceId,*Observed.LastAxis.ToString(),*Observed.LastButton.ToString(),PlayerId,LocalPlayers,HudCount,Width,Height,static_cast<unsigned long long>(FocusedSamples),static_cast<unsigned long long>(InputMatchSamples),MovementAck,LastAck,MaxDistance,Bool(bKeyboardContamination),Bool(NextPauseAttempt>0.));
        const bool Saved=Write(TEXT(".json"),Json);UE_LOG(LogTemp,Display,TEXT("PaxGamepadHardware FINAL %s"),*Json.TrimEnd());
        if(bExit)FPlatformMisc::RequestExitWithStatus(false,bPass&&Saved?0:2);return false;
    }
    bool Tick(float)
    {
        const double Now=FPlatformTime::Seconds();if(Now-Started>=120.)return Finish(false,TEXT("Overall hardware probe deadline expired"));
        UWorld* World=nullptr;APaxSectorSurvivalPlayerController* PC=nullptr;UGameInstance* Instance=nullptr;
        if(GEngine)for(const auto& Context:GEngine->GetWorldContexts())
        {auto* Candidate=Context.World();if(Context.WorldType!=EWorldType::Game||!Candidate||!Candidate->HasBegunPlay())continue;Isolate(Candidate);auto* GI=Candidate->GetGameInstance();auto* Local=GI?GI->GetFirstGamePlayer():nullptr;auto* Own=Local?Cast<APaxSectorSurvivalPlayerController>(Local->PlayerController.Get()):nullptr;if(Own){World=Candidate;Instance=GI;PC=Own;break;}}
        if(!PC||!World||!Instance)return true;Controller=PC;
        if(World->GetNetMode()!=NM_Standalone||World->GetOutermost()->GetName()!=TEXT("/Game/Pax/Maps/SectorSurvival"))return Finish(false,TEXT("Probe requires the ordinary standalone Survival arena"));
        auto* Pad=Instance->GetSubsystem<UPaxGamepadSubsystem>();const auto* State=PC->GetSurvivalState();PlayerId=PC->GetLocalSurvivalPlayerId();const auto* Player=State?State->FindPlayer(PlayerId):nullptr;
        LocalPlayers=Instance->GetNumLocalPlayers();if(!Pad||!Player||!bProfileIsolated)return true;
        if(LocalPlayers!=1||PlayerId!=1||State->bLocalCoop)return Finish(false,TEXT("This single-controller probe requires one ordinary local player"));
        PC->GetViewportSize(Width,Height);HudCount=0;for(TObjectIterator<UPaxSectorSurvivalWidget> It;It;++It)if(It->GetWorld()==World&&It->GetOwningPlayer()==PC&&It->IsInViewport())++HudCount;
        const bool Focused=FPlatformApplicationMisc::IsThisApplicationForeground()&&Pad->IsApplicationActiveForInput()&&Pad->HasActiveGameViewport();
        if(!ReadyAt)
        {
            if(!Focused&&PC->CanSendSurvivalInput()&&!State->bSoloPaused&&Now>=NextPauseAttempt)
            {NextPauseAttempt=Now+.2;if(PC->SubmitAction(EPaxSurvivalAction::PauseSolo,1))bPauseOwned=true;}
            if(Focused&&bPauseOwned&&State->bSoloPaused&&Now>=NextPauseAttempt)
            {NextPauseAttempt=Now+.2;if(PC->SubmitAction(EPaxSurvivalAction::PauseSolo,0))bPauseOwned=false;}
            if(!Focused||!PC->CanSendSurvivalInput()||HudCount!=1||Width<=0||Height<=0)return true;
#if PLATFORM_WINDOWS && GAME_INPUT_SUPPORT
            bBackend=FModuleManager::Get().IsModuleLoaded(TEXT("GameInputWindows"))&&FGameInputBaseModule::GetGameInput()!=nullptr&&UGameInputPlatformSettings::Get()->bProcessGamepad;
#endif
            if(!bBackend)return Finish(false,TEXT("Actual Windows GameInput backend is unavailable or gamepad processing disabled"));
            Baseline=Observed=Pad->GetHardwareObservation(1);ReadyAt=Now;ReadyUtc=FDateTime::UtcNow().ToIso8601();
            const FString Json=FString::Printf(TEXT("{\"schema\":1,\"ready\":true,\"buttonProofKey\":\"Gamepad_FaceButton_Bottom\",\"readyUtc\":\"%s\",\"secondsAvailable\":60,\"profileIsolated\":true,\"viewport\":[%d,%d],\"localPlayers\":1,\"playerId\":1,\"primaryHudCount\":1,\"gameInputInterface\":true,\"autopilot\":false}\n"),*ReadyUtc,Width,Height);
            if(!Write(TEXT(".ready.json"),Json))return Finish(false,TEXT("Could not write fresh READY evidence"));
            UE_LOG(LogTemp,Display,TEXT("PaxGamepadHardware READY: 60 seconds; move the left stick and press A (Gamepad_FaceButton_Bottom) in this focused arena. %s"),*Json.TrimEnd());return true;
        }
        Observed=Pad->GetHardwareObservation(1);LastAck=Player->InputSequence;
        if(Focused)
        {
            ++FocusedSamples;const auto Input=Pad->GetSeatInput(1);const FVector2D Expected(Input.Move.Y,Input.Move.X);
            for(const FKey& Key:{EKeys::W,EKeys::A,EKeys::S,EKeys::D,EKeys::Up,EKeys::Down,EKeys::Left,EKeys::Right})bKeyboardContamination|=PC->IsInputKeyDown(Key);
            const bool Matched=Expected.SizeSquared()>.04&&PC->GetMoveInput().Equals(Expected,.08)&&PC->CanSendSurvivalInput();
            if(Matched&&Observed.MoveAxisEvents>Baseline.MoveAxisEvents)
            {++InputMatchSamples;if(!MovementAt){MovementAt=Now;MovementStart=FVector(Player->Position);MovementAck=LastAck;}else MaxDistance=FMath::Max(MaxDistance,FVector::Dist2D(MovementStart,FVector(Player->Position)));}
            if(Observed.AxisEvents>Baseline.AxisEvents&&Observed.MoveAxisEvents>Baseline.MoveAxisEvents&&Observed.ButtonDownEvents>Baseline.ButtonDownEvents&&Observed.LastButton==EKeys::Gamepad_FaceButton_Bottom.GetFName()&&InputMatchSamples>1&&LastAck>MovementAck&&MaxDistance>100.&&HudCount==1&&!bKeyboardContamination)
                return Finish(true,TEXT("Real Slate A (Gamepad_FaceButton_Bottom) plus left-stick input reached seat one, its owned ACK and more than 100 cm of authoritative movement"));
        }
        if(Now-ReadyAt>=60.)return Finish(false,TEXT("Focused hardware window ended without the required real A (FaceButton_Bottom), left-stick, owned ACK and movement proof"));
        return true;
    }
};
TUniquePtr<FHardwareProbe> Probe;FTSTicker::FDelegateHandle TickHandle;FDelegateHandle WorldHandle;
void BeforeActors(UWorld* World,ELevelTick,float){if(Probe&&!Probe->bFinished)Probe->Isolate(World);}
}

void StartPaxGamepadHardwareProbe()
{
    const auto Request=PaxGamepadHardwareQa::Parse(FCommandLine::Get());if(!Request.bRequested||Probe)return;
    bool Fresh=Request.bValid;for(const TCHAR* Suffix:{TEXT(".json"),TEXT(".json.pending"),TEXT(".ready.json"),TEXT(".ready.json.pending"),TEXT(".profile.bin")})Fresh&=!IFileManager::Get().FileExists(*(Request.Output+Suffix));
    if(Fresh)
    {
        TArray<FString> Existing;
        IFileManager::Get().FindFilesRecursive(Existing,*Request.UserDir,TEXT("*.paxsave"),true,false);
        IFileManager::Get().FindFilesRecursive(Existing,*Request.UserDir,TEXT("pax-profile-v1.bin"),true,false);
        Fresh=Existing.IsEmpty();
    }
    if(!Fresh){UE_LOG(LogTemp,Error,TEXT("PaxGamepadHardware rejected: %s"),*Request.Error);FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Probe=MakeUnique<FHardwareProbe>();Probe->Request=Request;
    WorldHandle=FWorldDelegates::OnWorldPreActorTick.AddStatic(&BeforeActors);
    TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Delta){return Probe&&!Probe->bFinished?Probe->Tick(Delta):false;}));
}
void StopPaxGamepadHardwareProbe()
{
    if(TickHandle.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);TickHandle.Reset();}
    FWorldDelegates::OnWorldPreActorTick.Remove(WorldHandle);WorldHandle.Reset();
    if(Probe&&!Probe->bFinished)Probe->Finish(false,TEXT("Process stopped before hardware observation completed"),false);Probe.Reset();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHardwareProbeArguments,"Pax.Input.Gamepad.HardwareProbeArguments",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHardwareProbeArguments::RunTest(const FString&)
{
    using namespace PaxGamepadHardwareQa;
    TestFalse(TEXT("Ordinary launch does not opt into hardware QA"),Parse(TEXT("-game")).bRequested);
    const FString Valid=TEXT("-PaxGamepadHardwareProbe=C:/PaxBuilds/qa/hardware -UserDir=C:/PaxBuilds/qa/hardware-user");
    TestTrue(TEXT("Explicit fresh QA paths admit a passive probe"),Parse(*Valid).bValid);
    TestFalse(TEXT("UserDir is mandatory"),Parse(TEXT("-PaxGamepadHardwareProbe=C:/PaxBuilds/qa/hardware")).bValid);
    TestFalse(TEXT("Relative output is rejected"),Parse(TEXT("-PaxGamepadHardwareProbe=relative -UserDir=C:/PaxBuilds/qa/user")).bValid);
    TestFalse(TEXT("Foreign UserDir is rejected"),Parse(TEXT("-PaxGamepadHardwareProbe=C:/PaxBuilds/qa/hardware -UserDir=C:/Users/HP")).bValid);
    TestFalse(TEXT("Synthetic capture cannot coexist"),Parse(*(Valid+TEXT(" -PaxSurvivalCapture=Wave"))).bValid);
    TestFalse(TEXT("LAN cannot coexist"),Parse(*(Valid+TEXT(" -PaxSurvivalLanTest=Host"))).bValid);
    TestFalse(TEXT("Duplicate probe flags cannot coexist"),Parse(*(Valid+TEXT(" -PaxGamepadHardwareProbe=C:/PaxBuilds/qa/other"))).bValid);
    return true;
}
#endif
