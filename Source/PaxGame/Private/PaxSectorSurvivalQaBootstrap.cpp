#include "PaxSectorSurvivalQaBootstrap.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxLanRequestedMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalMenuWidget.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

namespace
{
constexpr TCHAR Arena[]=TEXT("/Game/Pax/Maps/SectorSurvival");
constexpr TCHAR Galaxy[]=TEXT("/Game/Pax/Maps/Galaxy");
constexpr double StartupTimeoutSeconds=45.;
FString OutputRoot(const PaxSurvivalQa::FRequest& R)
{return R.Mode==PaxSurvivalQa::EMode::Capture?FPaths::GetPath(R.Output):R.Output;}
const TCHAR* Role(const PaxSurvivalQa::FRequest& R)
{return R.Mode==PaxSurvivalQa::EMode::Capture?TEXT("Capture"):R.Mode==PaxSurvivalQa::EMode::LanHost?TEXT("Host"):TEXT("Client");}
FString ReceiptPath(const PaxSurvivalQa::FRequest& R)
{return R.Mode==PaxSurvivalQa::EMode::Capture?R.Output+TEXT(".bootstrap.json"):R.Output/(FString(Role(R))+TEXT(".bootstrap.json"));}
bool NormalizeAbsolute(FString& Path)
{
    if(Path.IsEmpty()||FPaths::IsRelative(Path)||Path.Contains(TEXT("\n"))||Path.Contains(TEXT("\r")))return false;
    FPaths::NormalizeFilename(Path);
    if(!FPaths::CollapseRelativeDirectories(Path))return false;
    FPaths::NormalizeDirectoryName(Path);
    return !Path.IsEmpty()&&!FPaths::IsRelative(Path);
}
FString Escape(FString Value)
{
    Value.ReplaceInline(TEXT("\\"),TEXT("\\\\"));Value.ReplaceInline(TEXT("\""),TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"),TEXT("\\r"));Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));Value.ReplaceInline(TEXT("\t"),TEXT("\\t"));return Value;
}
}

PaxSurvivalQa::FRequest PaxSurvivalQa::ParseRequest(const TCHAR* Args)
{
    FRequest R;
    TMap<FString,FString> Values;TSet<FString> Duplicates;
    bool bCouchHasAssignment=false;
    const TCHAR* Cursor=Args?Args:TEXT("");FString Token;
    while(FParse::Token(Cursor,Token,false))
    {
        if(!Token.RemoveFromStart(TEXT("-")))continue;
        FString Key,Value;const bool bHasAssignment=Token.Split(TEXT("="),&Key,&Value);
        if(!bHasAssignment)Key=Token;
        Key=Key.ToLower();Value=Value.TrimQuotes();
        if(Key==TEXT("paxsurvivalcapturecouch"))bCouchHasAssignment|=bHasAssignment;
        if(Values.Contains(Key))Duplicates.Add(Key);Values.Add(Key,Value);
        if(Key.StartsWith(TEXT("paxsurvivalcapture"))||Key.StartsWith(TEXT("paxsurvivallan")))R.bRequested=true;
    }
    if(!R.bRequested)return R;
    const auto Reject=[&R](const TCHAR* Why){R.Error=Why;return R;};
    const TSet<FString> Known={TEXT("paxsurvivalcapture"),TEXT("paxsurvivalcaptureoutput"),TEXT("paxsurvivalcapturecharacter"),TEXT("paxsurvivalcapturebuild"),TEXT("paxsurvivalcapturecouch"),
        TEXT("paxsurvivallantest"),TEXT("paxsurvivallantestoutput"),TEXT("paxsurvivallanaddress")};
    for(const auto& Pair:Values)
        if((Pair.Key.StartsWith(TEXT("paxsurvivalcapture"))||Pair.Key.StartsWith(TEXT("paxsurvivallan")))&&!Known.Contains(Pair.Key))return Reject(TEXT("Unknown Survival QA argument"));
    for(const auto& Key:Duplicates)
        if(Key.StartsWith(TEXT("paxsurvival"))||Key==TEXT("userdir"))return Reject(TEXT("Duplicate Survival QA arguments are not allowed"));
    for(const TCHAR* Other:{TEXT("paxbenchmark"),TEXT("paxcampaignbenchmark"),TEXT("paxcampaignresearchhome"),TEXT("paxcampaignphysicalhome"),
        TEXT("paxlantest"),TEXT("paxpresentationcapture"),TEXT("paxruntimeassetaudit"),TEXT("paxaudiodeviceaudit"),TEXT("paxcampaignplaythrough")})
        if(Values.Contains(Other))return Reject(TEXT("Survival QA must run separately from other probes"));
    const FString* Capture=Values.Find(TEXT("paxsurvivalcapture"));
    const FString* Lan=Values.Find(TEXT("paxsurvivallantest"));
    if(bool(Capture)==bool(Lan))return Reject(TEXT("Exactly one explicit Survival capture or LAN role is required"));
    if(Capture)
    {
        if(*Capture!=TEXT("Wave")&&*Capture!=TEXT("Shop")&&*Capture!=TEXT("Run")&&*Capture!=TEXT("Performance"))return Reject(TEXT("Unknown Survival capture mode"));
        if(Values.Contains(TEXT("paxsurvivallantestoutput"))||Values.Contains(TEXT("paxsurvivallanaddress")))return Reject(TEXT("Capture and LAN arguments are mutually exclusive"));
        if(Values.Contains(TEXT("nullrhi")))return Reject(TEXT("Survival capture requires rendering"));
        if(Values.Contains(TEXT("paxsurvivalcapturebuild"))&&*Capture!=TEXT("Shop"))return Reject(TEXT("Build capture requires Shop mode"));
        if(Values.Contains(TEXT("paxsurvivalcapturecouch")))
        {
            if(bCouchHasAssignment||(*Capture!=TEXT("Wave")&&*Capture!=TEXT("Shop"))||Values.Contains(TEXT("paxsurvivalcapturebuild")))
                return Reject(TEXT("Couch capture requires a standalone Wave or Shop and its own probe flag"));
            R.bCouch=true;
        }
        if(const FString* Character=Values.Find(TEXT("paxsurvivalcapturecharacter")))
            if(*Character!=TEXT("1")&&*Character!=TEXT("11")&&*Character!=TEXT("21"))return Reject(TEXT("Capture requires a baseline archetype 1, 11 or 21"));
        R.Mode=EMode::Capture;R.CaptureMode=*Capture;R.Output=Values.FindRef(TEXT("paxsurvivalcaptureoutput"));
    }
    else
    {
        if(*Lan!=TEXT("Host")&&*Lan!=TEXT("Client"))return Reject(TEXT("Survival LAN role must be Host or Client"));
        if(Values.Contains(TEXT("paxsurvivalcaptureoutput"))||Values.Contains(TEXT("paxsurvivalcapturecharacter"))||Values.Contains(TEXT("paxsurvivalcapturebuild"))
            ||Values.Contains(TEXT("paxsurvivalcapturecouch")))return Reject(TEXT("LAN and capture arguments are mutually exclusive"));
        R.Mode=*Lan==TEXT("Host")?EMode::LanHost:EMode::LanClient;R.Output=Values.FindRef(TEXT("paxsurvivallantestoutput"));
        R.Address=Values.FindRef(TEXT("paxsurvivallanaddress"));
        if(R.Mode==EMode::LanClient)
        {
            if(!R.Address.Contains(TEXT(":"))||!UPaxSectorSurvivalMenuWidget::IsValidLanAddress(R.Address))return Reject(TEXT("Survival LAN client requires an explicit valid IP:port address"));
        }
        else if(!R.Address.IsEmpty())return Reject(TEXT("Only the Survival LAN client takes an address"));
    }
    R.UserDir=Values.FindRef(TEXT("userdir"));
    if(!NormalizeAbsolute(R.Output)||!NormalizeAbsolute(R.UserDir)||FPaths::GetCleanFilename(R.Output).IsEmpty())return Reject(TEXT("Survival QA requires explicit absolute output and isolated UserDir paths"));
    if(!FPaths::IsUnderDirectory(R.UserDir,OutputRoot(R))||FPaths::IsSamePath(R.UserDir,OutputRoot(R)))return Reject(TEXT("UserDir must be a strict descendant of this QA run's evidence directory"));
    return R;
}

bool PaxSurvivalQa::ValidateFreshEvidence(const FRequest& R,FString& Error)
{
    Error.Reset();
    if(!R.IsValid()){Error=R.Error.IsEmpty()?TEXT("No valid Survival QA request"):R.Error;return false;}
    FString Output=R.Output,UserDir=R.UserDir;
    if(!NormalizeAbsolute(Output)||!NormalizeAbsolute(UserDir)
        ||!FPaths::IsUnderDirectory(UserDir,OutputRoot(R))||FPaths::IsSamePath(UserDir,OutputRoot(R))
        ||FPaths::IsSamePath(UserDir,FPaths::ProjectDir())||FPaths::IsSamePath(UserDir,FPaths::ProjectSavedDir())
        ||FPaths::IsSamePath(UserDir,FPlatformProcess::UserSettingsDir()))
    {Error=TEXT("The explicit UserDir is not isolated below this run's evidence directory");return false;}
    IFileManager& Files=IFileManager::Get();TArray<FString> Existing;
    if(R.Mode==EMode::Capture)
    {
        for(const TCHAR* Suffix:{TEXT(".png"),TEXT(".json"),TEXT(".json.pending"),TEXT(".profile.bin"),TEXT(".bootstrap.json"),TEXT(".bootstrap.json.pending")})
            if(Files.FileExists(*(Output+Suffix))){Error=TEXT("Survival QA refuses existing capture or bootstrap evidence");return false;}
    }
    else
    {
        Files.FindFiles(Existing,*(Output/(FString(Role(R))+TEXT(".*"))),true,false);
        if(!Existing.IsEmpty()){Error=TEXT("Survival QA refuses existing evidence for this LAN role");return false;}
    }
    Existing.Reset();Files.FindFilesRecursive(Existing,*UserDir,TEXT("*.paxsave"),true,false);
    if(!Existing.IsEmpty()){Error=TEXT("Survival QA UserDir contains an existing campaign save");return false;}
    Files.FindFilesRecursive(Existing,*UserDir,TEXT("pax-profile-v1.bin"),true,false);
    if(!Existing.IsEmpty()){Error=TEXT("Survival QA UserDir contains an existing campaign or player profile");return false;}
    return true;
}

bool PaxSurvivalQa::ApplyTravel(const FRequest& R,APlayerController* PC,FString& Error)
{
    if(!R.IsValid()||!PC||!PC->IsLocalController()||!PC->GetWorld()||PC->GetWorld()->GetNetMode()!=NM_Standalone)
    {Error=TEXT("Survival QA travel requires a valid opt-in and a standalone local player");return false;}
    if(!ValidateFreshEvidence(R,Error))return false;
    if(auto* Instance=PC->GetGameInstance())if(auto* Campaign=Instance->GetSubsystem<UPaxCampaignSubsystem>())Campaign->SetAuxiliaryModeActive(true);
    if(R.Mode==EMode::LanClient)
        PC->ClientTravel(PaxLanRequestedMode::ForJoin(R.Address,PaxLanRequestedMode::EMode::SectorSurvival),TRAVEL_Absolute);
    else UGameplayStatics::OpenLevel(PC,FName(Arena),true,R.Mode==EMode::LanHost?TEXT("SurvivalSeed=42?listen"):
        R.bCouch?TEXT("SurvivalSeed=42?SurvivalCouchPlayers=2?SurvivalGuestArchetype=11"):TEXT("SurvivalSeed=42"));
    return true;
}

namespace
{
struct FBootstrap
{
    PaxSurvivalQa::FRequest Request;
    FTSTicker::FDelegateHandle Handle;
    double Started=0.;bool bTravelIssued=false;
    FString StartMap;
    bool Finish(bool bPass,const FString& Detail,UWorld* World)
    {
        const FString Map=World?World->GetOutermost()->GetName():FString();
        const auto* Instance=World?World->GetGameInstance():nullptr;
#if PLATFORM_ANDROID
        constexpr const TCHAR* IdentityField=TEXT("androidPackage");
        const FString Identity=FPlatformProcess::GetGameBundleId();
#else
        constexpr const TCHAR* IdentityField=TEXT("executable");
        const FString Identity=FPlatformProcess::ExecutablePath();
#endif
        const FString Json=FString::Printf(TEXT("{\"pass\":%s,\"phase\":\"%s\",\"detail\":\"%s\",\"releaseVersion\":\"%s\",\"%s\":\"%s\",\"role\":\"%s\",\"captureMode\":\"%s\",\"startMap\":\"%s\",\"actualMap\":\"%s\",\"target\":\"%s\",\"userDir\":\"%s\",\"travelIssued\":%s,\"netMode\":%d,\"couchRequested\":%s,\"localPlayers\":%d,\"elapsedSeconds\":%.3f}\n"),
            bPass?TEXT("true"):TEXT("false"),bPass?TEXT("complete"):TEXT("failed"),*Escape(Detail),*Escape(GetDefault<UGeneralProjectSettings>()->ProjectVersion),
            IdentityField,*Escape(Identity),Role(Request),*Escape(Request.CaptureMode),*Escape(StartMap),*Escape(Map),
            *Escape(Request.Mode==PaxSurvivalQa::EMode::LanClient?Request.Address:FString(Arena)),*Escape(Request.UserDir),bTravelIssued?TEXT("true"):TEXT("false"),
            World?int32(World->GetNetMode()):-1,Request.bCouch?TEXT("true"):TEXT("false"),Instance?Instance->GetNumLocalPlayers():0,FPlatformTime::Seconds()-Started);
        IFileManager& Files=IFileManager::Get();const FString Path=ReceiptPath(Request),Pending=Path+TEXT(".pending");
        const bool bWritten=!Files.FileExists(*Path)&&!Files.FileExists(*Pending)&&Files.MakeDirectory(*FPaths::GetPath(Path),true)
            &&FFileHelper::SaveStringToFile(Json,*Pending,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)&&Files.Move(*Path,*Pending,false,false);
        UE_LOG(LogTemp,Display,TEXT("PaxSurvivalBootstrap %s"),*Json.TrimEnd());
        if(!bPass||!bWritten)FPlatformMisc::RequestExitWithStatus(false,2);
        return false;
    }
    bool Tick(float)
    {
        UWorld* World=nullptr;APlayerController* PC=nullptr;
        if(GEngine)for(const auto& Context:GEngine->GetWorldContexts())
        {
            auto* Candidate=Context.World();
            if(Context.WorldType!=EWorldType::Game||!Candidate||!Candidate->HasBegunPlay()||!Candidate->GetGameInstance())continue;
            for(FConstPlayerControllerIterator It=Candidate->GetPlayerControllerIterator();It;++It)
                if(auto* Local=It->Get();Local&&Local->IsLocalController()&&Local->GetLocalPlayer()){World=Candidate;PC=Local;break;}
            if(PC)break;
        }
        if(FPlatformTime::Seconds()-Started>StartupTimeoutSeconds)return Finish(false,TEXT("Timed out waiting for the requested real Survival player and NetDriver"),World);
        if(!World||!PC)return true;
        const FString Map=World->GetOutermost()->GetName();if(StartMap.IsEmpty())StartMap=Map;
        if(auto* Survival=Cast<APaxSectorSurvivalPlayerController>(PC);Survival&&Map==Arena)
        {
            auto* Net=World->GetNetDriver();
            const bool Correct=Request.Mode==PaxSurvivalQa::EMode::Capture?World->GetNetMode()==NM_Standalone:
                Request.Mode==PaxSurvivalQa::EMode::LanHost?World->GetNetMode()==NM_ListenServer&&Net&&!Net->ServerConnection:
                World->GetNetMode()==NM_Client&&Net&&Net->ServerConnection;
            const auto* State=Survival->GetSurvivalState();
            const bool bCorrectCouch=!Request.bCouch||(State&&State->bLocalCoop&&World->GetGameInstance()->GetNumLocalPlayers()==2);
            if(Correct&&State&&bCorrectCouch)return Finish(true,TEXT("Requested Survival player and network mode actually reached"),World);
            return true;
        }
        if(bTravelIssued||Map==Arena)return true;
        if(Map!=Galaxy||!Cast<APaxGalaxyPlayerController>(PC)||World->GetNetMode()!=NM_Standalone)
            return Finish(false,TEXT("QA bootstrap refuses travel from an unrelated or connected world"),World);
        FString Error;if(!PaxSurvivalQa::ApplyTravel(Request,PC,Error))return Finish(false,Error,World);
        bTravelIssued=true;return true;
    }
};
TUniquePtr<FBootstrap> Bootstrap;
}

void StartPaxSectorSurvivalQaBootstrap()
{
    if(Bootstrap)return;
    auto Request=PaxSurvivalQa::ParseRequest(FCommandLine::Get());if(!Request.bRequested)return;
    FString Error;
    if(!Request.IsValid()||!PaxSurvivalQa::ValidateFreshEvidence(Request,Error))
    {UE_LOG(LogTemp,Error,TEXT("PaxSurvivalBootstrap: %s"),Request.IsValid()?*Error:*Request.Error);FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Bootstrap=MakeUnique<FBootstrap>();Bootstrap->Request=MoveTemp(Request);Bootstrap->Started=FPlatformTime::Seconds();
    Bootstrap->Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Bootstrap.Get(),&FBootstrap::Tick));
}
void StopPaxSectorSurvivalQaBootstrap()
{
    if(!Bootstrap)return;
    if(Bootstrap->Handle.IsValid())FTSTicker::GetCoreTicker().RemoveTicker(Bootstrap->Handle);
    Bootstrap.Reset();
}
