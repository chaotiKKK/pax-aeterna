#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxBuildingVisualsActor.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxGasHarvesterAnchorTest,"Pax.Campaign.Hologram.GasHarvesterAnchor",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxGasHarvesterAnchorTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.SystemCount=8;if (!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    const auto* Harvester=FPaxResearchCatalog::BuildingByKey("sb_bergbau_2");
    if (!TestNotNull(TEXT("Canonical gas-skimmer definition exists"),Harvester)) return false;
    // This fixture supplies a completed canonical building, solely to isolate its
    // presentation. Completion/payment/gates are separately tested through real commands.
    auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    int32 GasId=0;for (const auto& Planet:State.Planets) if (Planet.SystemId==1&&Planet.TypeId==2&&!Planet.bDestroyed) {GasId=Planet.Id;break;}
    if (!TestTrue(TEXT("The real generated home system contains a gas giant"),GasId>0)) return false;
    for (auto& Planet:State.Planets) if (Planet.Id==11) Planet.Buildings.push_back({Harvester->Id,1});
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);
    auto* Buildings=Map->GetBuildingVisuals();auto* Detail=Map->GetSystemDetail();
    if (!Buildings||!Detail) return false;
    Buildings->RefreshState();Buildings->RefreshAnimation();
    TestEqual(TEXT("The actual completed gas platform retains its system scope"),Buildings->GetRenderedCount(EPaxResearchBuildingScope::System),1);
    const uint64 StateHash=Session->GetCampaign()->StateHash();
    auto CheckAtmosphere=[&](const TCHAR* Label)
    {
        FTransform Platform,Gas;double GasRadius=0.;
        if (!TestTrue(TEXT("The completed platform exposes its real instance pose"),Buildings->GetBuildingWorldTransform(11,Harvester->Id,0,Platform))
            ||!Detail->GetPlanetSurfaceFrame(GasId,Gas,GasRadius)) return;
        const double Altitude=FVector::Dist(Platform.GetLocation(),Gas.GetLocation())-GasRadius;
        TestTrue(Label,Altitude>=35.&&Altitude<=180.);
    };
    CheckAtmosphere(TEXT("Gas harvesting geometry is above an actual gas atmosphere, not on a generic stellar orbit"));
    Session->AdvanceForTesting(3.);Buildings->RefreshAnimation();
    CheckAtmosphere(TEXT("The platform follows its moving gas giant while retaining atmospheric altitude"));
    Session->SetUserPaused(true);FTransform Before;Buildings->GetBuildingWorldTransform(11,Harvester->Id,0,Before);
    Session->AdvanceForTesting(5.);Buildings->RefreshAnimation();FTransform Paused;Buildings->GetBuildingWorldTransform(11,Harvester->Id,0,Paused);
    TestTrue(TEXT("Pausing freezes the real gas platform pose"),Before.Equals(Paused,.001));
    const uint64 PausedHash=Session->GetCampaign()->StateHash();Buildings->RefreshAnimation();
    TestEqual(TEXT("Changing visual anchors does not rewrite construction or research state"),Session->GetCampaign()->StateHash(),PausedHash);
    TestTrue(TEXT("The fixture actually advanced simulation before pausing"),StateHash!=PausedHash);
    for (auto& Planet:State.Planets) if (Planet.Id==GasId) Planet.bDestroyed=true;
    Session->OnCampaignChanged.Broadcast();Buildings->RefreshState();Buildings->RefreshAnimation();
    TestEqual(TEXT("A destroyed gas giant leaves no phantom atmospheric platform"),Buildings->GetRenderedCount(EPaxResearchBuildingScope::System),0);
    return true;
}
