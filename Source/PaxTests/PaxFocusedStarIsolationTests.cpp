#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "PaxSelection.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFocusedStarIsolationTest,"Pax.Campaign.Visual.FocusedStarIsolation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFocusedStarIsolationTest::RunTest(const FString&)
{
    auto* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.SystemCount=32;if(!Session->NewCampaign(Setup))return false;
    const int32 Focus=8;
    auto& Domain=*const_cast<FPaxCampaign*>(Session->GetCampaign());
    // Arrange the local observer, then let the real simulation discover the system.
    auto& Scout=const_cast<FPaxCampaignState&>(Domain.GetState()).Ships.front();
    Scout.SystemId=Focus;Scout.TransitTicks=0;
    Domain.AdvanceTicks(1);
    if(!TestTrue(TEXT("The local observer has discovered the focused system"),Domain.IsSystemDiscovered(0,Focus)))return false;
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Stars=Map->GetStarsComponent();const auto BeforeCollision=Stars->GetCollisionEnabled();
    const uint64 Before=Session->GetCampaign()->StateHash();
    Map->UpdateSystemDetail(Focus,12500);
    TestFalse(TEXT("The local system stage hides the galaxy-scale photospheres"),Stars->IsVisible());
    TestTrue(TEXT("Invisible remote stars cannot intercept local commands"),Stars->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    auto* Detail=Map->GetSystemDetail();if(!TestNotNull(TEXT("Focused system exists"),Detail))return false;
    auto* Surface=Detail->GetStellarSurface();
    if(TestNotNull(TEXT("The holotable has exactly one local queryable photosphere"),Surface))
    {
        TestEqual(TEXT("The local star reuses one bounded mesh instance"),Surface->GetInstanceCount(),1);
        TestEqual(TEXT("Local instance zero resolves to the actual system ID"),Map->GetSystemForStarComponent(Surface,0),Focus);
        FHitResult Hit;FCollisionQueryParams Query;Query.bTraceComplex=true;
        const FVector Star=Map->FindStarPositionById(Focus);
        TestTrue(TEXT("A real visibility ray selects the visible local sun"),World->LineTraceSingleByChannel(Hit,Star+FVector(0,0,5000),Star-FVector(0,0,5000),ECC_Visibility,Query)&&Hit.GetComponent()==Surface);
        auto* Selection=NewObject<UPaxSelectionComponent>(Map);Selection->RegisterComponent();Selection->Initialize(Map);
        TestTrue(TEXT("The existing real ray picker accepts the local photosphere"),Selection->SelectAtWorldRay(Star+FVector(0,0,5000),FVector(0,0,-1)));
        TestEqual(TEXT("The picker retains the actual focused system rather than assuming instance zero means Sol"),Selection->GetSelectedSystemId(),Focus);
    }
    TArray<UTextRenderComponent*> Labels;Map->GetComponents(Labels);int32 Visible=0;
    for(auto* Label:Labels)Visible+=Label->IsVisible()?1:0;
    TestEqual(TEXT("Local view keeps only its own stellar name"),Visible,1);
    Map->UpdateSystemDetail(0,999999);
    TestTrue(TEXT("Leaving focus restores all galaxy suns"),Stars->IsVisible());
    TestTrue(TEXT("Leaving focus restores the original collision mode"),Stars->GetCollisionEnabled()==BeforeCollision);
    TestEqual(TEXT("Local rendering never removes the galaxy's source instances"),Stars->GetInstanceCount(),32);
    Visible=0;for(auto* Label:Labels)Visible+=Label->IsVisible()?1:0;TestEqual(TEXT("Galaxy overview restores all stellar labels"),Visible,32);
    TestEqual(TEXT("Switching presentation cannot alter the campaign"),Session->GetCampaign()->StateHash(),Before);
    return true;
}
