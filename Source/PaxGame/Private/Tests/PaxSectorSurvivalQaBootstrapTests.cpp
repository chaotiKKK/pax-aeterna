#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PaxSectorSurvivalQaBootstrap.h"
#include "PaxLanRequestedMode.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PaxPlayerProfileSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalQaParser,"Pax.Survival.Qa.BootstrapArguments",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalQaParser::RunTest(const FString&)
{
    using namespace PaxSurvivalQa;
    const auto Normal=ParseRequest(TEXT("-windowed -PaxPresentationCapture=Title"));
    TestFalse(TEXT("Ordinary title startup does not request Survival travel"),Normal.bRequested);
    TestTrue(TEXT("A normal title command line is not an error"),Normal.Error.IsEmpty());
    const FString Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation/SurvivalBootstrap"));
    const FString Paths=FString::Printf(TEXT(" -PaxSurvivalCaptureOutput=\"%s/wave\" -UserDir=\"%s/user\""),*Root,*Root);
    for(const TCHAR* Mode:{TEXT("Wave"),TEXT("Shop"),TEXT("Run"),TEXT("Performance")})
    {
        const auto Request=ParseRequest(*(FString(TEXT("-PaxSurvivalCapture="))+Mode+Paths));
        TestTrue(FString(TEXT("Explicit known solo capture mode "))+Mode,Request.IsValid()&&Request.Mode==EMode::Capture&&Request.CaptureMode==Mode&&!Request.bCouch);
    }
    for(const TCHAR* Mode:{TEXT("Wave"),TEXT("Shop")})
    {
        const auto Request=ParseRequest(*(FString(TEXT("-PaxSurvivalCapture="))+Mode+TEXT(" -PaxSurvivalCaptureCouch")+Paths));
        TestTrue(FString(TEXT("Explicit local co-op capture mode "))+Mode,Request.IsValid()&&Request.Mode==EMode::Capture&&Request.bCouch);
    }
    const FString LanPaths=FString::Printf(TEXT(" -PaxSurvivalLanTestOutput=\"%s\" -UserDir=\"%s/user\""),*Root,*Root);
    TestTrue(TEXT("Explicit LAN host is admitted"),ParseRequest(*(FString(TEXT("-PaxSurvivalLanTest=Host"))+LanPaths)).IsValid());
    const auto Client=ParseRequest(*(FString(TEXT("-PaxSurvivalLanTest=Client -PaxSurvivalLanAddress=127.0.0.1:17885"))+LanPaths));
    TestTrue(TEXT("Explicit LAN client address is admitted"),Client.IsValid()&&Client.Mode==EMode::LanClient);
    TestEqual(TEXT("UI and QA share the Survival protocol marker"),PaxLanRequestedMode::ForJoin(Client.Address,PaxLanRequestedMode::EMode::SectorSurvival),FString(TEXT("127.0.0.1:17885?PaxRequestedMode=SectorSurvival")));
    const FString Invalid[]={
        TEXT("-PaxSurvivalCapture=Unknown")+Paths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalLanTest=Host")+Paths+LanPaths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureOutput=relative -UserDir=relative"),
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureOutput=\"")+Root+TEXT("/wave\""),
        TEXT("-PaxSurvivalLanTest=Alien")+LanPaths,
        TEXT("-PaxSurvivalLanTest=Client")+LanPaths,
        TEXT("-PaxSurvivalLanTest=Client -PaxSurvivalLanAddress=127.0.0.1")+LanPaths,
        TEXT("-PaxSurvivalLanTest=Client -PaxSurvivalLanAddress=127.0.0.1:7777?listen")+LanPaths,
        TEXT("-PaxSurvivalLanTest=Client -PaxSurvivalLanAddress=127.0.0.1:65536")+LanPaths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureBuild")+Paths,
        TEXT("-PaxSurvivalCaptureCouch")+Paths,
        TEXT("-PaxSurvivalCapture=Run -PaxSurvivalCaptureCouch")+Paths,
        TEXT("-PaxSurvivalCapture=Performance -PaxSurvivalCaptureCouch")+Paths,
        TEXT("-PaxSurvivalCapture=Shop -PaxSurvivalCaptureCouch -PaxSurvivalCaptureBuild")+Paths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureCouch=false")+Paths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureCouch=")+Paths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureCouch -paxsurvivalcapturecouch")+Paths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureCouchTypo")+Paths,
        TEXT("-PaxSurvivalLanTest=Host -PaxSurvivalCaptureCouch")+LanPaths,
        TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCapture=Shop")+Paths,
        TEXT("-PaxSurvivalCapture=Shop -PaxLanTest=Host")+Paths};
    for(const auto& Args:Invalid)
    {const auto Request=ParseRequest(*Args);TestTrue(TEXT("Malformed or conflicting opt-in is rejected before travel"),Request.bRequested&&!Request.IsValid()&&!Request.Error.IsEmpty());}
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalQaFreshness,"Pax.Survival.Qa.BootstrapFreshness",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalQaFreshness::RunTest(const FString&)
{
    using namespace PaxSurvivalQa;
    const FString Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation/SurvivalBootstrap")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    const FString Args=FString::Printf(TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureOutput=\"%s/wave\" -UserDir=\"%s/user\""),*Root,*Root);
    auto Request=ParseRequest(*Args);FString Error;
    TestTrue(TEXT("New isolated evidence is admitted"),ValidateFreshEvidence(Request,Error));
    TestFalse(TEXT("Read-only validation creates no evidence directory"),IFileManager::Get().DirectoryExists(*Root));
    if(!IFileManager::Get().MakeDirectory(*Root,true))return false;
    const FString Existing=Root/TEXT("wave.json");
    if(!FFileHelper::SaveStringToFile(TEXT("existing proof"),*Existing))return false;
    TestFalse(TEXT("An existing capture proof cannot be overwritten"),ValidateFreshEvidence(Request,Error));
    FString Preserved;FFileHelper::LoadFileToString(Preserved,*Existing);
    TestEqual(TEXT("Freshness rejection preserves existing proof bytes"),Preserved,FString(TEXT("existing proof")));
    Request.Output=Root/TEXT("newwave");Request.UserDir=FPaths::GetPath(Root)/TEXT("outside-profile");
    TestFalse(TEXT("UserDir must be isolated below this run's evidence directory"),ValidateFreshEvidence(Request,Error));
    IFileManager::Get().Delete(*Existing);IFileManager::Get().DeleteDirectory(*Root,false,false);
    return true;
}

// No viewport or engine tick is needed: use the actual OpenLevel/ClientTravel
// implementations and inspect the real WorldContext queue they produced.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalQaTravel,"Pax.Survival.Qa.BootstrapTravelProtocol",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalQaTravel::RunTest(const FString&)
{
    using namespace PaxSurvivalQa;
    if(!GEngine)return false;
    const auto PreviousToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    const auto PreviousAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    const auto PreviousFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;
    UWorld* PreviousWorld=GWorld;
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
    Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("SurvivalBootstrapTravel")));
    UWorld* World=Instance->GetWorld();
    if(!World)
    {
        Instance->Shutdown();GWorld=PreviousWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PreviousToken;FNetDelegates::OnReceivedNetworkEncryptionAck=PreviousAck;FNetDelegates::OnReceivedNetworkEncryptionFailure=PreviousFailure;
        return false;
    }
    const FString Root=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Automation/SurvivalBootstrap")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    if(auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>())Profile->SetProfilePathForTesting(Root/TEXT("isolated.profile"));
    World->InitializeActorsForPlay(FURL());
    auto* PC=World->SpawnActor<APlayerController>();
    auto* Context=Instance->GetWorldContext();FString Error;
    if(TestNotNull(TEXT("Native standalone travel controller"),PC)&&TestNotNull(TEXT("Real travel context"),Context))
    {
        const FString Before=Context->TravelURL;
        const auto Capture=ParseRequest(*FString::Printf(TEXT("-PaxSurvivalCapture=Wave -PaxSurvivalCaptureOutput=\"%s/wave\" -UserDir=\"%s/user\""),*Root,*Root));
        TestFalse(TEXT("The real controller needs a local player before admitting a valid capture request"),
            ApplyTravel(Capture,PC,Error));
        TestEqual(TEXT("A controller without an owning player leaves the travel queue untouched"),Context->TravelURL,Before);
        // In a no-driver standalone world UE classifies the controller by its
        // ULocalPlayer. The base UPlayer does not model an owning game client.
        auto* LocalPlayer=NewObject<ULocalPlayer>(GEngine);
        PC->SetPlayer(LocalPlayer);
        TestTrue(TEXT("The actual local player owns this standalone travel controller"),
            PC->GetLocalPlayer()==LocalPlayer&&PC->IsLocalController()&&World->GetNetMode()==NM_Standalone);
        TestFalse(TEXT("A normal title request cannot queue travel"),ApplyTravel(ParseRequest(TEXT("-windowed")),PC,Error));
        TestEqual(TEXT("Ordinary launch leaves the travel queue unchanged"),Context->TravelURL,Before);
        const bool bCaptureQueued=ApplyTravel(Capture,PC,Error);
        TestTrue(FString(TEXT("Capture uses actual OpenLevel scheduling"))+(bCaptureQueued?FString():TEXT(" — ")+Error),bCaptureQueued);
        FURL CaptureURL(nullptr,*Context->TravelURL,TRAVEL_Absolute);
        TestEqual(TEXT("Capture destination is the cooked Survival arena"),CaptureURL.Map,FString(TEXT("/Game/Pax/Maps/SectorSurvival")));
        TestFalse(TEXT("Capture remains standalone"),CaptureURL.HasOption(TEXT("listen")));
        TestFalse(TEXT("Ordinary wave capture does not request a second local player"),CaptureURL.HasOption(TEXT("SurvivalCouchPlayers")));
        Context->TravelURL.Reset();
        const auto Couch=ParseRequest(*FString::Printf(TEXT("-PaxSurvivalCapture=Shop -PaxSurvivalCaptureCouch -PaxSurvivalCaptureOutput=\"%s/couch\" -UserDir=\"%s/user\""),*Root,*Root));
        TestTrue(TEXT("Explicit Couch shop capture queues actual local co-op travel"),ApplyTravel(Couch,PC,Error));
        const FURL CouchURL(nullptr,*Context->TravelURL,TRAVEL_Absolute);
        TestTrue(TEXT("Couch probe requests the same cooked arena, two local players and the organic guest"),
            CouchURL.Map==CaptureURL.Map&&!CouchURL.HasOption(TEXT("listen"))
            &&FString(CouchURL.GetOption(TEXT("SurvivalCouchPlayers="),TEXT("")))==TEXT("2")
            &&FString(CouchURL.GetOption(TEXT("SurvivalGuestArchetype="),TEXT("")))==TEXT("11"));
        Context->TravelURL.Reset();
        const auto Host=ParseRequest(*FString::Printf(TEXT("-PaxSurvivalLanTest=Host -PaxSurvivalLanTestOutput=\"%s\" -UserDir=\"%s/user\""),*Root,*Root));
        const bool bHostQueued=ApplyTravel(Host,PC,Error);
        TestTrue(FString(TEXT("Host uses actual OpenLevel scheduling"))+(bHostQueued?FString():TEXT(" — ")+Error),bHostQueued);
        FURL HostURL(nullptr,*Context->TravelURL,TRAVEL_Absolute);
        TestTrue(TEXT("Host schedules the same arena with listen enabled"),HostURL.Map==CaptureURL.Map&&HostURL.HasOption(TEXT("listen")));
        Context->TravelURL.Reset();
        const auto Client=ParseRequest(*FString::Printf(TEXT("-PaxSurvivalLanTest=Client -PaxSurvivalLanAddress=127.0.0.1:17885 -PaxSurvivalLanTestOutput=\"%s\" -UserDir=\"%s/user\""),*Root,*Root));
        const bool bClientQueued=ApplyTravel(Client,PC,Error);
        TestTrue(FString(TEXT("Client uses the actual owning PlayerController travel path"))+(bClientQueued?FString():TEXT(" — ")+Error),bClientQueued);
        TestEqual(TEXT("Client queued URL carries the same mode guard as the real menu"),Context->TravelURL,PaxLanRequestedMode::ForJoin(TEXT("127.0.0.1:17885"),PaxLanRequestedMode::EMode::SectorSurvival));
        Context->TravelURL.Reset();
    }
    if(PC)PC->Destroy();Instance->Shutdown();World->DestroyWorld(false);GEngine->DestroyWorldContext(World);GWorld=PreviousWorld;
    FNetDelegates::OnReceivedNetworkEncryptionToken=PreviousToken;FNetDelegates::OnReceivedNetworkEncryptionAck=PreviousAck;FNetDelegates::OnReceivedNetworkEncryptionFailure=PreviousFailure;
    return true;
}
#endif
