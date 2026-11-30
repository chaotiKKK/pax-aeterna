#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxFleetGlyphsActor.h"
#include "PaxGalaxyMapActor.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetWorldGlyphTest,"Pax.Campaign.Fleets.WorldGlyphs",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFleetWorldGlyphTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;if (!Session->NewCampaign(Setup)) {return false;}
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    TArray<int32> OwnShips;int32 HomeSystem=0;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {if (Ship.OwnerEmpireId==0&&Ship.Hull>0) {OwnShips.Add(Ship.Id);HomeSystem=Ship.SystemId;}}
    OwnShips.Sort();if (!TestTrue(TEXT("A real two-ship cohort exists"),OwnShips.Num()>=2)) {return false;}
    FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::FleetAssign;Command.DefinitionId=4;
    for (int32 Id:OwnShips) {Command.ShipIds.push_back(Id);}
    if (!TestTrue(TEXT("Real fleet four is assigned through authority"),Session->SubmitCommand(Command))) {return false;}
    FPaxCampaignCommand EnemyGroup;EnemyGroup.Kind=EPaxCampaignCommandKind::FleetAssign;EnemyGroup.EmpireId=1;EnemyGroup.DefinitionId=7;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships) {if (Ship.OwnerEmpireId==1&&Ship.Hull>0) {EnemyGroup.ShipIds.push_back(Ship.Id);}}
    if (!TestTrue(TEXT("The host assigns an actual enemy fleet"),Session->ApplyAuthorityCommand(EnemyGroup,1).Ok())) {return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Glyphs=World->SpawnActor<APaxFleetGlyphsActor>();Glyphs->BindCampaign(Session.Get(),Map);Glyphs->SetOverviewVisible(true);Glyphs->RefreshState();
    const uint64 Hash=Session->GetCampaign()->StateHash();
    TestEqual(TEXT("Two real fleets at their locations become two overview badges"),Glyphs->GetGlyphCount(),2);
    TArray<UStaticMeshComponent*> Meshes;Glyphs->GetComponents(Meshes);UStaticMeshComponent* Pick=nullptr;UStaticMeshComponent* EnemyPick=nullptr;
    for (auto* Mesh:Meshes)
    {
        int32 FleetNumber=0,TargetId=0;TArray<int32> Members;
        if (Glyphs->ResolveFleetHit(Mesh,FleetNumber,Members)) {Pick=Mesh;}
        if (Glyphs->ResolveFleetTarget(Mesh,TargetId)) {EnemyPick=Mesh;}
    }
    if (!TestNotNull(TEXT("Own fleet badge is an actual pickable component"),Pick)) {return false;}
    int32 Number=0;TArray<int32> Selected;
    TestTrue(TEXT("Badge hit resolves the assigned fleet number"),Glyphs->ResolveFleetHit(Pick,Number,Selected)&&Number==4);
    TestTrue(TEXT("Badge selects precisely the living own members at this location"),Selected==OwnShips);
    if (TestNotNull(TEXT("Enemy fleet has an actual attackable badge"),EnemyPick))
    {
        int32 Representative=0;TArray<int32> ForeignSelection;
        TestTrue(TEXT("Enemy target resolution returns a living hostile cohort member"),Glyphs->ResolveFleetTarget(EnemyPick,Representative)
            &&Session->GetCampaign()->FindShip(Representative)&&Session->GetCampaign()->FindShip(Representative)->OwnerEmpireId==1&&Session->GetCampaign()->FindShip(Representative)->Hull>0);
        TestFalse(TEXT("An enemy badge never becomes a selection of own ships"),Glyphs->ResolveFleetHit(EnemyPick,Number,ForeignSelection));
        TestTrue(TEXT("Enemy badge supports visibility queries"),EnemyPick->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
    }
    FHitResult Hit;FCollisionQueryParams Query;Query.bTraceComplex=true;
    const FVector Location=Pick->GetComponentLocation();
    TestTrue(TEXT("A real visibility ray hits the displayed fleet badge"),World->LineTraceSingleByChannel(Hit,Location+FVector(0,0,2000),Location-FVector(0,0,2000),ECC_Visibility,Query)&&Hit.Component.Get()==Pick);
    FVector Reported;TestTrue(TEXT("Fleet location comes from the actual component"),Glyphs->GetGlyphWorldLocation(0,4,HomeSystem,Reported)&&Reported.Equals(Location,.01));
    Glyphs->RefreshState();TestEqual(TEXT("World glyph projection never mutates fleet state"),Session->GetCampaign()->StateHash(),Hash);
    Glyphs->SetOverviewVisible(false);
    TestEqual(TEXT("System/battle presentation suppresses overview badges"),Glyphs->GetGlyphCount(),0);
    TestTrue(TEXT("Suppressed badges cannot intercept orders"),Pick->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&!Glyphs->ResolveFleetHit(Pick,Number,Selected));
    Glyphs->SetOverviewVisible(true);Glyphs->RefreshState();
    TestTrue(TEXT("Returning to overview reuses the same badge component"),Glyphs->ResolveFleetHit(Pick,Number,Selected));
    Session->NewCampaign(Setup);Glyphs->RefreshState();
    TestEqual(TEXT("Same-seed replacement removes obsolete saved-group badges"),Glyphs->GetGlyphCount(),0);
    TestFalse(TEXT("An old component cannot select new-session ships"),Glyphs->ResolveFleetHit(Pick,Number,Selected));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxIndividualOverviewShipTest,"Pax.Campaign.Fleets.IndividualOverviewShips",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxIndividualOverviewShipTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;
    Setup.PhysicalWorldVersion=1;
    Setup.CombatFeedbackVersion=1;
    Setup.ResearchPacingVersion=1;
    if (!Session->NewCampaign(Setup)) {return false;}

    TArray<int32> OwnShips;
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
    {
        if (Ship.Hull>0&&Ship.OwnerEmpireId==Session->GetPlayerEmpireId()) {OwnShips.Add(Ship.Id);}
    }
    if (!TestTrue(TEXT("The starting fleet has at least two individual ships"),OwnShips.Num()>=2)) {return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    auto* Glyphs=World->SpawnActor<APaxFleetGlyphsActor>();
    Glyphs->BindCampaign(Session.Get(),Map);
    Glyphs->SetOverviewVisible(true);
    Glyphs->RefreshState();
    TestEqual(TEXT("Every ungrouped own ship has one overview marker"),Glyphs->GetGlyphCount(),OwnShips.Num());

    TArray<UStaticMeshComponent*> Components;
    Glyphs->GetComponents(Components);
    TSet<int32> PickedIds;
    const UStaticMeshComponent* FirstMarker=nullptr;
    const UStaticMeshComponent* SecondMarker=nullptr;
    for (const auto* Component:Components)
    {
        int32 Group=0;
        TArray<int32> Ids;
        if (Glyphs->ResolveFleetHit(Component,Group,Ids))
        {
            TestEqual(TEXT("An individual marker has no control-group number"),Group,0);
            if (TestEqual(TEXT("The marker selects exactly one ship"),Ids.Num(),1))
            {
                PickedIds.Add(Ids[0]);
                if (Ids[0]==OwnShips[0]) {FirstMarker=Component;}
                if (Ids[0]==OwnShips[1]) {SecondMarker=Component;}
            }
            const FVector Position=Component->GetComponentLocation();
            FHitResult Hit;
            TestTrue(TEXT("A visibility ray hits this specific ship marker"),
                World->LineTraceSingleByChannel(Hit,Position+FVector(0,0,2000),Position-FVector(0,0,2000),ECC_Visibility)
                &&Hit.Component.Get()==Component);
        }
    }
    for (int32 Id:OwnShips) {TestTrue(TEXT("Every starting ship can be picked separately"),PickedIds.Contains(Id));}
    if (FirstMarker&&SecondMarker)
    {
        const auto* IdleMaterial=FirstMarker->GetMaterial(0);
        Glyphs->SetSelectedShips({OwnShips[0]});
        TestTrue(TEXT("The selected ship uses a dedicated fill"),FirstMarker->GetMaterial(0)!=IdleMaterial);
        TestTrue(TEXT("The other ship retains the idle fill"),SecondMarker->GetMaterial(0)==IdleMaterial);
        Glyphs->SetSelectedShips({});
        TestTrue(TEXT("Clearing selection restores the marker's idle fill"),FirstMarker->GetMaterial(0)==IdleMaterial);
    }

    FPaxCampaignCommand Group;
    Group.Kind=EPaxCampaignCommandKind::FleetAssign;
    Group.DefinitionId=1;
    Group.ShipIds={OwnShips[0],OwnShips[1]};
    if (!TestTrue(TEXT("The pair can be assigned to group one"),Session->SubmitCommand(Group))) {return false;}
    Glyphs->RefreshState();
    TestEqual(TEXT("Assigning two ships replaces their individual markers with one group marker"),Glyphs->GetGlyphCount(),OwnShips.Num()-1);
    return true;
}
