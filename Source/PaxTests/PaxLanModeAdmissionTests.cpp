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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLanRequestedModeAdmission,"Pax.Survival.Runtime.LanRequestedModeAdmission",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLanRequestedModeAdmission::RunTest(const FString&)
{
    using namespace PaxLanRequestedMode;
    struct FCase
    {
        const TCHAR* ModeClass;
        EMode Hosted;
        EMode WrongMode;
        const TCHAR* MismatchReason;
    };
    const FCase Cases[]={
        {TEXT("/Script/PaxGame.PaxGalaxyGameMode"),EMode::Campaign,EMode::SectorSurvival,
            TEXT("Dieser Host spielt eine Kampagne.")},
        {TEXT("/Script/PaxGame.PaxSectorSurvivalGameMode"),EMode::SectorSurvival,EMode::Campaign,
            TEXT("Dieser Host spielt Sector Survival.")}
    };
    const FString Address(TEXT("127.0.0.1:7777"));
    for(const FCase& Case:Cases)
    {
        FPaxModeAdmissionWorld Host(Case.ModeClass);
        if(!TestNotNull(Case.ModeClass,Host.Mode))return false;
        const FString Untagged=GameLoginError(*Host.Mode,Address);
        TestEqual(TEXT("Matching menu tag preserves ordinary admission"),
            GameLoginError(*Host.Mode,ForJoin(Address,Case.Hosted)),Untagged);
        const FString WrongMode=GameLoginError(*Host.Mode,ForJoin(Address,Case.WrongMode));
        TestTrue(TEXT("Opposite menu tag rejected before player travel"),WrongMode.Contains(Case.MismatchReason));
        TestTrue(TEXT("Mode mismatch remains distinct from the CLI admission outcome"),WrongMode!=Untagged);
    }
    return true;
}
