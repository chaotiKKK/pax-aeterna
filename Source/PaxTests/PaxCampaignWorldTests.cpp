#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignWorldProjectionTest,"Pax.Campaign.World.Projection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignWorldProjectionTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();
    if(!World) {AddError(TEXT("World missing"));return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup; Setup.SystemCount=16;
    if(!Session->NewCampaign(Setup)) {AddError(TEXT("Campaign missing"));return false;}
    // Imported/saved authoritative data is deliberately different from the legacy formula.
    auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    State.Systems[0].Name="Rigel Test"; State.Planets[0].TypeId=2;
    APaxGalaxyMapActor* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount); Map->BindCampaign(Session.Get());
    TArray<UTextRenderComponent*> Labels; Map->GetComponents(Labels);
    TestEqual(TEXT("One label per authoritative system"),Labels.Num(),16);
    if(!Labels.IsEmpty()) TestEqual(TEXT("Star labels display the campaign name"),Labels[0]->Text.ToString(),FString(TEXT("Rigel Test")));
    Map->UpdateSystemDetail(1,12500.0f);
    APaxSystemDetailActor* Detail=Map->GetSystemDetail();
    if(!Detail) {AddError(TEXT("Detail missing"));return false;}
    TArray<UStaticMeshComponent*> Surfaces; Detail->GetComponents(Surfaces); TSet<int32> PlanetIds;
    UStaticMeshComponent* First=nullptr;
    for(UStaticMeshComponent* Surface:Surfaces)
    {
        if(!Surface->GetStaticMesh() || !Surface->GetName().StartsWith(TEXT("Planet"))) continue;
        const int32 PlanetId=Detail->GetPlanetIdForComponent(Surface); PlanetIds.Add(PlanetId);
        TestTrue(TEXT("Campaign planet surfaces support query selection only"),Surface->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
        TestTrue(TEXT("Campaign planet surfaces block visibility rays"),Surface->GetCollisionResponseToChannel(ECC_Visibility)==ECR_Block);
        if(PlanetId==11) First=Surface;
    }
    TestTrue(TEXT("Surface components resolve stable domain planet IDs"),PlanetIds.Num()==3 && PlanetIds.Contains(11) && PlanetIds.Contains(12) && PlanetIds.Contains(13));
    if(First)
    {
        TestTrue(TEXT("The visible mesh uses the actual campaign planet type"),First->GetStaticMesh()==UPaxAssetLibrary::LoadPlanetMesh(2));
        FHitResult Hit; FCollisionQueryParams Query; Query.bTraceComplex=true;
        const FVector Center=First->GetComponentLocation();
        TestTrue(TEXT("A real world ray selects the visible planet surface"),World->LineTraceSingleByChannel(Hit,
            Center+FVector(0,0,5000),Center-FVector(0,0,5000),ECC_Visibility,Query) && Hit.Component.Get()==First);
    }
    else AddError(TEXT("The first campaign planet has no selectable surface"));
    APaxSystemDetailActor* Legacy=World->SpawnActor<APaxSystemDetailActor>(); Legacy->BuildPlanets(1,FVector(300000,0,0));
    TArray<UStaticMeshComponent*> LegacyMeshes; Legacy->GetComponents(LegacyMeshes);
    for(UStaticMeshComponent* Mesh:LegacyMeshes)
        TestTrue(TEXT("Legacy demo detail remains nonblocking"),Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    UPaxSelectionComponent* Selection=NewObject<UPaxSelectionComponent>(Map); Selection->RegisterComponent(); Selection->Initialize(Map); Map->SetSelection(Selection);
    Selection->SelectAtWorldPosition(Map->FindStarPositionById(1));
    Setup.Seed=43; Setup.SystemCount=8; Session->NewCampaign(Setup);
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount); Map->BindCampaign(Session.Get());
    TestNull(TEXT("Replacing galaxy data removes stale planet detail"),Map->GetSystemDetail());
    TestEqual(TEXT("Replacing galaxy data clears the previous star selection"),Selection->GetSelectedSystemId(),-1);
    return true;
}
