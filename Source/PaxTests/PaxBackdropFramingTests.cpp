#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PaxRenderPipeline.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAstronomicalBackdropTest,"Pax.Render.AstronomicalBackdrop",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxAstronomicalBackdropTest::RunTest(const FString&)
{
    const UWorld::InitializationValues Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
    if (!TestNotNull(TEXT("Backdrop framing test world"),World.Get())) {return false;}
    auto* Pipeline=APaxRenderPipelineActor::SpawnFor(World.Get());
    if (!TestNotNull(TEXT("Actual space backdrop actor"),Pipeline)) {World->DestroyWorld(false);return false;}
    TArray<UInstancedStaticMeshComponent*> Pools;Pipeline->GetComponents(Pools);int32 Before=0;
    for (auto* Pool:Pools) {Before+=Pool->GetInstanceCount();}
    const FVector Focus(640000.,-120000.,0.);Pipeline->FrameBackdrop(Focus,1320000.);
    TestTrue(TEXT("Only distant decoration follows the camera focus"),Pipeline->GetActorLocation().Equals(Focus));
    TestTrue(TEXT("Physical system view maintains the distant starfield's apparent density"),Pipeline->GetActorScale3D().Equals(FVector(12.)));
    int32 After=0;for (auto* Pool:Pools) {After+=Pool->GetInstanceCount();}
    TestEqual(TEXT("Zoom does not allocate more backdrop stars"),After,Before);
    TestFalse(TEXT("Backdrop framing needs no actor tick"),Pipeline->PrimaryActorTick.bCanEverTick);
    Pipeline->FrameBackdrop(FVector::ZeroVector,110000.);
    TestTrue(TEXT("Galaxy/legacy view restores original backdrop coordinates and scale"),Pipeline->GetActorLocation().IsNearlyZero()&&Pipeline->GetActorScale3D().Equals(FVector::OneVector));
    World->DestroyWorld(false);return true;
}
