#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "PaxSystemNavigationActor.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemTransitionNodesTest, "Pax.Campaign.Navigation.VisibleGraphNeighbors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSystemTransitionNodesTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    if (!Session->NewCampaign(Setup)) { return false; }
    APaxGalaxyMapActor* Map = World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount); Map->BindCampaign(Session.Get());
    Map->UpdateSystemDetail(1, 12500.f);
    TSet<int32> Expected;
    for (const FSimRoute& Route : FGalaxyGenerator::GenerateRoutes(FGalaxyGenerator::Generate(Setup.Seed, Setup.SystemCount)))
    {
        if (Route.FromSystemId == 1) { Expected.Add(Route.ToSystemId); }
        if (Route.ToSystemId == 1) { Expected.Add(Route.FromSystemId); }
    }
    TArray<AActor*> Attached; Map->GetAttachedActors(Attached);
    int32 Nodes = 0, Labels = 0;
    AActor* Navigation = nullptr;
    for (AActor* Actor : Attached)
    {
        if (!Actor || !Actor->ActorHasTag(TEXT("Pax.SystemNavigation"))) { continue; }
        Navigation = Actor;
        TArray<UStaticMeshComponent*> Meshes; Actor->GetComponents(Meshes);
        for (UStaticMeshComponent* Mesh : Meshes)
        {
            if (!Mesh->ComponentHasTag(TEXT("Pax.TransitionNode"))) { continue; }
            ++Nodes;
            TestTrue(TEXT("Visible transition nodes support query-only selection"), Mesh->IsVisible()
                && Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryOnly
                && Mesh->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block);
        }
        TArray<UTextRenderComponent*> Text; Actor->GetComponents(Text);
        for (UTextRenderComponent* Label : Text)
        {
            if (!Label->Text.IsEmpty()) { ++Labels; }
        }
    }
    TestTrue(TEXT("Focused campaign system has a visible navigation actor"), Navigation != nullptr);
    TestEqual(TEXT("Exactly the generated graph neighbors receive transition nodes"), Nodes, Expected.Num());
    TestEqual(TEXT("Each transition node identifies its named destination and direction"), Labels, Expected.Num());
    if (APaxSystemNavigationActor* Nav=Map->GetSystemNavigation())
    {
        TArray<UStaticMeshComponent*> Meshes; Nav->GetComponents(Meshes);
        for (UStaticMeshComponent* Mesh:Meshes)
        {
            if (!Mesh->ComponentHasTag(TEXT("Pax.TransitionNode"))) { continue; }
            const int32 Target=Map->GetLinkedSystemForComponent(Mesh);
            TestTrue(TEXT("Every hit component maps to a real graph neighbor"),Expected.Contains(Target));
            FHitResult Hit; FCollisionQueryParams Query; Query.bTraceComplex=true;
            const FVector Position=Mesh->GetComponentLocation();
            TestTrue(TEXT("An actual visibility ray hits the visible transition button"),World->LineTraceSingleByChannel(Hit,
                Position+FVector(0,0,2000),Position-FVector(0,0,2000),ECC_Visibility,Query) && Hit.Component.Get()==Mesh);
        }
        Map->UpdateSystemDetail(1,12500.f);
        TestTrue(TEXT("Repeated focus retains the bounded node actor"),Map->GetSystemNavigation()==Nav);
    }
    Map->UpdateSystemDetail(-1, BIG_NUMBER);
    TestTrue(TEXT("Leaving focus removes or hides transition nodes"), !IsValid(Navigation) || Navigation->IsHidden());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSystemAnimationClockTest, "Pax.Campaign.Navigation.DeterministicSystemMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSystemAnimationClockTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    if (!Session->NewCampaign(Setup)) { return false; }
    const uint64 InitialHash = Session->GetCampaign()->StateHash();
    APaxSystemDetailActor* Detail = World->SpawnActor<APaxSystemDetailActor>();
    Detail->BindCampaign(Session.Get());
    Detail->BuildPlanets(1, FVector(30000, 10000, 0));
    const FVector Initial = Detail->GetPlanetPositions()[0];
    TestEqual(TEXT("Building a system view does not mutate the domain"), Session->GetCampaign()->StateHash(), InitialHash);
    Session->AdvanceForTesting(8.0);
    const uint64 AdvancedHash = Session->GetCampaign()->StateHash();
    Detail->BuildPlanets(1, FVector(30000, 10000, 0));
    const FVector Advanced = Detail->GetPlanetPositions()[0];
    TestTrue(TEXT("Campaign time visibly advances orbital positions, including a freshly reconstructed view"), FVector::Dist(Initial, Advanced) > 25.0);
    TestEqual(TEXT("Animating/reconstructing view cannot advance the simulation"), Session->GetCampaign()->StateHash(), AdvancedHash);
    Session->SetUserPaused(true); Session->AdvanceForTesting(20.0);
    Detail->BuildPlanets(1, FVector(30000, 10000, 0));
    TestTrue(TEXT("Paused wall time leaves deterministic orbital pose unchanged"), Detail->GetPlanetPositions()[0].Equals(Advanced, .001));
    Session->SetSaveDirectoryForTesting(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade/SystemMotionTests")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    if (!TestTrue(TEXT("Isolated animated campaign saves"),Session->SaveSlot(1))) { return false; }
    Session->SetUserPaused(false); Session->AdvanceForTesting(4.0);
    if (!TestTrue(TEXT("Animated campaign reloads"),Session->LoadSlot(1))) { return false; }
    Detail->BuildPlanets(1,FVector(30000,10000,0));
    TestTrue(TEXT("Save/load reconstructs the same absolute orbit pose"),Detail->GetPlanetPositions()[0].Equals(Advanced,.001));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignOrderMarkersTest,"Pax.Campaign.Navigation.ActualOrderProjection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignOrderMarkersTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap(); if (!World) { return false; }
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup; if (!Session->NewCampaign(Setup)) { return false; }
    APaxGalaxyMapActor* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount); Map->BindCampaign(Session.Get());
    APaxCampaignVisualsActor* Visuals=World->SpawnActor<APaxCampaignVisualsActor>(); Visuals->BindCampaign(Session.Get(),Map);
    const FPaxCampaignShip& Ship=Session->GetCampaign()->GetState().Ships[0]; const int32 ShipId=Ship.Id;
    FPaxCampaignCommand Command; Command.Kind=EPaxCampaignCommandKind::Navigate;
    Command.ShipId=ShipId; Command.X=2500; Command.Y=-1100;
    if (!TestTrue(TEXT("A real own-ship point order is accepted"),Session->SubmitCommand(Command))) { return false; }
    Visuals->RefreshState(); Visuals->SetSelectedShips({ShipId,ShipId,3,0});
    TestEqual(TEXT("Duplicate/enemy IDs cannot create selection extras"),Visuals->GetSelectionMarkerCount(),1);
    TestEqual(TEXT("Actual navigation order has one destination marker"),Visuals->GetDestinationMarkerCount(),1);
    FVector Initial,Goal; FBox Bounds;
    TestTrue(TEXT("Visible assembly exposes an actual world position"),Visuals->GetShipWorldPosition(ShipId,Initial));
    TestTrue(TEXT("Marquee bounds include the complete visible assembly"),Visuals->GetShipWorldBounds(ShipId,Bounds) && Bounds.IsInsideOrOn(Initial));
    TestTrue(TEXT("Marker follows saved local point, not an invented display offset"),Visuals->GetShipDestinationWorldPosition(ShipId,Goal)
        && Goal.Equals(Map->FindStarPositionById(Ship.SystemId)+FVector(2500,-1100,1400),.001));
    Session->AdvanceForTesting(.5); Visuals->RefreshState(); FVector Moved;
    Visuals->GetShipWorldPosition(ShipId,Moved);
    TestTrue(TEXT("World ship visibly moves for the actual local navigation command"),FVector::Dist(Initial,Moved)>.1);
    Session->SetUserPaused(true); Session->AdvanceForTesting(20.); Visuals->RefreshState(); FVector Paused;
    Visuals->GetShipWorldPosition(ShipId,Paused);
    TestTrue(TEXT("Pause freezes actual local ship motion and its markers"),Paused.Equals(Moved,.001));
    Visuals->SetSelectedShips({});
    TestEqual(TEXT("Clearing selection removes selection geometry"),Visuals->GetSelectionMarkerCount(),0);
    TestEqual(TEXT("Clearing selection removes order markers"),Visuals->GetDestinationMarkerCount(),0);
    return true;
}
