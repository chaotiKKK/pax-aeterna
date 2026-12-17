#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloShipPlaneTest,"Pax.Campaign.Hologram.ShipOrbitalPlane",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHoloShipPlaneTest::RunTest(const FString&)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;if(!Session->NewCampaign(Setup))return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session.Get(),Map);
    const int32 ShipId=Session->GetCampaign()->GetState().Ships[0].Id;
    FPaxCampaignCommand Navigate;Navigate.Kind=EPaxCampaignCommandKind::Navigate;Navigate.ShipId=ShipId;Navigate.X=2500;Navigate.Y=-1100;
    if(!TestTrue(TEXT("An actual researched starter ship accepts a waypoint"),Session->SubmitCommand(Navigate)))return false;
    Visuals->RefreshState();Visuals->SetSelectedShips({ShipId});
    const uint64 Before=Session->GetCampaign()->StateHash();FVector Position,Goal;
    TestTrue(TEXT("The full live assembly exposes its actual position"),Visuals->GetShipWorldPosition(ShipId,Position));
    TestTrue(TEXT("Expanded fleets lie near their planetary orbit plane"),FMath::IsNearlyEqual((Position-Map->FindStarPositionById(1)).Z,240.,.01));
    TestTrue(TEXT("A real order exposes its rendered destination"),Visuals->GetShipDestinationWorldPosition(ShipId,Goal));
    TestTrue(TEXT("Waypoint and ship use the same orbital height"),FMath::IsNearlyEqual(Goal.Z,Position.Z,.01));
    Visuals->SetMovementVectorsVisible(false);Visuals->RefreshState();
    TArray<UInstancedStaticMeshComponent*> Batches;Visuals->GetComponents(Batches);
    bool Found=false;for(auto* Batch:Batches)if(Batch->GetFName()==FName(TEXT("ActualOrderMarkers")))
    {Found=true;TestFalse(TEXT("Hidden movement vectors stay hidden through a live refresh"),Batch->IsVisible());}
    TestTrue(TEXT("The actual movement-vector batch was inspected"),Found);
    Visuals->SetMovementVectorsVisible(true);Visuals->RefreshState();
    TestEqual(TEXT("Tactical filters and world framing never alter the saved order"),Session->GetCampaign()->StateHash(),Before);
    FPaxCampaignCommand Defend;Defend.Kind=EPaxCampaignCommandKind::DefendOrbit;Defend.ShipIds={ShipId};Defend.PlanetId=11;
    if (!TestTrue(TEXT("The real fleet rules accept a defensive planetary orbit"),Session->SubmitCommand(Defend))) {return false;}
    bool SawInnerPass=false,SolarSafe=true,PreservedXY=true;
    for (int32 Step=0;Step<1500;++Step)
    {
        Session->AdvanceForTesting(FPaxCampaign::TickSeconds);Visuals->RefreshState();Visuals->GetShipWorldPosition(ShipId,Position);
        const FVector Local=Position-Map->FindStarPositionById(1);
        const auto Actual=Session->GetCampaign()->GetShipLocalPosition(ShipId);
        PreservedXY &= FMath::IsNearlyEqual(Local.X,Actual.X,.01)&&FMath::IsNearlyEqual(Local.Y,Actual.Y,.01);
        SawInnerPass |= Local.SizeSquared2D()<1000.*1000.;
        SolarSafe &= Local.Size()>=1099.99;
    }
    TestTrue(TEXT("The actual defense orbit includes a close stellar passage"),SawInnerPass);
    TestTrue(TEXT("Even close defensive passages remain outside the sun and ship clearance"),SolarSafe);
    TestTrue(TEXT("Solar clearance changes presentation height without shifting authoritative XY"),PreservedXY);
    FPaxCampaignSetup Legacy;if(!Session->NewCampaign(Legacy))return false;Map->BindCampaign(Session.Get());Visuals->BindCampaign(Session.Get(),Map);
    Visuals->GetShipWorldPosition(Session->GetCampaign()->GetState().Ships[0].Id,Position);
    TestTrue(TEXT("Legacy scenes keep their established flight plane"),FMath::IsNearlyEqual((Position-Map->FindStarPositionById(1)).Z,1400.,.01));
    return true;
}
