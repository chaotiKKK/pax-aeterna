#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxShipVisualComponent.h"
#include "PaxVisualHotpathObserver.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
UStaticMeshComponent* FindHull(APaxCampaignVisualsActor* Actor,int32 ShipId)
{
    TArray<UPaxShipVisualComponent*> Assemblies; Actor->GetComponents(Assemblies);
    for(UPaxShipVisualComponent* Visual:Assemblies)
        if(Visual && !Visual->GetMeshes().IsEmpty() && Actor->GetShipIdForComponent(Visual->GetMeshes()[0])==ShipId) return Visual->GetMeshes()[0];
    return nullptr;
}
bool TraceHull(UWorld* World,UStaticMeshComponent* Hull)
{
    FHitResult Hit; FCollisionQueryParams Query;Query.bTraceComplex=true;
    const FVector Center=Hull->Bounds.Origin;
    return World->LineTraceSingleByChannel(Hit,Center+FVector(0,0,6000),Center-FVector(0,0,6000),ECC_Visibility,Query) && Hit.Component.Get()==Hull;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxVisualCollisionStabilityTest,"Pax.Campaign.Visual.CollisionStability",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxVisualCollisionStabilityTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap(); if(!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup; if(!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    APaxGalaxyMapActor* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    APaxCampaignVisualsActor* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session.Get(),Map);
    UStaticMeshComponent* Hull=FindHull(Visuals,1);
    if(!TestNotNull(TEXT("Actual own hull is indexed for picking"),Hull)) return false;
    TStrongObjectPtr<UPaxVisualHotpathObserver> Observer(NewObject<UPaxVisualHotpathObserver>());
    Hull->OnComponentCollisionSettingsChangedEvent.AddDynamic(Observer.Get(),&UPaxVisualHotpathObserver::OnCollisionSettingsChanged);
    Visuals->RefreshState();Visuals->RefreshState();Visuals->RefreshState();
    TestEqual(TEXT("Unchanged visual refresh emits no collision-setting changes"),Observer->Changes,0);
    Hull->OnComponentCollisionSettingsChangedEvent.RemoveDynamic(Observer.Get(),&UPaxVisualHotpathObserver::OnCollisionSettingsChanged);
    TestTrue(TEXT("An actual visibility ray still picks the unchanged hull"),TraceHull(World,Hull));

    // A paid refit replaces the component; unchanged displayed length must not
    // suppress setup of that new hull or its selection query.
    FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Research;C.DefinitionId=1;
    if(!TestTrue(TEXT("Industry starts through the real facade"),Session->SubmitCommand(C))) return false;
    Session->AdvanceForTesting(3.0);
    C={};C.Kind=EPaxCampaignCommandKind::Building;C.PlanetId=11;C.DefinitionId=5;
    if(!TestTrue(TEXT("The actual shipyard is paid for"),Session->SubmitCommand(C))) return false;
    Session->AdvanceForTesting(6.0);
    C={};C.Kind=EPaxCampaignCommandKind::Design;C.DesignId=1;C.Name="Query refit";C.HullId=2;C.CoreId=6;C.ModuleIds={1};
    if(!TestTrue(TEXT("An immutable refit revision is created"),Session->SubmitCommand(C))) return false;
    C={};C.Kind=EPaxCampaignCommandKind::Refit;C.PlanetId=11;C.ShipId=1;C.DesignId=1;C.Revision=2;
    if(!TestTrue(TEXT("The real ship refit is paid and queued"),Session->SubmitCommand(C))) return false;
    Session->AdvanceForTesting(5.0);Visuals->RefreshState();
    UStaticMeshComponent* NewHull=FindHull(Visuals,1);
    if(!TestNotNull(TEXT("Refitted hull is indexed again"),NewHull)) return false;
    TestTrue(TEXT("A completed refit replaces the old assembly"),NewHull!=Hull);
    TestTrue(TEXT("New hull remains query-only and blocks selection rays"),NewHull->GetCollisionEnabled()==ECollisionEnabled::QueryOnly
        && NewHull->GetCollisionResponseToChannel(ECC_Visibility)==ECR_Block && NewHull->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore
        && TraceHull(World,NewHull));

    // Create a genuine battle in the remote system so the home Ark is filtered
    // out, then return to the galaxy and verify query/lookup restoration.
    UStaticMeshComponent* HomeArk=FindHull(Visuals,2);
    if(!TestNotNull(TEXT("Home Ark is available before battle filtering"),HomeArk)) return false;
    C={};C.Kind=EPaxCampaignCommandKind::Move;C.ShipId=1;C.DestinationSystemId=Setup.SystemCount;
    if(!Session->SubmitCommand(C)) return false;
    for(int32 Tick=0;Tick<2000 && Session->GetCampaign()->GetState().Battles.empty();++Tick) Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
    if(!TestFalse(TEXT("A real battle is present for visibility filtering"),Session->GetCampaign()->GetState().Battles.empty())) return false;
    Visuals->SetBattleView(Session->GetCampaign()->GetState().Battles.back().Id);
    const uint64 CameraHash=Session->GetCampaign()->StateHash();
    const double CameraDistance=Visuals->GetBattleCamera()->GetRelativeLocation().Size();
    Visuals->ZoomBattle(1.f);
    TestTrue(TEXT("The actual live battle camera responds to wheel zoom"),Visuals->GetBattleCamera()->GetRelativeLocation().Size()<CameraDistance);
    Visuals->ZoomBattle(100.f);
    TestTrue(TEXT("Battle zoom clamps exactly at the specified 4x limit"),
        FMath::IsNearlyEqual(Visuals->GetBattleZoomScale(), APaxCampaignVisualsActor::MaxBattleZoomScale, .001f)
        && FMath::IsNearlyEqual(Visuals->GetBattleCamera()->GetRelativeLocation().Size(),
            Visuals->GetBattleDistance(), .01));
    const FRotator CameraRotation=Visuals->GetBattleCamera()->GetComponentRotation();Visuals->OrbitBattle(25.f,10.f);
    TestFalse(TEXT("Alt-drag rotates the actual battle camera"),Visuals->GetBattleCamera()->GetComponentRotation().Equals(CameraRotation,.01));
    const FVector CameraPosition=Visuals->GetBattleCamera()->GetComponentLocation();Visuals->PanBattle(100.f,0);
    TestFalse(TEXT("Middle-drag pans the actual battle camera"),Visuals->GetBattleCamera()->GetComponentLocation().Equals(CameraPosition,.01));
    TestEqual(TEXT("Camera inspection never changes simulation state"),Session->GetCampaign()->StateHash(),CameraHash);
    TestTrue(TEXT("Hidden nonparticipant cannot block a selection ray"),HomeArk->GetCollisionEnabled()==ECollisionEnabled::NoCollision
        && Visuals->GetShipIdForComponent(HomeArk)==0 && !TraceHull(World,HomeArk));
    Visuals->SetBattleView(0);
    TestTrue(TEXT("Returning restores the same live Ark and real ray lookup"),FindHull(Visuals,2)==HomeArk
        && HomeArk->GetCollisionEnabled()==ECollisionEnabled::QueryOnly && HomeArk->GetCollisionResponseToChannel(ECC_Visibility)==ECR_Block
        && TraceHull(World,HomeArk));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxVisualBoundsLifecycleTest,"Pax.Campaign.Visual.BoundsLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxVisualBoundsLifecycleTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World) return false;
    AActor* Owner=World->SpawnActor<AActor>();
    UPaxShipVisualComponent* Visual=NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);Owner->SetRootComponent(Visual);Visual->RegisterComponent();
    const FLinearColor Accent(.1f,.7f,1.f);
    if(!TestTrue(TEXT("Initial corvette assembles"),Visual->SetDesign(2,6,{1},Accent))) return false;
    const FBox Corvette=Visual->GetLocalVisualBounds();Visual->SetDisplayLength(1400.f);
    TestTrue(TEXT("Display scaling preserves the raw assembly bounds"),Visual->GetLocalVisualBounds().Min.Equals(Corvette.Min,.001)
        && Visual->GetLocalVisualBounds().Max.Equals(Corvette.Max,.001));
    TestTrue(TEXT("The actual displayed corvette is the requested length"),FMath::IsNearlyEqual(Corvette.GetSize().X*Visual->GetRelativeScale3D().X,1400.,.01));
    Visual->SetRelativeScale3D(FVector(17.));Visual->SetDisplayLength(1400.f);
    TestTrue(TEXT("The same requested length repairs an externally changed scale"),FMath::IsNearlyEqual(Corvette.GetSize().X*Visual->GetRelativeScale3D().X,1400.,.01));
    TestFalse(TEXT("A rejected replacement preserves the valid design"),Visual->SetDesign(2,6,{9999},Accent));
    TestTrue(TEXT("Rejected design retains its previous bounds"),Visual->GetLocalVisualBounds().Min.Equals(Corvette.Min,.001)
        && Visual->GetLocalVisualBounds().Max.Equals(Corvette.Max,.001));
    if(!TestTrue(TEXT("A complete flagship replaces the design"),Visual->SetDesign(5,11,{7,1,2,3,4,5,8,9},Accent))) return false;
    const FBox Flagship=Visual->GetLocalVisualBounds();
    TestTrue(TEXT("A different hull changes actual local geometry bounds"),Flagship.IsValid && !Flagship.GetSize().Equals(Corvette.GetSize(),1.));
    Visual->SetDisplayLength(1400.f);
    TestTrue(TEXT("Unchanged requested length is reapplied to the new hull"),FMath::IsNearlyEqual(Flagship.GetSize().X*Visual->GetRelativeScale3D().X,1400.,.01));
    Visual->Clear();TestFalse(TEXT("Clear discards all previous geometry bounds"),Visual->GetLocalVisualBounds().IsValid!=0);
    if(!Visual->SetDesign(2,6,{1},Accent)) return false;Visual->SetDisplayLength(1400.f);
    TestTrue(TEXT("A rebuild after Clear returns the original correctly scaled geometry"),Visual->GetLocalVisualBounds().GetSize().Equals(Corvette.GetSize(),.001)
        && FMath::IsNearlyEqual(Corvette.GetSize().X*Visual->GetRelativeScale3D().X,1400.,.01));
    return true;
}
