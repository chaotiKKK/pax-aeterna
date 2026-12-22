#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/OnlineReplStructs.h"
#include "PaxLanRequestedMode.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
class FPaxModeAdmissionWorld
{
public:
    explicit FPaxModeAdmissionWorld(const TCHAR* ModeClass)
    {
        // PreLogin exercises the real game mode without rendering a scene.
        const UWorld::InitializationValues Init=UWorld::InitializationValues().AllowAudioPlayback(false)
            .InitializeScenes(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
        World.Reset(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
        if(!World.IsValid())return;
        Instance.Reset(NewObject<UGameInstance>());
        World->SetGameInstance(Instance.Get());
        FURL URL;
        URL.AddOption(*FString::Printf(TEXT("game=%s"),ModeClass));
        if(!World->SetGameMode(URL))return;
        World->InitializeActorsForPlay(URL);
        Mode=World->GetAuthGameMode();
    }

    ~FPaxModeAdmissionWorld()
    {
        if(World.IsValid())World->DestroyWorld(false);
    }

    AGameModeBase* Mode=nullptr;

private:
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UWorld> World;
};

FString GameLoginError(AGameModeBase& Mode,const FString& TravelAddress)
{
    const FURL Travel(nullptr,*TravelAddress,TRAVEL_Absolute);
    FString Options;
    for(const FString& Option:Travel.Op)Options+=TEXT("?")+Option;
    FString Error;
    Mode.PreLogin(Options,TEXT("127.0.0.1"),FUniqueNetIdRepl(),Error);
    return Error;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLanRequestedModeAdmission,"Pax.Campaign.Runtime.LanRequestedModeAdmission",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLanRequestedModeAdmission::RunTest(const FString&)
{
    using namespace PaxLanRequestedMode;
    const FString Address(TEXT("127.0.0.1:7777"));
    TestEqual(TEXT("Campaign join tag names the campaign mode"),
        ForJoin(Address,EMode::Campaign),FString(TEXT("127.0.0.1:7777?PaxRequestedMode=Campaign")));
    FPaxModeAdmissionWorld Host(TEXT("/Script/PaxGame.PaxGalaxyGameMode"));
    if(!TestNotNull(TEXT("Campaign game mode"),Host.Mode))return false;
    const FString Untagged=GameLoginError(*Host.Mode,Address);
    TestEqual(TEXT("Campaign menu tag preserves ordinary admission"),
        GameLoginError(*Host.Mode,ForJoin(Address,EMode::Campaign)),Untagged);
    return true;
}
