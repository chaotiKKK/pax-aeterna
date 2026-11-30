#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignFogVisualTest,"Pax.Campaign.Intelligence.GalaxyPresentation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignFogVisualTest::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();
    if(!World){AddError(TEXT("World missing"));return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.Seed=8217;Setup.SystemCount=8;
    if(!TestTrue(TEXT("New campaign starts"),Session->NewCampaign(Setup)))return false;
    APaxGalaxyMapActor* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());

    TArray<UTextRenderComponent*> Labels;Map->GetComponents(Labels);
    int32 UnknownLabels=0;bool bHomeNameVisible=false;
    for(const auto* Label:Labels)
    {
        if(!Label)continue;
        UnknownLabels+=Label->Text.ToString()==TEXT("UNERFORSCHT")?1:0;
        bHomeNameVisible|=Label->Text.ToString()==TEXT("Sol");
    }
    TestTrue(TEXT("The home system name stays visible"),bHomeNameVisible);
    TestTrue(TEXT("Unexplored star names are replaced by the fog label"),UnknownLabels>=6);

    const int32 HomeIndex=Map->GetStarSystemIds().IndexOfByKey(1);
    const int32 UnknownIndex=Map->GetStarSystemIds().IndexOfByKey(4);
    FTransform HomeTransform,UnknownTransform;
    TestTrue(TEXT("Home star instance exists"),Map->GetStarsComponent()->GetInstanceTransform(HomeIndex,HomeTransform,false));
    TestTrue(TEXT("Unexplored star instance exists"),Map->GetStarsComponent()->GetInstanceTransform(UnknownIndex,UnknownTransform,false));
    TestTrue(TEXT("Unknown stars are visually subdued"),
        UnknownTransform.GetScale3D().GetMax()<HomeTransform.GetScale3D().GetMax()*.4);

    const auto& Routes=Map->GetRouteSplineMeshes();
    int32 VisibleRoutes=0;
    for(USplineMeshComponent* Route:Routes)if(IsValid(Route)&&Route->IsVisible())++VisibleRoutes;
    TestTrue(TEXT("Frontier routes from owned knowledge remain usable"),VisibleRoutes>0);
    TestTrue(TEXT("Routes deep inside unexplored space are hidden"),VisibleRoutes<Routes.Num());

    Map->UpdateSystemDetail(8,0.f);
    TestNull(TEXT("The AI home cannot be inspected before discovery"),Map->GetSystemDetail());
    Map->UpdateSystemDetail(1,0.f);
    TestNotNull(TEXT("The discovered home can still open its detailed system view"),Map->GetSystemDetail());

    const FPaxCampaign* Domain=Session->GetCampaign();
    int32 AiHomeSystem=0;
    for(const auto& Planet:Domain->GetState().Planets)
        if(Planet.OwnerEmpireId==1&&Planet.SystemId!=1){AiHomeSystem=Planet.SystemId;break;}
    if(!TestTrue(TEXT("The CPU has a separate starting colony"),AiHomeSystem>0))return false;
    TestTrue(TEXT("The CPU discovers its own home system"),Domain->IsSystemDiscovered(1,AiHomeSystem));
    TestFalse(TEXT("The player does not inherit the CPU's home intelligence"),Domain->IsSystemDiscovered(0,AiHomeSystem));
    Map->SetObserverEmpireId(1);
    const int32 AiHomeIndex=Map->GetStarSystemIds().IndexOfByKey(AiHomeSystem);
    TestTrue(TEXT("CPU perspective reveals its own home label"),Labels.IsValidIndex(AiHomeIndex)
        &&Labels[AiHomeIndex]->Text.ToString()!=TEXT("UNERFORSCHT"));
    Map->SetObserverEmpireId(0);
    TestEqual(TEXT("Returning to player perspective restores its fog label"),Labels[AiHomeIndex]->Text.ToString(),FString(TEXT("UNERFORSCHT")));
    return true;
}
